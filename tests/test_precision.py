"""Float32 policy interchange and legacy checkpoint precision preservation."""
import hashlib
import json
from pathlib import Path
import subprocess

import pytest

ROOT = Path(__file__).resolve().parents[1]


@pytest.fixture(scope="module")
def float32_engine(tmp_path_factory):
    build = tmp_path_factory.mktemp("float32-build")
    subprocess.run(["cmake", "-S", str(ROOT), "-B", str(build),
                    "-DCMAKE_BUILD_TYPE=Release"],
                   check=True, capture_output=True, timeout=90)
    subprocess.run(["cmake", "--build", str(build), "-j", "2"],
                   check=True, capture_output=True, timeout=180)
    return build / "razz-engine"


def solve(binary, folder, **updates):
    folder.mkdir()
    request = dict(
        spot=dict(game="rank-hu-fifth-v1", boards=[list("K78"), list("269")],
                  ranges=[[dict(ranks=list("A3"), weight=1)],
                          [dict(ranks=list("A4"), weight=1)]],
                  paid=[9, 9], bet=8, bet_cap=1),
        output=str(folder / "result.json"), policy=str(folder / "policy.razz"),
        checkpoint=str(folder / "resume.razz"), iterations=5, seconds=120,
        memory_mb=256, threads=2, target_pot_fraction=1e-12,
    )
    request.update(updates)
    path = folder / "request.json"
    path.write_text(json.dumps(request))
    process = subprocess.run([str(binary), "solve", str(path)],
                             capture_output=True, text=True, timeout=150)
    return process, folder


def test_float32_export_and_checkpoint_boundaries(float32_engine, tmp_path):
    float64 = float32_engine.with_name("razz-engine-float64")
    first, source = solve(float32_engine, tmp_path / "source32")
    assert first.returncode == 0, first.stderr
    report = json.loads((source / "result.json").read_text())
    assert report["precision"] == "float32"
    before = hashlib.sha256((source / "resume.razz").read_bytes()).hexdigest()
    # Reloading recalculates exact BR of the integer policy using float64 values.
    loaded = subprocess.run([str(float64), "inspect", str(source / "policy.razz")],
                            capture_output=True, text=True, timeout=90)
    assert loaded.returncode == 0, loaded.stderr
    quality = json.loads(loaded.stdout)["quality"]
    for field in ["exploitability_chips", "value_seat0"]:
        assert quality[field] == pytest.approx(report["quality"][field], rel=0, abs=1e-10)
    assert quality["best_response_values"] == pytest.approx(
        report["quality"]["best_response_values"], rel=0, abs=1e-10)
    resumed, target = solve(float32_engine, tmp_path / "continued32", iterations=2,
                            resume_from=str(source / "resume.razz"))
    assert resumed.returncode == 0, resumed.stderr
    continued = json.loads((target / "result.json").read_text())
    assert continued["starting_iterations"] == 5
    assert continued["iterations"] == 7
    assert hashlib.sha256((source / "resume.razz").read_bytes()).hexdigest() == before
    refused, _ = solve(float64, tmp_path / "refused64",
                       resume_from=str(source / "resume.razz"))
    assert refused.returncode != 0
    assert "Native checkpoint precision mismatch" in refused.stderr
    ordinary, double = solve(float64, tmp_path / "source64")
    assert ordinary.returncode == 0, ordinary.stderr
    report64 = json.loads((double / "result.json").read_text())
    assert report64["precision"] == "float64"
    # This small regression is not a bound on arbitrary float32 solves.
    assert report["quality"]["exploitability_chips"] == pytest.approx(
        report64["quality"]["exploitability_chips"], abs=1e-4)
    # The default entry point dispatches a legacy checkpoint to its original engine.
    continued64, continued_folder = solve(float32_engine, tmp_path / "continued64", iterations=2,
                                         resume_from=str(double / "resume.razz"))
    assert continued64.returncode == 0, continued64.stderr
    legacy_result = json.loads((continued_folder / "result.json").read_text())
    assert legacy_result["precision"] == "float64"
    assert legacy_result["starting_iterations"] == 5
    assert legacy_result["iterations"] == 7
