"""Select disposable storage before any test module can import the backend."""
import os
from pathlib import Path
import tempfile

import pytest

TEST_WORKSPACE = Path(tempfile.mkdtemp(prefix="razz-pytest-")).resolve()
os.environ["RAZZ_WORKSPACE"] = str(TEST_WORKSPACE)


@pytest.fixture(scope="session", autouse=True)
def refuse_user_workspace():
    from backend.store import WORKSPACE
    assert WORKSPACE == TEST_WORKSPACE, "Refusing to run tests against a non-test workspace"
