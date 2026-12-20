"""Internal ML sidecar for Airami's Rust realtime API.

Reuses the existing `airami` package from `../../airami-dashboard` so scikit-learn
models (`model.joblib`, `forecast.joblib`), synthetic generation, edge export, and
the optional LLM assistant stay single-source-of-truth with zero duplication.
Runs on `127.0.0.1:8001` by default.
"""

from __future__ import annotations

import json
import os
import sys
import tomllib
from pathlib import Path
from typing import Literal

ROOT = Path(__file__).resolve().parents[2]


def _load_dotenv(path: Path) -> None:
    """Minimal stdlib .env loader; real environment variables always win."""
    if not path.is_file():
        return
    for raw_line in path.read_text(encoding="utf-8").splitlines():
        line = raw_line.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        if line.startswith("export "):
            line = line[7:].strip()
        key, value = line.split("=", 1)
        key = key.strip()
        value = value.strip()
        if len(value) >= 2 and value[0] == value[-1] and value[0] in ("'", '"'):
            value = value[1:-1]
        if key:
            os.environ.setdefault(key, value)


_load_dotenv(Path(__file__).resolve().parent / ".env")
DASHBOARD_DIR = Path(os.environ.get("AIRAMI_DASHBOARD_DIR", ROOT / "airami-dashboard")).resolve()
if str(DASHBOARD_DIR) not in sys.path:
    sys.path.insert(0, str(DASHBOARD_DIR))

import pandas as pd  # noqa: E402
import requests  # noqa: E402
from fastapi import FastAPI, HTTPException  # noqa: E402
from pydantic import BaseModel, Field  # noqa: E402

from airami.assistant import ask as ask_llm, build_context  # noqa: E402
from airami.config import (  # noqa: E402
    DATASET_PATH as DEFAULT_DATASET_PATH,
    FEATURES,
    MODEL_DIR as DEFAULT_MODEL_DIR,
    TIMEZONE,
    LlmSettings,
)
from airami.edge import EDGE_MODEL_PATH as DEFAULT_EDGE_PATH, render as render_edge  # noqa: E402
from airami.forecast import (  # noqa: E402
    Forecast,
    Forecaster,
    load_forecast_metrics,
    train_forecast,
)
from airami.model import MODEL_FILE, ModelFile, Predictor, load_metrics, train as train_classifier  # noqa: E402
from airami.synthetic import SYNTHETIC_DATASET_PATH as DEFAULT_SYNTHETIC_PATH, generate as generate_synthetic  # noqa: E402

MODEL_DIR = Path(os.environ.get("AIRAMI_MODEL_DIR", DEFAULT_MODEL_DIR)).resolve()
DATASET_PATH = Path(os.environ.get("AIRAMI_DATASET_PATH", DEFAULT_DATASET_PATH)).resolve()
SYNTHETIC_DATASET_PATH = Path(
    os.environ.get("AIRAMI_SYNTHETIC_DATASET_PATH", DEFAULT_SYNTHETIC_PATH)
).resolve()
EDGE_MODEL_PATH = Path(os.environ.get("AIRAMI_EDGE_MODEL_PATH", DEFAULT_EDGE_PATH)).resolve()

predictor = Predictor(MODEL_DIR)
forecaster = Forecaster(MODEL_DIR)


def _load_llm_settings() -> LlmSettings | None:
    base_url = os.environ.get("AIRAMI_LLM_BASE_URL", "").strip()
    model = os.environ.get("AIRAMI_LLM_MODEL", "").strip()
    api_key = os.environ.get("AIRAMI_LLM_API_KEY", "").strip()
    if base_url and model:
        return LlmSettings(base_url=base_url.rstrip("/"), api_key=api_key, model=model)
    secrets_path = DASHBOARD_DIR / ".streamlit" / "secrets.toml"
    if secrets_path.is_file():
        try:
            data = tomllib.loads(secrets_path.read_text(encoding="utf-8"))
            llm = data.get("llm") or {}
            if llm.get("base_url") and llm.get("model"):
                return LlmSettings(
                    base_url=str(llm["base_url"]).rstrip("/"),
                    api_key=str(llm.get("api_key", "")),
                    model=str(llm["model"]),
                )
        except Exception:
            return None
    return None


def _dataset_info(path: Path) -> dict:
    if not path.is_file():
        return {"exists": False, "path": str(path), "name": path.name, "rows": 0, "size_bytes": 0}
    try:
        rows = max(0, sum(1 for _ in path.open("r", encoding="utf-8")) - 1)
    except Exception:
        rows = 0
    return {
        "exists": True,
        "path": str(path),
        "name": path.name,
        "rows": rows,
        "size_bytes": path.stat().st_size,
    }


app = FastAPI(title="Airami ML Sidecar", version="0.2.0", docs_url=None, redoc_url=None)


class PredictRequest(BaseModel):
    temperature: float | None = None
    humidity: float | None = None
    sg: float | None = None
    sd: float | None = None
    sv: float | None = None


class HistoryPoint(BaseModel):
    ts: float
    temperature: float | None = None
    humidity: float | None = None
    mq2: float | None = None
    light: float | None = None
    sg: float | None = None
    sd: float | None = None
    st: float | None = None
    sh: float | None = None
    sv: float | None = None
    prediction: str | None = None


class ForecastRequest(BaseModel):
    rows: list[HistoryPoint] = Field(default_factory=list)


class TrainRequest(BaseModel):
    dataset: Literal["real", "synthetic"] = "real"


class ChatMessage(BaseModel):
    role: Literal["user", "assistant"]
    content: str


class AssistantRequest(BaseModel):
    latest: dict | None = None
    history: list[dict] = Field(default_factory=list)
    forecast: dict | None = None
    messages: list[ChatMessage] = Field(default_factory=list)


@app.get("/health")
def health() -> dict:
    return {
        "ok": True,
        "model_dir": str(MODEL_DIR),
        "classifier_loaded": predictor.file.load() is not None,
        "forecast_loaded": forecaster.file.load() is not None,
        "llm_configured": _load_llm_settings() is not None,
    }


@app.get("/metrics")
def metrics() -> dict:
    return {
        "classifier": load_metrics(MODEL_DIR),
        "forecast": load_forecast_metrics(MODEL_DIR),
    }


@app.get("/datasets")
def datasets() -> dict:
    return {
        "real": _dataset_info(DATASET_PATH),
        "synthetic": _dataset_info(SYNTHETIC_DATASET_PATH),
    }


@app.post("/datasets/synthetic")
def create_synthetic() -> dict:
    SYNTHETIC_DATASET_PATH.parent.mkdir(parents=True, exist_ok=True)
    df = generate_synthetic()
    df.to_csv(SYNTHETIC_DATASET_PATH, index=False)
    counts = {str(k): int(v) for k, v in df["label"].value_counts().items()}
    return {
        "info": _dataset_info(SYNTHETIC_DATASET_PATH),
        "sessions": int(df["session_id"].nunique()),
        "counts": counts,
    }


@app.post("/predict")
def predict(req: PredictRequest) -> dict:
    result = predictor.predict(req.model_dump())
    if result is None:
        return {"prediction": None}
    return {
        "prediction": {
            "label": result.label,
            "confidence": result.confidence,
            "probabilities": result.probabilities,
        }
    }


@app.post("/forecast")
def forecast(req: ForecastRequest) -> dict:
    if not req.rows:
        return {"forecast": None}
    df = pd.DataFrame([row.model_dump() for row in req.rows], columns=["ts", *FEATURES])
    result = forecaster.predict(df)
    if result is None:
        return {"forecast": None}
    return {
        "forecast": {
            "at_ts": result.at_ts,
            "label": result.label,
            "confidence": result.confidence,
            "probabilities": result.probabilities,
            "values": result.values,
        }
    }


@app.post("/train")
def train(req: TrainRequest) -> dict:
    path = DATASET_PATH if req.dataset == "real" else SYNTHETIC_DATASET_PATH
    if not path.is_file():
        raise HTTPException(status_code=404, detail=f"Dataset not found: {path.name}")

    classifier_metrics = None
    forecast_metrics = None
    classifier_error = None
    forecast_error = None

    try:
        classifier_metrics = train_classifier(path, MODEL_DIR)
        predictor.file.load()
    except ValueError as err:
        classifier_error = str(err)

    try:
        forecast_metrics = train_forecast(path, MODEL_DIR)
        forecaster.file.load()
    except ValueError as err:
        forecast_error = str(err)

    if classifier_metrics is None and forecast_metrics is None:
        raise HTTPException(
            status_code=400,
            detail=classifier_error or forecast_error or "Training failed",
        )

    return {
        "dataset": req.dataset,
        "classifier": classifier_metrics or load_metrics(MODEL_DIR),
        "forecast": forecast_metrics or load_forecast_metrics(MODEL_DIR),
        "classifier_error": classifier_error,
        "forecast_error": forecast_error,
    }


def _render_current_edge() -> tuple[str, dict]:
    model = ModelFile(MODEL_DIR / MODEL_FILE).load()
    clf_metrics = load_metrics(MODEL_DIR)
    if model is None or clf_metrics is None:
        raise HTTPException(status_code=404, detail="No trained classifier to export.")
    source = render_edge(model, clf_metrics["trained_at"], clf_metrics["synthetic"])
    return source, clf_metrics


@app.get("/edge/render")
def edge_render() -> dict:
    source, clf_metrics = _render_current_edge()
    return {
        "filename": "edge_model.py",
        "version": clf_metrics["trained_at"],
        "synthetic": bool(clf_metrics["synthetic"]),
        "size_bytes": len(source.encode("utf-8")),
        "content": source,
    }


@app.post("/edge/export")
def edge_export() -> dict:
    source, clf_metrics = _render_current_edge()
    EDGE_MODEL_PATH.write_text(source, encoding="utf-8")
    return {
        "path": str(EDGE_MODEL_PATH),
        "filename": EDGE_MODEL_PATH.name,
        "version": clf_metrics["trained_at"],
        "synthetic": bool(clf_metrics["synthetic"]),
        "size_bytes": len(source.encode("utf-8")),
    }


@app.post("/assistant")
def assistant(req: AssistantRequest) -> dict:
    llm = _load_llm_settings()
    if llm is None:
        raise HTTPException(
            status_code=503,
            detail="LLM is not configured. Set AIRAMI_LLM_BASE_URL & AIRAMI_LLM_MODEL or [llm] in secrets.toml.",
        )

    latest = dict(req.latest) if req.latest else None
    if latest and isinstance(latest.get("probabilities"), dict):
        latest["probabilities"] = json.dumps(latest["probabilities"])

    if req.history:
        hist_df = pd.DataFrame(req.history)
        if "ts" in hist_df.columns:
            hist_df["time"] = pd.to_datetime(hist_df["ts"], unit="s", utc=True).dt.tz_convert(TIMEZONE)
    else:
        hist_df = pd.DataFrame()

    fc_obj = None
    if req.forecast:
        try:
            fc_obj = Forecast(
                at_ts=float(req.forecast["at_ts"]),
                label=str(req.forecast["label"]),
                confidence=float(req.forecast["confidence"]),
                probabilities=dict(req.forecast.get("probabilities") or {}),
                values=dict(req.forecast.get("values") or {}),
            )
        except Exception:
            fc_obj = None

    context = build_context(latest, hist_df, load_metrics(MODEL_DIR), fc_obj)
    if not req.messages:
        return {"context": context, "answer": None}

    conversation = [{"role": m.role, "content": m.content} for m in req.messages]
    try:
        answer = ask_llm(llm, context, conversation)
    except (requests.RequestException, KeyError, IndexError, ValueError) as err:
        raise HTTPException(
            status_code=502,
            detail=f"Assistant unavailable ({err.__class__.__name__}). Monitoring keeps running.",
        ) from err

    return {"context": context, "answer": answer}
