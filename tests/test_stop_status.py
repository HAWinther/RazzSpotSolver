"""Finalization must remain visible even after a page reload."""
import pytest
from backend import store

@pytest.mark.parametrize('state,marker', [
    ('solving', True), ('evaluating', False),
    ('saving_resume_checkpoint', False), ('saving_and_checking_policy', False),
])
def test_library_reports_finalizing(tmp_path, monkeypatch, state, marker):
    monkeypatch.setattr(store, 'WORKSPACE', tmp_path)
    folder = tmp_path / 'jobs' / 'example'
    store.atomic_json(folder / 'job.json', dict(id='example', status='running', created=1))
    store.atomic_json(folder / 'result.json.progress.json', dict(state=state, iterations=27))
    if marker:
        (folder / 'result.json.stop').touch()
    job = store.list_jobs()[0]
    assert job['status'] == 'finalizing'
    assert job['stop_requested'] is marker
    assert job['progress']['iterations'] == 27
