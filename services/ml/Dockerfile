# Airami ML Sidecar (Python 3.14 + FastAPI + scikit-learn 1.9.1)
# Build from repository root:
#   docker build -f services/ml/Dockerfile -t airami-ml .

FROM ghcr.io/astral-sh/uv:0.11 AS uv

FROM python:3.14-slim AS runtime

COPY --from=uv /uv /usr/local/bin/uv

ENV PYTHONDONTWRITEBYTECODE=1 \
    PYTHONUNBUFFERED=1 \
    UV_LINK_MODE=copy \
    AIRAMI_DASHBOARD_DIR=/app/airami-dashboard \
    AIRAMI_MODEL_DIR=/models \
    AIRAMI_DATASET_PATH=/data/dataset.csv \
    AIRAMI_SYNTHETIC_DATASET_PATH=/data/synthetic_dataset.csv \
    AIRAMI_EDGE_MODEL_PATH=/edge/edge_model.py

WORKDIR /app/services/ml

# Install locked Python dependencies first for better layer caching.
COPY services/ml/pyproject.toml services/ml/uv.lock ./
RUN uv sync --frozen --no-dev --no-install-project

# Copy ML sidecar entrypoint and the framework-agnostic `airami` package only.
COPY services/ml/main.py ./main.py
COPY airami-dashboard/airami /app/airami-dashboard/airami

# Run as UID/GID 1000 so shared `/data` volume matches the Rust API container.
RUN groupadd --gid 1000 airami \
    && useradd --uid 1000 --gid 1000 --create-home --shell /usr/sbin/nologin airami \
    && mkdir -p /data /models /edge \
    && chown -R 1000:1000 /app /data /models /edge

USER airami

EXPOSE 8001

HEALTHCHECK --interval=30s --timeout=5s --start-period=15s --retries=3 \
    CMD python -c "import urllib.request; urllib.request.urlopen('http://127.0.0.1:8001/health', timeout=3).read()"

CMD ["/app/services/ml/.venv/bin/uvicorn", "main:app", "--host", "0.0.0.0", "--port", "8001"]
