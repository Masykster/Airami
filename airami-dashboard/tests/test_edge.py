import json
import shutil
import subprocess

import numpy as np
import pandas as pd
import pytest

from airami.config import FEATURES, LABELS, ROOT
from airami.edge import export, render
from airami.link import parse_telemetry
from airami.model import ModelFile, train
from airami.synthetic import generate


@pytest.fixture(scope="module")
def trained(tmp_path_factory):
    directory = tmp_path_factory.mktemp("edge")
    dataset = directory / "synthetic.csv"
    generate(sessions=6, seed=5).to_csv(dataset, index=False)
    train(dataset, directory)
    return directory, ModelFile(directory / "model.joblib").load()


def test_generated_header_declares_its_contract(trained):
    _, model = trained
    source = render(model, "2026-12-06T00:00:00+00:00", synthetic=True)
    assert "#define AIRAMI_HAS_EDGE_MODEL 1" in source
    assert 'MODEL_VERSION[] = "2026-12-06T00:00:00+00:00";' in source
    assert "SYNTHETIC = true;" in source
    assert f"N_TREES = {len(model.estimators_)};" in source
    assert f"N_CLASSES = {len(LABELS)};" in source


def test_export_uses_the_trained_model_version(trained, tmp_path):
    directory, _ = trained
    path = export(directory, tmp_path / "edge_model.h")
    text = path.read_text()
    assert "SYNTHETIC = true;" in text
    assert 'MODEL_VERSION[] = "20' in text


def test_export_without_a_model_explains_what_to_do(tmp_path):
    with pytest.raises(ValueError, match="Train one"):
        export(tmp_path, tmp_path / "edge_model.h")


def test_edge_model_reproduces_the_dashboard_classifier(trained, tmp_path):
    compiler = shutil.which("g++") or shutil.which("clang++")
    if compiler is None:
        pytest.skip("No host C++ compiler available")

    directory, model = trained
    export(directory, tmp_path / "edge_model.h")

    driver = tmp_path / "verify.cpp"
    driver.write_text(
        '#include <cstdio>\n'
        '#include "edge_model.h"\n'
        'int main() {\n'
        '  float x[5];\n'
        '  while (std::scanf("%f %f %f %f %f", &x[0], &x[1], &x[2], &x[3], &x[4]) == 5) {\n'
        '    auto p = airami::predict_forest(airami::edge_model::MODEL, x);\n'
        '    std::printf("%s %.9f %.9f %.9f %.9f\\n", airami::status_name(p.label),\n'
        '                p.confidence, p.probabilities[0], p.probabilities[1], p.probabilities[2]);\n'
        '  }\n'
        '  return 0;\n'
        '}\n'
    )
    binary = tmp_path / "verify"
    fw = ROOT.parent / "firmware"
    subprocess.run(
        [
            compiler,
            "-std=c++17",
            "-Wall",
            "-Wextra",
            f"-I{tmp_path}",
            f"-I{fw / 'include'}",
            f"-I{fw / 'lib' / 'airami_core'}",
            str(driver),
            "-o",
            str(binary),
        ],
        check=True,
    )

    rng = np.random.default_rng(1)
    samples = pd.DataFrame(
        {
            "temperature": rng.uniform(25, 42, 2000),
            "humidity": rng.uniform(25, 75, 2000),
            "sg": rng.uniform(0, 100, 2000),
            "sd": rng.uniform(0, 100, 2000),
            "sv": rng.uniform(0, 100, 2000),
        }
    ).astype(np.float32)

    stdin_lines = "\n".join(
        f"{r.temperature:.9g} {r.humidity:.9g} {r.sg:.9g} {r.sd:.9g} {r.sv:.9g}"
        for r in samples.itertuples(index=False)
    )
    proc = subprocess.run([str(binary)], input=stdin_lines, text=True, capture_output=True, check=True)
    outputs = proc.stdout.strip().splitlines()
    assert len(outputs) == len(samples)

    expected = model.predict_proba(samples[list(FEATURES)])
    column = {label: list(model.classes_).index(label) for label in LABELS}
    for line, probs in zip(outputs, expected):
        parts = line.split()
        label = parts[0]
        confidence = float(parts[1])
        cpp_probs = [float(parts[2]), float(parts[3]), float(parts[4])]
        ref_probs = [float(probs[column[name]]) for name in LABELS]
        assert cpp_probs == pytest.approx(ref_probs, abs=1e-6)
        assert confidence == pytest.approx(max(cpp_probs), abs=1e-6)
        assert label == LABELS[cpp_probs.index(max(cpp_probs))]


def test_cpp_telemetry_json_accepted_by_dashboard_parser(tmp_path):
    compiler = shutil.which("g++") or shutil.which("clang++")
    if compiler is None:
        pytest.skip("No host C++ compiler available")

    driver = tmp_path / "emit_json.cpp"
    driver.write_text(
        '#include <cstdio>\n'
        '#include "telemetry.h"\n'
        'int main() {\n'
        '  airami::TelemetrySnapshot s;\n'
        '  s.temperature = 31.4f; s.humidity = 52.0f; s.light = 1950.0f; s.mq2 = 1420.0f;\n'
        '  s.sg = 28.9f; s.sd = 5.4f; s.st = 20.0f; s.sh = 20.0f; s.sv = 13.9f; s.wrs = 21.4f;\n'
        '  s.status = airami::Status::BERESIKO; s.engine = "edge-ml"; s.led = "YELLOW";\n'
        '  s.vent = "PART_CLOSE(90)"; s.servo_angle = 90; s.fan = false; s.mode = "AUTO";\n'
        '  s.has_prediction = true; s.prediction = airami::Status::BERESIKO; s.confidence = 0.812f;\n'
        '  s.probabilities[0] = 0.120f; s.probabilities[1] = 0.812f; s.probabilities[2] = 0.068f;\n'
        '  s.model_version = "2026-12-26T05:28:10+00:00";\n'
        '  char buf[512];\n'
        '  if (airami::format_telemetry_json(s, buf, sizeof(buf)) < 0) return 1;\n'
        '  std::puts(buf);\n'
        '  return 0;\n'
        '}\n'
    )
    binary = tmp_path / "emit_json"
    fw = ROOT.parent / "firmware"
    subprocess.run(
        [
            compiler,
            "-std=c++17",
            "-Wall",
            "-Wextra",
            f"-I{fw / 'include'}",
            f"-I{fw / 'lib' / 'airami_core'}",
            str(driver),
            "-o",
            str(binary),
        ],
        check=True,
    )
    proc = subprocess.run([str(binary)], text=True, capture_output=True, check=True)
    parsed = parse_telemetry(json.loads(proc.stdout.strip()))
    assert parsed is not None
    assert parsed["device_status"] == "BERESIKO"
    assert parsed["engine"] == "edge-ml"
    assert parsed["fan"] == 0
    assert parsed["edge_prediction"].label == "BERESIKO"
    assert parsed["edge_prediction"].confidence == pytest.approx(0.812, abs=1e-3)
