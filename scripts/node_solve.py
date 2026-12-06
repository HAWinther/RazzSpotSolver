#!/usr/bin/env python3
"""Portable node runner: standard library only, no web application dependencies."""

import argparse
import hashlib
import io
import json
from pathlib import Path
import subprocess
import tarfile


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--threads", type=int, default=32)
    parser.add_argument("--request", default="request.json")
    parser.add_argument("--output-dir", default="results")
    parser.add_argument("--resume", type=Path)
    args = parser.parse_args()
    if not 1 <= args.threads <= 128:
        parser.error("threads must be1–128")
    root = Path(__file__).resolve().parents[1]
    request = json.loads(Path(args.request).read_text())
    output = Path(args.output_dir).resolve()
    output.mkdir(parents=True, exist_ok=True)
    if (output / "result.json").exists():
        parser.error("Results exist; choose a new --output-dir")
    request.update(
        threads=args.threads,
        output=str(output / "result.json"),
        policy=str(output / "policy.razz"),
    )
    if request.get("checkpoint"):
        request["checkpoint"] = str(output / "resume.razz")
    if args.resume:
        request["resume_from"] = str(args.resume.resolve())
    (output / "request.json").write_text(json.dumps(request, indent=2) + "\n")
    print("Solving. Progress:", output / "result.json.progress.json", flush=True)
    subprocess.run(
        [str(root / "build/razz-engine"), "solve", str(output / "request.json")],
        check=True,
    )
    with (output / "policy.razz").open("rb") as stream:
        checksum = hashlib.file_digest(stream, "sha256").hexdigest()
    manifest = json.dumps(
        dict(format="razz-spot-result-v1", sha256=checksum), indent=2
    ).encode()
    bundle = output / "spot-result.tar.gz"
    with tarfile.open(bundle, "w:gz") as tar:
        for name in ["request.json", "result.json", "policy.razz"]:
            tar.add(output / name, arcname=name)
        entry = tarfile.TarInfo("manifest.json")
        entry.size = len(manifest)
        tar.addfile(entry, io.BytesIO(manifest))
    print("Import this file in the Mac app:", bundle, flush=True)


if __name__ == "__main__":
    main()
