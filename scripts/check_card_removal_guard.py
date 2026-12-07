#!/usr/bin/env python3
"""One bounded mutation check. Only a disposable copy of engine/ is changed."""

import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def main():
    with tempfile.TemporaryDirectory(prefix="razz-removal-mutation-") as name:
        work = Path(name)
        shutil.copytree(ROOT / "engine", work / "engine")
        shutil.copytree(ROOT / "vendor", work / "vendor")
        header = work / "engine/rank_fifth.h"
        text = header.read_text()
        good = "return double(n) * (n - 1);"
        assert text.count(good) == 1
        header.write_text(
            text.replace(
                good,
                "return double(n) * n; // DELIBERATE missing removal of first seventh card",
            )
        )
        target = work / "mutated-engine"
        compiler = os.environ.get(
            "CXX", "/usr/bin/clang++" if os.uname().sysname == "Darwin" else "c++"
        )
        subprocess.run(
            [
                compiler,
                "-std=c++17",
                "-O2",
                "-pthread",
                "-I",
                str(work / "engine"),
                str(ROOT / "tests/correctness_harness.cpp"),
                "-o",
                str(target),
            ],
            check=True,
            capture_output=True,
            timeout=180,
        )
        env = dict(os.environ, RAZZ_CORRECTNESS_ENGINE=str(target))
        result = subprocess.run(
            [
                str(Path(os.sys.executable)),
                "-m",
                "pytest",
                str(ROOT / "tests/test_correctness.py"),
                "-k",
                "physical_world_best_responses_match_rank_solver",
                "-q",
                "--tb=short",
            ],
            env=env,
            capture_output=True,
            text=True,
            timeout=180,
        )
        print(result.stdout)
        assert result.returncode == 1, (
            "Expected numerical assertion failures, not a broken build or collection error: "
            + result.stderr
        )
        assert "3 failed" in result.stdout, result.stdout
        print(
            json.dumps(
                dict(
                    mutation="seventh draw denominator n*(n-1) changed to n*n",
                    detected=True,
                    failed_guards=3,
                    production_source_unchanged=True,
                )
            )
        )


if __name__ == "__main__":
    main()
