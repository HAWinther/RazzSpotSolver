"""Real native progress records and nonblocking status during a cold policy load."""
import importlib
import json
import subprocess
import threading
import time
from concurrent.futures import ThreadPoolExecutor

import pytest
from backend import engine
from backend.store import job_dir
from test_product import client, solved


def test_native_progress_is_separate_from_rpc_replies(solved):
    path = job_dir(solved["id"]) / "policy.razz"
    result = subprocess.run([str(engine.ENGINE), "rpc-progress", str(path)],
                            input='{"cmd":"metadata"}\n', capture_output=True, text=True, timeout=90)
    assert result.returncode == 0, result.stderr
    lines = [json.loads(line) for line in result.stdout.splitlines()]
    events = [line for line in lines if line.get("event") == "load_progress"]
    assert [e["stage"] for e in events][0] == "building_card_data"
    assert events[-1] == dict(event="load_progress", stage="ready", completed=1, total=1)
    data = [e for e in events if e["stage"] == "reading_strategy"]
    assert data[0]["completed"] == 0
    assert data[-1]["completed"] == data[-1]["total"] > 0
    assert [e["completed"] for e in data] == sorted(e["completed"] for e in data)
    assert all(set(e) == {"event", "stage", "completed", "total"} for e in events)
    assert lines[-1]["ok"]
    assert lines[-1]["result"]["practice_pack"]
    assert lines[-1]["result"]["quality"]["exploitability_chips"] == pytest.approx(
        solved["result"]["quality"]["exploitability_chips"], rel=0, abs=1e-10)
    legacy = subprocess.run([str(engine.ENGINE), "rpc", str(path)],
                            input='{"cmd":"metadata"}\n', capture_output=True, text=True, timeout=90)
    assert legacy.returncode == 0, legacy.stderr
    assert len(legacy.stdout.splitlines()) == 1
    assert json.loads(legacy.stdout)["ok"]


def test_progress_endpoint_does_not_wait_for_rpc_lock(client, solved, monkeypatch):
    entered, release = threading.Event(), threading.Event()
    original_digest = engine.digest
    policy = engine.PolicyClient()
    module = importlib.import_module("backend.app")
    monkeypatch.setattr(module, "CLIENT", policy)
    def held_digest(path, progress=None):
        if progress:
            progress(0, path.stat().st_size)
            entered.set()
            if not release.wait(5):
                raise TimeoutError("Progress GET blocked behind load")
        return original_digest(path, progress)
    monkeypatch.setattr(engine, "digest", held_digest)
    with ThreadPoolExecutor(max_workers=1) as executor:
        future = executor.submit(policy.call, solved, {"cmd": "metadata"})
        try:
            assert entered.wait(3)
            began = time.monotonic()
            response = client.get(f'/api/jobs/{solved["id"]}/load-progress')
            assert time.monotonic() - began < 1
            assert response.status_code == 200
            assert response.json() == dict(stage="checking_file", completed=0,
                                            total=(job_dir(solved["id"])/"policy.razz").stat().st_size)
            release.set()
            assert future.result(timeout=20)["practice_pack"]
            assert client.get(f'/api/jobs/{solved["id"]}/load-progress').json()["stage"] == "ready"
        finally:
            release.set()
            policy.close()


def test_failed_hash_is_reported_without_loading_policy(solved):
    policy = engine.PolicyClient()
    try:
        wrong = {**solved, "sha256": "0" * 64}
        with pytest.raises(ValueError, match="checksum verification failed"):
            policy.call(wrong, {"cmd": "metadata"})
        assert policy.loading_progress(solved["id"])["stage"] == "failed"
        assert policy.process is None
    finally:
        policy.close()
