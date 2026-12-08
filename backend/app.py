"""Loopback-only spot solver, strategy browser and practice API."""

from contextlib import asynccontextmanager
import json
from pathlib import Path
import secrets
import shutil
import tempfile
import uuid
import threading
from urllib.parse import urlparse

from fastapi import FastAPI, HTTPException, Request
from fastapi.responses import FileResponse, JSONResponse
from fastapi.staticfiles import StaticFiles
from pydantic import BaseModel, ConfigDict, Field
from starlette.concurrency import run_in_threadpool
from starlette.middleware.trustedhost import TrustedHostMiddleware

from . import jobs
from .training import decision_probe, saved_decisions
from .engine import CLIENT
from .models import SolveInput, normalize_spot
from .presets import presets
from .ranges import HandInput, hand_state, propagate, late_root_state
from .store import ROOT, WORKSPACE, atomic_json, get_job, job_dir, list_jobs


@asynccontextmanager
async def lifespan(app):
    jobs.initialize()
    yield
    jobs.shutdown()


app = FastAPI(title="Razz Spot Solver", lifespan=lifespan)
app.add_middleware(
    TrustedHostMiddleware, allowed_hosts=["localhost", "127.0.0.1", "testserver"]
)


@app.middleware("http")
async def local_origin(request: Request, call_next):
    if request.method not in {"GET", "HEAD", "OPTIONS"}:
        origin = request.headers.get("origin")
        if origin and urlparse(origin).hostname not in {
            "localhost",
            "127.0.0.1",
            "testserver",
        }:
            return JSONResponse(
                {"detail": "Only the local application can modify this workspace"},
                status_code=403,
            )
    return await call_next(request)


@app.exception_handler(ValueError)
async def invalid(request, exc):
    return JSONResponse({"detail": str(exc)}, status_code=422)


@app.exception_handler(FileNotFoundError)
async def missing(request, exc):
    return JSONResponse({"detail": "Solve or session not found"}, status_code=404)


class Model(BaseModel):
    model_config = ConfigDict(extra="forbid")


class BrowseInput(Model):
    include_evs: bool = False
    history: str = Field(default="", max_length=2000)
    sixth: list[str] | None = None
    seventh: str | None = None


class SessionInput(Model):
    job_id: str
    hero: int = Field(default=0, ge=0, le=1)
    seed: int | None = Field(default=None, ge=0, le=2**53 - 1)


class ActionInput(Model):
    action: str = Field(min_length=1, max_length=20)
    revision: int = Field(ge=0)


SESSION_LOCK = threading.RLock()


def usable(identifier):
    job = get_job(identifier)
    if job["status"] not in {"ready", "partial"}:
        raise HTTPException(409, "Wait for this solve or import to finish")
    if jobs.active():
        raise HTTPException(
            409, "The Mac is solving. Wait or stop it before loading a practice policy."
        )
    return job


@app.get("/api/health")
def health():
    return {
        "ok": True,
        "product": "Razz Spot Solver",
        "scope": "Heads-up fifth through seventh",
        "active_solve": jobs.active(),
    }


@app.get("/api/presets")
def get_presets():
    return presets()


@app.post("/api/hand/state")
def early_hand_state(body: HandInput):
    return hand_state(body)


@app.post("/api/hand/propagate")
def propagate_hand(body: HandInput):
    return propagate(body)


class RootInput(Model):
    spot: dict
    action: str | None = None
    reset: bool = False


@app.post("/api/spot/root-state")
def spot_root(body: RootInput):
    spot = normalize_spot(body.spot)
    state = late_root_state(spot)
    if body.reset:
        spot["paid"] = [spot["paid"][p] - state.round[p] for p in range(2)]
        spot.pop("root_actions", None)
        state = late_root_state(spot)
    elif body.action is not None:
        street = state.street
        state.apply(body.action)
        if state.terminal or state.street != street:
            raise ValueError(
                "That action ends this street; choose the next street instead"
            )
        spot["paid"] = state.paid
        spot["root_actions"] = spot.get("root_actions", []) + [body.action]
        state = late_root_state(spot)
    return dict(spot=spot, state=state.view())


@app.post("/api/plan")
def plan(body: SolveInput):
    return jobs.plan(body)


@app.get("/api/jobs")
def all_jobs():
    return list_jobs()


@app.post("/api/jobs")
def solve(body: SolveInput):
    try:
        return jobs.start(body)
    except ValueError as exc:
        raise HTTPException(409, str(exc)) from exc


@app.post("/api/node-jobs")
def node_job(body: SolveInput):
    job, path = jobs.bundle(body)
    return {"id": job["id"], "download": f'/api/jobs/{job["id"]}/node-bundle'}


@app.get("/api/jobs/{identifier}/node-bundle")
def node_bundle(identifier: str):
    get_job(identifier)
    path = job_dir(identifier) / "node-job.tar.gz"
    return FileResponse(path, filename=f"razz-node-{identifier[:8]}.tar.gz")


@app.post("/api/jobs/{identifier}/stop")
def stop(identifier: str):
    get_job(identifier)
    jobs.stop(identifier)
    return {
        "ok": True,
        "note": "Finishing the last complete iteration and saving its policy",
    }


@app.delete("/api/jobs/{identifier}")
def delete(identifier: str):
    get_job(identifier)
    with jobs.PROCESS_LOCK:
        if identifier in jobs.PROCESSES:
            raise HTTPException(409, "Stop this solve before deleting it")
    CLIENT.close()
    shutil.rmtree(job_dir(identifier))
    return {"ok": True}


@app.get("/api/jobs/{identifier}/result")
def result(identifier: str):
    get_job(identifier)
    return FileResponse(job_dir(identifier) / "result.json", filename="result.json")


@app.post("/api/import")
async def import_result(request: Request):
    if jobs.active():
        raise HTTPException(409, "Wait for the local solve to finish before importing")
    (WORKSPACE / "tmp").mkdir(parents=True, exist_ok=True)
    descriptor, path = tempfile.mkstemp(dir=WORKSPACE / "tmp", suffix=".tar.gz")
    import os

    total = 0
    try:
        with os.fdopen(descriptor, "wb") as target:
            async for chunk in request.stream():
                total += len(chunk)
                if total > 4 * 1024**3:
                    raise HTTPException(413, "Result bundle exceeds4GiB")
                target.write(chunk)
        return await run_in_threadpool(jobs.import_bundle, Path(path))
    finally:
        Path(path).unlink(missing_ok=True)


@app.get("/api/jobs/{identifier}/training-cases")
def training_cases(identifier: str):
    cases, total = saved_decisions(identifier)
    return {"selected": len(cases), "available": total,
            "scope": "Up to eight saved practice decisions; not all information sets"}


@app.get("/api/jobs/{identifier}/load-progress")
def load_progress(identifier: str):
    get_job(identifier)
    return CLIENT.loading_progress(identifier)


@app.post("/api/jobs/{identifier}/browse")
def browse(identifier: str, body: BrowseInput):
    return CLIENT.call(usable(identifier), {"cmd": "browse", **body.model_dump()})


def session_path(identifier):
    uuid.UUID(identifier)
    return WORKSPACE / "sessions" / f"{identifier}.json"


def public_session(session):
    return {
        k: session.get(k) for k in ["id", "job_id", "view", "last_feedback", "revision"]
    }


@app.post("/api/sessions")
def new_session(body: SessionInput):
    job = usable(body.job_id)
    result = CLIENT.call(
        job,
        {
            "cmd": "new",
            "hero": body.hero,
            "seed": body.seed if body.seed is not None else secrets.randbits(53),
        },
    )
    session = dict(
        id=str(uuid.uuid4()),
        job_id=body.job_id,
        internal=result["internal"],
        view=result["view"],
        last_feedback=None,
        revision=0,
    )
    atomic_json(session_path(session["id"]), session)
    return public_session(session)


@app.get("/api/sessions/{identifier}")
def get_session(identifier: str):
    return public_session(json.loads(session_path(identifier).read_text()))


@app.post("/api/sessions/{identifier}/advice")
def advice(identifier: str):
    with SESSION_LOCK:
        session = json.loads(session_path(identifier).read_text())
        job = usable(session["job_id"])
        feedback = CLIENT.call(job, {"cmd": "advice", "internal": session["internal"]})
        probe = decision_probe(job, session["internal"], street=session["view"]["street"])
        if probe:
            records = session.get("training_decisions", [])
            records.append({"probe": probe, "local_regret": feedback["local_regret"]})
            session["training_decisions"] = records[-64:]
            atomic_json(session_path(identifier), session)
        return feedback


@app.post("/api/sessions/{identifier}/action")
def action(identifier: str, body: ActionInput):
    # Serialize updates to a hand so double clicks cannot replay a decision.
    with SESSION_LOCK:
        session = json.loads(session_path(identifier).read_text())
        job = usable(session["job_id"])
        if body.revision != session["revision"]:
            raise HTTPException(409, "This hand has already moved to another decision")
        feedback = CLIENT.call(job, {"cmd": "advice", "internal": session["internal"]})
        result = CLIENT.call(
            job, {"cmd": "step", "internal": session["internal"], "action": body.action}
        )
        feedback["chosen_action"] = body.action
        probe = decision_probe(job, session["internal"], street=session["view"]["street"])
        if probe:
            records = session.get("training_decisions", [])
            records.append({"probe": probe, "local_regret": feedback["local_regret"]})
            session["training_decisions"] = records[-64:]
        session.update(
            internal=result["internal"],
            view=result["view"],
            last_feedback=feedback,
            revision=session["revision"] + 1,
        )
        atomic_json(session_path(identifier), session)
        return public_session(session)


@app.get("/")
def index():
    return FileResponse(ROOT / "frontend/dist/index.html")


assets = ROOT / "frontend/dist/assets"
if assets.exists():
    app.mount("/assets", StaticFiles(directory=assets), name="assets")
