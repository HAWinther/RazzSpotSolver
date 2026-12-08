"""Bounded local jobs and portable, source-only node bundles."""

import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import tarfile
import tempfile
import threading
import time
import uuid

from .engine import CLIENT, ENGINE, PolicyClient, digest, run_native
from .training import saved_decisions
from .models import SolveInput, normalize_spot
from .store import (
    ROOT,
    WORKSPACE,
    atomic_json,
    get_job,
    job_dir,
    list_jobs,
    save_job,
)

PROCESSES: dict[str, subprocess.Popen | None] = {}
PROCESS_LOCK = threading.RLock()


def active() -> bool:
    with PROCESS_LOCK:
        return bool(PROCESSES)


def native_request(job: dict) -> dict:
    directory = job_dir(job["id"])
    options = job["options"]
    request = dict(
        spot=job["spot"],
        output=str(directory / "result.json"),
        policy=str(directory / "policy.razz"),
        title=job["title"],
        range_note=job.get("range_note", "User-specified conditional analysis ranges."),
        check_every=25,
        **{
            k: options[k]
            for k in (
                "iterations",
                "seconds",
                "memory_mb",
                "threads",
                "target_pot_fraction",
            )
        }
    )
    request.update({k: options.get(k, default) for k, default in {
        "grading_pot_fraction": options.get("target_pot_fraction",.01),
        "local_target_pot_fraction": .01, "stop_when": "global"}.items()})
    if job.get("local_cases"):
        request["local_cases"] = job["local_cases"]
    if options["keep_checkpoint"]:
        request["checkpoint"] = str(directory / "resume.razz")
    if job.get("resume_job"):
        source = job_dir(job["resume_job"]) / "resume.razz"
        if not source.is_file():
            raise ValueError("The parent solve has no resumable checkpoint")
        if get_job(job["resume_job"])["spot"] != job["spot"]:
            raise ValueError("Resuming cannot change boards, ranges or rules")
        request["resume_from"] = str(source)
    return request


def plan(body: SolveInput) -> dict:
    spot = normalize_spot(body.spot)
    (WORKSPACE / "tmp").mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=WORKSPACE / "tmp") as temporary:
        path = Path(temporary)
        request = dict(
            spot=spot,
            output=str(path / "plan.json"),
            memory_mb=10240,
            threads=body.options.threads,
        )
        atomic_json(path / "request.json", request)
        result = run_native("plan", path / "request.json", timeout=120)
    result["recommended_memory_mb"] = min(
        10240, int(result["numeric_table_bytes"] / 1024**2) + 1024
    )
    result["fits_selected_memory"] = (
        result["recommended_memory_mb"] <= body.options.memory_mb
    )
    return result


def new_job(body: SolveInput, where: str) -> dict:
    cases = []
    source = body.training_source_job or body.resume_job
    if source and normalize_spot(get_job(source)["spot"]) != normalize_spot(body.spot):
        raise ValueError("Training source must have the same boards, ranges and rules")
    if body.options.stop_when != "global":
        if not source:
            raise ValueError("Local training needs a saved spot with recorded practice decisions")
        cases, _ = saved_decisions(source)
        if not cases:
            raise ValueError("Practise this spot first to record decisions for local training")
    job = dict(
        id=str(uuid.uuid4()),
        title=body.title,
        range_note=body.range_note,
        spot=normalize_spot(body.spot),
        options=body.options.model_dump(),
        resume_job=body.resume_job,
        training_source_job=source,
        local_cases=cases,
        status="awaiting_node" if where == "node" else "running",
        created=time.time(),
        location=where,
    )
    save_job(job)
    return job


def finish_job(identifier: str, result: dict):
    job = get_job(identifier)
    directory = job_dir(identifier)
    job.update(
        status="ready" if result["target_met"] else "partial",
        result=result,
        sha256=digest(directory / "policy.razz"),
        finished=time.time(),
    )
    save_job(job)


def worker(job: dict):
    directory = job_dir(job["id"])
    try:
        CLIENT.close()
        request = native_request(job)
        atomic_json(directory / "request.json", request)
        with (directory / "solver.log").open("w") as log:
            process = subprocess.Popen(
                [str(ENGINE), "solve", str(directory / "request.json")],
                stdout=log,
                stderr=log,
            )
            with PROCESS_LOCK:
                PROCESSES[job["id"]] = process
            code = process.wait()
        if code:
            raise ValueError((directory / "solver.log").read_text()[-4000:])
        result = json.loads((directory / "result.json").read_text())
        if not (directory / "policy.razz").exists():
            job.update(
                status="stopped",
                result=result,
                error="Stopped before a complete iteration could be saved",
            )
            save_job(job)
        else:
            finish_job(job["id"], result)
    except Exception as exc:
        job = get_job(job["id"])
        job.update(status="failed", error=str(exc), finished=time.time())
        save_job(job)
    finally:
        with PROCESS_LOCK:
            PROCESSES.pop(job["id"], None)


def start(body: SolveInput) -> dict:
    with PROCESS_LOCK:
        if active():
            raise ValueError("A solve is already running on this Mac")
        job = new_job(body, "mac")
        PROCESSES[job["id"]] = None
        threading.Thread(target=worker, args=(job,), daemon=True).start()
    return job


def stop(identifier: str):
    with PROCESS_LOCK:
        if identifier not in PROCESSES:
            return
        (job_dir(identifier) / "result.json.stop").touch()
        job = get_job(identifier)
        job["stop_requested"] = True
        save_job(job)


def bundle(body: SolveInput) -> tuple[dict, Path]:
    if body.resume_job:
        raise ValueError(
            "For node resuming, use --resume with the checkpoint already on the node"
        )
    job = new_job(body, "node")
    request = native_request(job)
    request.update(
        output="results/result.json", policy="results/policy.razz", job_id=job["id"]
    )
    if "checkpoint" in request:
        request["checkpoint"] = "results/resume.razz"
    archive = job_dir(job["id"]) / "node-job.tar.gz"
    with tarfile.open(archive, "w:gz") as tar:
        files = [
            ROOT / "LICENSE",
            ROOT / "CMakeLists.txt",
            *sorted((ROOT / "engine").glob("*.h")),
            ROOT / "engine/main.cpp",
            ROOT / "vendor/json.hpp",
            ROOT / "scripts/node_solve.py",
        ]
        for path in files:
            tar.add(path, arcname=str(path.relative_to(ROOT)))
        for name, text in [
            ("request.json", json.dumps(request, indent=2)),
            (
                "run-node.sh",
                '#!/usr/bin/env bash\nset -euo pipefail\ncd "$(dirname "$0")"\ncmake -S . -B build -DCMAKE_BUILD_TYPE=Release\ncmake --build build -j 4\npython3 scripts/node_solve.py --threads "${1:-32}"\n',
            ),
        ]:
            data = text.encode()
            info = tarfile.TarInfo(name)
            info.size = len(data)
            info.mode = 0o755 if name.endswith(".sh") else 0o644
            tar.addfile(info, io.BytesIO(data))
    return job, archive


def import_bundle(path: Path) -> dict:
    directory = job_dir(str(uuid.uuid4()))
    directory.mkdir(parents=True)
    try:
        with tarfile.open(path, "r:gz") as tar:

            def read_json(name, maximum=2 * 1024 * 1024):
                entry = tar.getmember(name)
                if not entry.isfile() or entry.size > maximum:
                    raise ValueError("Invalid result bundle metadata")
                return json.load(tar.extractfile(entry))

            manifest = read_json("manifest.json", 16384)
            request, result = read_json("request.json"), read_json("result.json")
            if manifest.get("format") != "razz-spot-result-v1":
                raise ValueError("Not a Razz spot result bundle")
            spot = normalize_spot(request["spot"])
            entry = tar.getmember("policy.razz")
            if not entry.isfile() or entry.size > 4 * 1024**3:
                raise ValueError("Policy exceeds the 4 GiB import limit")
            with tar.extractfile(entry) as source, (directory / "policy.razz").open(
                "wb"
            ) as target:
                shutil.copyfileobj(source, target, 1024 * 1024)
        if digest(directory / "policy.razz") != manifest["sha256"]:
            raise ValueError("Result bundle policy checksum failed")
        local = None
        mode = request.get("stop_when", "global")
        if mode == "global":
            metadata = run_native("inspect", directory / "policy.razz", timeout=600)
        else:
            probes = request.get("local_cases", [])
            if not 1 <= len(probes) <= 8:
                raise ValueError("Local node result needs 1–8 frozen practice decisions")
            inspector = PolicyClient()
            try:
                temporary_job = dict(id=directory.name, sha256=manifest["sha256"])
                metadata = inspector.call(temporary_job, {"cmd": "metadata"})
                rows, values = [], []
                for probe in probes:
                    try:
                        feedback = inspector.call(temporary_job, {"cmd": "probe-advice", "probe": probe})
                        covered = feedback["policy"]["covered"]
                        value = feedback["local_regret"]
                        if covered:
                            values.append(value)
                        rows.append(dict(id=probe["id"], covered=covered, local_regret=value))
                    except ValueError as error:
                        rows.append(dict(id=probe.get("id"), covered=False, error=str(error)))
                tolerance = request.get("local_target_pot_fraction", .01) * sum(spot["paid"])
                local = dict(scope="Frozen saved practice decisions only; not all information sets",
                             cases=rows, assessed=len(values), total=len(probes),
                             maximum_regret_chips=max(values) if values else None,
                             tolerance_chips=tolerance,
                             target_met=len(values)==len(probes) and max(values)<=tolerance)
            finally:
                inspector.close()
        global_met = metadata["quality"]["meets_tolerance"]
        result["global_target_met"] = global_met
        if mode == "global":
            result["target_met"] = global_met
        if mode != "global":
            result["local_quality"] = local
            result["target_met"] = local["target_met"] and (global_met if mode == "both" else True)

        if normalize_spot(metadata["spot"]) != spot:
            raise ValueError("Policy boards/ranges differ from the submitted spot")
        for p in range(2):
            if (
                abs(
                    metadata["quality"]["best_response_values"][p]
                    - result["quality"]["best_response_values"][p]
                )
                > 1e-8
            ):
                raise ValueError("Node result quality differs from the played policy")
        job = dict(
            id=directory.name,
            title=request.get("title", "Node result"),
            range_note=metadata["range_note"],
            spot=spot,
            options=options_from_request(request),
            status="ready" if result.get("target_met", metadata["quality"]["meets_tolerance"]) else "partial",
            local_cases=request.get("local_cases", []),
            result=result,
            sha256=manifest["sha256"],
            created=time.time(),
            location="node",
        )
        save_job(job)
        return job
    except (tarfile.TarError, KeyError, TypeError, json.JSONDecodeError) as exc:
        shutil.rmtree(directory)
        raise ValueError("Malformed node result bundle") from exc
    except Exception:
        shutil.rmtree(directory)
        raise


def options_from_request(request):
    from .models import Options

    return Options(
        **{k: request[k] for k in Options.model_fields if k in request}
    ).model_dump()


def initialize():
    (WORKSPACE / "jobs").mkdir(parents=True, exist_ok=True)
    (WORKSPACE / "sessions").mkdir(exist_ok=True)
    for job in list_jobs():
        if job["status"] in {"running", "finalizing"}:
            job["status"] = "interrupted"
            save_job(job)
    marker = WORKSPACE / ".example-installed"
    sample = WORKSPACE / "examples/k78-269"
    if not marker.exists() and (sample / "policy.razz").exists():
        meta = json.loads((sample / "metadata.json").read_text())
        job = dict(
            id=str(uuid.uuid4()),
            title=meta["title"],
            spot=meta["spot"],
            created=time.time(),
            status="ready",
            location="saved example",
            options=options_from_request({}),
            sha256=meta["sha256"],
            result=dict(
                quality={**meta["quality"], "meets_tolerance": True},
                iterations=meta["iterations"],
            ),
        )
        directory = job_dir(job["id"])
        directory.mkdir(parents=True)
        os.link(sample / "policy.razz", directory / "policy.razz")
        save_job(job)
        marker.touch()


def shutdown():
    with PROCESS_LOCK:
        processes = [p for p in PROCESSES.values() if p is not None]
    for process in processes:
        process.terminate()
    for process in processes:
        try:
            process.wait(timeout=10)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()
    CLIENT.close()
