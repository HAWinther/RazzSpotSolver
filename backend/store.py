"""One immutable policy per job; resuming always creates a new job."""

import json
import os
from pathlib import Path
import threading
import uuid

ROOT = Path(__file__).resolve().parents[1]
WORKSPACE = Path(os.environ.get("RAZZ_WORKSPACE", ROOT / "workspace")).resolve()
LOCK = threading.RLock()


def atomic_json(path: Path, value: dict):
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_name(path.name + ".tmp")
    temporary.write_text(json.dumps(value, allow_nan=False))
    temporary.replace(path)


def job_dir(identifier: str) -> Path:
    uuid.UUID(identifier)
    return WORKSPACE / "jobs" / identifier


def get_job(identifier: str) -> dict:
    return json.loads((job_dir(identifier) / "job.json").read_text())


def save_job(job: dict):
    with LOCK:
        atomic_json(job_dir(job["id"]) / "job.json", job)


def list_jobs() -> list[dict]:
    jobs = []
    for path in (WORKSPACE / "jobs").glob("*/job.json"):
        try:
            job = json.loads(path.read_text())
            if job["status"] in {"running", "finalizing"}:
                progress = path.parent / "result.json.progress.json"
                if progress.exists():
                    job["progress"] = json.loads(progress.read_text())
                job["stop_requested"] = job.get("stop_requested", False) or (path.parent / "result.json.stop").exists()
                if job["stop_requested"] or job.get("progress", {}).get("state") in {
                    "evaluating", "saving_resume_checkpoint", "saving_and_checking_policy"
                }:
                    job["status"] = "finalizing"
            job["bytes"] = sum(
                p.stat().st_size for p in path.parent.iterdir() if p.is_file()
            )
            job["has_policy"] = (path.parent / "policy.razz").exists()
            job["can_resume"] = (path.parent / "resume.razz").exists()
            jobs.append(job)
        except (ValueError, OSError):
            continue
    return sorted(jobs, key=lambda j: j["created"], reverse=True)
