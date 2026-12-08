"""Product integration tests against the real native solver (no mocked strategies)."""

import copy
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tarfile
import tempfile
import time

import pytest
from fastapi.testclient import TestClient

os.environ["RAZZ_WORKSPACE"] = tempfile.mkdtemp(prefix="razz-pytest-")
from backend.app import app
from backend import jobs
from backend.models import normalize_spot
from backend.presets import presets
from backend.store import ROOT, job_dir


@pytest.fixture(scope="module")
def client():
    with TestClient(app) as client:
        yield client


def body(**options):
    return dict(
        title="Integration example",
        spot=presets()[0]["spot"],
        options=dict(iterations=100, seconds=120, memory_mb=1024, threads=2, **options),
    )


def wait_job(client, identifier):
    deadline = time.monotonic() + 90
    while time.monotonic() < deadline:
        job = next(j for j in client.get("/api/jobs").json() if j["id"] == identifier)
        if job["status"] not in {"running", "finalizing"}:
            assert job["status"] in {"ready", "partial"}, job
            return job
        time.sleep(0.1)
    pytest.fail("Solve failed to finish")


@pytest.fixture(scope="module")
def solved(client):
    response = client.post("/api/jobs", json=body(keep_checkpoint=True))
    assert response.status_code == 200, response.text
    return wait_job(client, response.json()["id"])


def test_input_and_plan(client):
    response = client.post("/api/plan", json=body())
    assert response.status_code == 200, response.text
    assert response.json()["allocated_training_tables"] is False
    assert response.json()["range_sizes"] == [1, 1]
    bad = copy.deepcopy(body())
    bad["spot"]["ranges"][0][0]["ranks"] = [1, "A"]
    assert client.post("/api/plan", json=bad).status_code == 422
    bad = copy.deepcopy(body())
    bad["spot"]["boards"][0] = list("KKKK")
    assert client.post("/api/plan", json=bad).status_code == 422
    assert (
        client.post(
            "/api/plan", json=body(), headers={"Origin": "https://example.com"}
        ).status_code
        == 403
    )


def test_quality_and_browser(client, solved):
    q = solved["result"]["quality"]
    assert solved["status"] == "ready"
    # Float32 training can shift the profile slightly; independent BR/physical
    # guards retain their strict double-value tolerances.
    tolerance = 2e-6 if solved["result"]["precision"] == "float32" else 1e-10
    assert solved["result"]["source_quality"]["value_seat0"] == pytest.approx(
        -9.009326984264206, rel=0, abs=tolerance
    )
    assert q["exploitability_percent_starting_pot"] < 1
    assert solved["can_resume"]
    history = ""
    sixth = None
    streets = set()
    for _ in range(20):
        response = client.post(
            f'/api/jobs/{solved["id"]}/browse', json=dict(history=history, sixth=sixth)
        )
        assert response.status_code == 200, response.text
        d = response.json()
        if d.get("needs_sixth"):
            sixth = d["draws"][0]
            continue
        streets.add(d["street"])
        if d["terminal"]:
            break
        assert d["rows"]
        for row in d["rows"]:
            assert sum(row["probabilities"]) == pytest.approx(1, abs=1e-9)
        action = next(
            (a for a in ["check", "call"] if a in d["actions"]), d["actions"][0]
        )
        history += f'{d["street"]}:{d["actor"]}:{action};'
    assert {5, 6, 7} <= streets
    assert d["terminal"]


def test_practice_masking_and_revisions(client, solved):
    for hero in [0, 1]:
        response = client.post(
            "/api/sessions", json=dict(job_id=solved["id"], hero=hero, seed=3)
        )
        assert response.status_code == 200, response.text
        session = response.json()
        assert "internal" not in session
        for _ in range(12):
            view = session["view"]
            if view["terminal"]:
                break
            opponent = view["seats"][1 - hero]["cards"]
            assert opponent[:2] == [None, None]
            if view["street"] == 7:
                assert opponent[6] is None
            assert len(opponent) <= view["street"]
            advice = client.post(f'/api/sessions/{session["id"]}/advice', json={})
            assert advice.status_code == 200, advice.text
            action = next(
                (a for a in ["check", "call"] if a in view["actions"]),
                view["actions"][0],
            )
            payload = dict(action=action, revision=session["revision"])
            endpoint = f'/api/sessions/{session["id"]}/action'
            result = client.post(endpoint, json=payload)
            assert result.status_code == 200, result.text
            assert client.post(endpoint, json=payload).status_code == 409
            session = result.json()
            assert session["last_feedback"]["chosen_action"] == action
        assert session["view"]["terminal"]


def test_resume_is_new_immutable_job(client, solved):
    source = job_dir(solved["id"]) / "policy.razz"
    before = hashlib.sha256(source.read_bytes()).hexdigest()
    request = body()
    request["resume_job"] = solved["id"]
    request["options"]["iterations"] = 1
    response = client.post("/api/jobs", json=request)
    assert response.status_code == 200, response.text
    continued = wait_job(client, response.json()["id"])
    assert continued["id"] != solved["id"]
    assert continued["result"]["starting_iterations"] == 50
    assert continued["result"]["iterations"] == 51
    assert hashlib.sha256(source.read_bytes()).hexdigest() == before


def test_partial_policy_is_available_ungraded(client):
    request = body()
    request["options"]["iterations"] = 1
    response = client.post("/api/jobs", json=request)
    job = wait_job(client, response.json()["id"])
    assert job["status"] == "partial"
    session = client.post("/api/sessions", json=dict(job_id=job["id"], seed=3)).json()
    advice = client.post(f'/api/sessions/{session["id"]}/advice', json={})
    assert advice.status_code == 200, advice.text
    assert advice.json()["graded"] is False


def test_node_export_execute_import(client, tmp_path):
    response = client.post("/api/node-jobs", json=body())
    assert response.status_code == 200, response.text
    content = client.get(response.json()["download"]).content
    archive = tmp_path / "job.tar.gz"
    archive.write_bytes(content)
    with tarfile.open(archive) as tar:
        names = tar.getnames()
        assert not any(
            "research" in n or "workspace" in n or n.endswith(".razz") for n in names
        )
        tar.extractall(tmp_path, filter="data")
    # Exercise the shipped source-only build and runner, exactly as on the node.
    subprocess.run(
        ["bash", "run-node.sh", "2"],
        cwd=tmp_path,
        check=True,
        capture_output=True,
        timeout=180,
    )
    bundle = (tmp_path / "results/spot-result.tar.gz").read_bytes()
    imported = client.post("/api/import", content=bundle)
    assert imported.status_code == 200, imported.text
    job = imported.json()
    assert job["status"] == "ready"
    browsed = client.post(f'/api/jobs/{job["id"]}/browse', json={})
    assert browsed.status_code == 200, browsed.text
    assert client.post("/api/import", content=b"not a tar").status_code == 422
    assert client.delete(f'/api/jobs/{job["id"]}').status_code == 200
    assert not job_dir(job["id"]).exists()


def test_stop_preserves_last_complete_iteration(client, tmp_path):
    request = body(keep_checkpoint=True)
    request["options"].update(iterations=100000, target_pot_fraction=1e-12)
    response = client.post("/api/jobs", json=request)
    assert response.status_code == 200, response.text
    identifier = response.json()["id"]
    deadline = time.monotonic() + 30
    while time.monotonic() < deadline:
        job = next(j for j in client.get("/api/jobs").json() if j["id"] == identifier)
        if job.get("progress", {}).get("iterations", 0) >= 1:
            break
        time.sleep(0.02)
    else:
        pytest.fail("No completed iteration reported")
    assert client.post(f"/api/jobs/{identifier}/stop").status_code == 200
    stopped = wait_job(client, identifier)
    assert stopped["result"]["reason"] == "stopped"
    continued = body()
    continued.update(resume_job=identifier)
    continued["options"].update(iterations=1, target_pot_fraction=1e-12)
    result = client.post("/api/jobs", json=continued)
    resumed = wait_job(client, result.json()["id"])
    count = resumed["result"]["iterations"]
    assert count == stopped["result"]["iterations"] + 1
    native = dict(
        spot=request["spot"],
        output=str(tmp_path / "fresh.json"),
        iterations=count,
        check_every=100000,
        seconds=120,
        memory_mb=1024,
        threads=2,
        target_pot_fraction=1e-12,
    )
    path = tmp_path / "request.json"
    path.write_text(json.dumps(native))
    subprocess.run(
        [str(ROOT / "build/razz-engine"), "solve", str(path)],
        check=True,
        capture_output=True,
        timeout=60,
    )
    fresh = json.loads((tmp_path / "fresh.json").read_text())
    assert resumed["result"]["source_quality"]["best_response_values"] == pytest.approx(
        fresh["source_quality"]["best_response_values"], abs=1e-10
    )


def test_idle_policy_process_closes_cleanly_and_reopens(solved):
    from backend.engine import PolicyClient

    policy = PolicyClient()
    try:
        assert policy.call(solved, {"cmd": "metadata"})["read_only"]
        process = policy.process
        policy.close()
        assert process.returncode == 0  # EOF exit, rather than timeout and SIGKILL.
        assert process.stdin.closed and process.stdout.closed and process.stderr.closed
        assert policy.process is None and policy.key is None
        policy.close()  # Repeated cleanup is harmless.
        assert policy.call(solved, {"cmd": "metadata"})["read_only"]
        assert policy.process is not process
    finally:
        policy.close()


def test_legacy_float64_checkpoint_continues_in_library(client):
    from backend.models import SolveInput
    compatibility = ROOT / "build/razz-engine-float64"
    if not compatibility.exists():
        pytest.skip("Float64-only build already uses float64 for legacy checkpoints")
    request = body(keep_checkpoint=True)
    legacy = jobs.new_job(SolveInput(**request), "mac")
    directory = job_dir(legacy["id"])
    native = jobs.native_request(legacy)
    path = directory / "request.json"
    path.write_text(json.dumps(native))
    subprocess.run([str(compatibility), "solve", str(path)], check=True,
                   capture_output=True, timeout=90)
    result = json.loads((directory / "result.json").read_text())
    assert result["precision"] == "float64"
    jobs.finish_job(legacy["id"], result)
    before = hashlib.sha256((directory / "resume.razz").read_bytes()).hexdigest()
    request.update(resume_job=legacy["id"])
    request["options"]["iterations"] = 1
    response = client.post("/api/jobs", json=request)
    assert response.status_code == 200, response.text
    continued = wait_job(client, response.json()["id"])
    assert continued["result"]["precision"] == "float64"
    assert continued["result"]["starting_iterations"] == result["iterations"]
    assert continued["result"]["iterations"] == result["iterations"] + 1
    assert hashlib.sha256((directory / "resume.razz").read_bytes()).hexdigest() == before
