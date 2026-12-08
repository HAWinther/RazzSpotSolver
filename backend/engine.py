"""Native subprocess boundary. Private session state never reaches the browser."""

import hashlib
import json
import os
from pathlib import Path
import subprocess
import threading

from .store import ROOT, job_dir

ENGINE = Path(os.environ.get("RAZZ_ENGINE", ROOT / "build/razz-engine"))


def digest(path: Path, progress=None) -> str:
    with path.open("rb") as stream:
        if progress is None:
            return hashlib.file_digest(stream, "sha256").hexdigest()
        value = hashlib.sha256()
        total, done = path.stat().st_size, 0
        progress(done, total)
        while chunk := stream.read(4 * 1024 * 1024):
            value.update(chunk)
            done += len(chunk)
            progress(done, total)
        return value.hexdigest()


def run_native(mode: str, path: Path, timeout=600) -> dict:
    result = subprocess.run(
        [str(ENGINE), mode, str(path)], capture_output=True, text=True, timeout=timeout
    )
    if result.returncode:
        raise ValueError(result.stderr[-4000:] or "Native solver failed")
    return json.loads(result.stdout)


class PolicyClient:
    def __init__(self):
        self.lock = threading.RLock()
        self.process = None
        self.key = None
        self.progress_lock = threading.Lock()
        self.load_job = None
        self.load_state = dict(stage="idle", completed=0, total=0)

    def _progress(self, identifier, stage, completed=0, total=0):
        with self.progress_lock:
            self.load_job = identifier
            self.load_state = dict(stage=stage, completed=completed, total=total)

    def loading_progress(self, identifier):
        # Never take the RPC lock: the loader holds it throughout a cold load.
        with self.progress_lock:
            if identifier == self.load_job:
                return dict(self.load_state)
            stage = "waiting" if self.load_state["stage"] not in {"idle", "ready", "failed"} else "idle"
            return dict(stage=stage, completed=0, total=0)

    def close(self):
        with self.lock:
            if self.process:
                # Calls are serialized by this lock. An idle RPC process exits
                # on EOF; SIGTERM is a cooperative solve flag and does not
                # unblock its input loop.
                try:
                    self.process.stdin.close()
                except OSError:
                    pass
                try:
                    self.process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    self.process.kill()
                    self.process.wait()
                for stream in (
                    self.process.stdin,
                    self.process.stdout,
                    self.process.stderr,
                ):
                    stream.close()
            self.process = None
            self.key = None
            self._progress(None, "idle")

    def call(self, job: dict, message: dict):
        with self.lock:
            path = job_dir(job["id"]) / "policy.razz"
            if not path.exists():
                raise ValueError("This solve has no saved policy yet")
            key = (job["id"], path.stat().st_mtime_ns, path.stat().st_size)
            if (
                key != self.key
                or self.process is None
                or self.process.poll() is not None
            ):
                self.close()
                self._progress(job["id"], "checking_file")
                try:
                    checksum = digest(path, lambda done, total: self._progress(
                        job["id"], "checking_file", done, total))
                    if checksum != job["sha256"]:
                        raise ValueError("Saved policy changed; checksum verification failed")
                    self.process = subprocess.Popen(
                        [str(ENGINE), "rpc-progress", str(path)],
                        stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                        text=True, bufsize=1,
                    )
                except Exception:
                    self._progress(job["id"], "failed")
                    raise
                self.key = key
            self.process.stdin.write(json.dumps(message, allow_nan=False) + "\n")
            self.process.stdin.flush()
            while True:
                line = self.process.stdout.readline()
                if not line:
                    error = self.process.stderr.read(4000)
                    self.close()
                    self._progress(job["id"], "failed")
                    raise ValueError(error or "Native policy process stopped")
                reply = json.loads(line)
                if reply.get("event") == "load_progress":
                    self._progress(job["id"], reply["stage"], reply["completed"], reply["total"])
                    continue
                if not reply["ok"]:
                    raise ValueError(reply["error"])
                return reply["result"]



CLIENT = PolicyClient()
