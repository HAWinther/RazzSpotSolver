"""Independent training/grading limits and observable-only local checkpoints."""
import copy
import json
import pytest
from backend.models import SolveInput
from backend.training import decision_probe
from backend.store import get_job, job_dir
from test_product import body, client, solved, wait_job


def test_observable_probe_excludes_hidden_and_future_cards():
    job = dict(spot={})
    internal = dict(hero=0, history="5:1:bet;5:0:call;6:1:check;6:0:bet;6:1:call;7:1:check;",
                    hands=[[0,4,8,12,16,20,24],[1,5,9,13,17,21,25]])
    probe = decision_probe(job, internal, previous=True)
    assert probe["street"] == 6
    assert len(probe["private"]) == 2
    assert probe["history"] == "5:1:bet;5:0:call;6:1:check;"
    changed = copy.deepcopy(internal)
    changed["hands"][1][0:2] = [40,44]
    changed["hands"][0][6] = 48
    changed["hands"][1][6] = 49
    assert decision_probe(job, changed, previous=True) == probe
    visible = decision_probe(job, changed, street=7)
    assert len(visible["private"]) == 3
    assert set(probe) == {"id","hero","street","history","private","sixth"}


def test_local_training_ignores_an_already_met_global_stop_and_keeps_grading_fixed(client, solved):
    session = client.post('/api/sessions', json=dict(job_id=solved['id'],hero=1,seed=13)).json()
    advice = client.post(f'/api/sessions/{session["id"]}/advice').json()
    assert advice['comparison_tolerance'] == pytest.approx(.18)
    assert client.get(f'/api/jobs/{solved["id"]}/training-cases').json()['selected'] >= 1
    request = body(keep_checkpoint=True)
    request.update(resume_job=solved['id'], training_source_job=solved['id'])
    request['options'].update(iterations=50, stop_when='local', local_target_pot_fraction=1e-12,
                              grading_pot_fraction=.01)
    response = client.post('/api/jobs', json=request)
    assert response.status_code == 200, response.text
    frozen = get_job(response.json()['id'])['local_cases']
    assert frozen and all('hands' not in p and 'rng' not in p for p in frozen)
    completed = wait_job(client, response.json()['id'])
    report = completed['result']
    assert report['starting_iterations'] == solved['result']['iterations']
    assert report['iterations'] == report['starting_iterations'] + 50
    assert report['reason'] == 'iteration_budget'
    assert report['global_target_met']
    assert not report['local_quality']['target_met']
    assert report['local_quality']['assessed'] == len(frozen)
    session2 = client.post('/api/sessions',json=dict(job_id=completed['id'],hero=1,seed=13)).json()
    feedback = client.post(f'/api/sessions/{session2["id"]}/advice').json()
    assert feedback['local_regret'] == pytest.approx(report['local_quality']['maximum_regret_chips'],rel=0,abs=1e-10)
    request.update(resume_job=completed['id'], training_source_job=completed['id'])
    request['options'].update(iterations=1,stop_when='global',target_pot_fraction=1e-12)
    further = client.post('/api/jobs',json=request)
    assert further.status_code == 200, further.text
    trained = wait_job(client,further.json()['id'])
    session3 = client.post('/api/sessions',json=dict(job_id=trained['id'],hero=1,seed=13)).json()
    feedback3 = client.post(f'/api/sessions/{session3["id"]}/advice').json()
    assert feedback3['comparison_tolerance'] == pytest.approx(.18)
    assert not feedback3['quality']['meets_tolerance']
    assert feedback3['quality']['meets_grading_tolerance']
    assert feedback3['graded']
    assert not feedback3['grading_reasons']
    # Public sessions carry neither training records nor hidden native state.
    assert 'training_decisions' not in client.get(f'/api/sessions/{session3["id"]}').json()


def test_local_training_requires_cases_and_supports_fresh_training(client, solved):
    invalid = body();invalid['options']['stop_when'] = 'local'
    assert client.post('/api/jobs',json=invalid).status_code == 409
    session = client.post('/api/sessions',json=dict(job_id=solved['id'],hero=1,seed=3)).json()
    client.post(f'/api/sessions/{session["id"]}/advice')
    fresh = body();fresh.update(training_source_job=solved['id'])
    fresh['options'].update(iterations=1,stop_when='both',target_pot_fraction=1e-12,local_target_pot_fraction=1e-12)
    response = client.post('/api/jobs',json=fresh)
    assert response.status_code == 200,response.text
    result = wait_job(client,response.json()['id'])['result']
    assert result['starting_iterations'] == 0
    assert result['stop_when'] == 'both'
    assert not result['target_met']
    assert result['local_quality']['total'] > 0
    assert result['local_quality']['assessed'] == result['local_quality']['total']


def test_local_node_import_remeasures_instead_of_trusting_report(client, solved, tmp_path):
    import io
    import shutil
    import subprocess
    import tarfile
    from backend import jobs
    from backend.store import ROOT
    session = client.post('/api/sessions',json=dict(job_id=solved['id'],hero=1,seed=13)).json()
    client.post(f'/api/sessions/{session["id"]}/advice')
    request = body();request.update(training_source_job=solved['id'])
    request['options'].update(iterations=2,stop_when='local',local_target_pot_fraction=1e-12)
    _, archive = jobs.bundle(SolveInput(**request))
    node = tmp_path/'node';node.mkdir()
    with tarfile.open(archive) as tar:
        tar.extractall(node,filter='data')
    (node/'build').mkdir()
    # Source-only compilation is covered by the ordinary node-export test;
    # use the same Release binaries here to test the new local interchange path.
    for name in ['razz-engine','razz-engine-float64']:
        shutil.copy2(ROOT/'build'/name,node/'build'/name)
    subprocess.run(['python3','scripts/node_solve.py','--threads','1'],cwd=node,
                   check=True,capture_output=True,text=True,timeout=90)
    bundle = node/'results/spot-result.tar.gz'
    with tarfile.open(bundle) as tar:
        files={m.name:tar.extractfile(m).read() for m in tar.getmembers() if m.isfile()}
    native_request=json.loads(files['request.json'])
    assert native_request['local_cases']
    assert all('hands' not in p and 'rng' not in p for p in native_request['local_cases'])
    result=json.loads(files['result.json'])
    assert not result['local_quality']['target_met']
    result['target_met']=True
    result['local_quality']['target_met']=True
    result['local_quality']['maximum_regret_chips']=0
    files['result.json']=json.dumps(result).encode()
    forged=tmp_path/'reported-success.tar.gz'
    with tarfile.open(forged,'w:gz') as tar:
        for name,data in files.items():
            info=tarfile.TarInfo(name);info.size=len(data);tar.addfile(info,io.BytesIO(data))
    imported=client.post('/api/import',content=forged.read_bytes())
    assert imported.status_code==200,imported.text
    checked=imported.json()
    assert checked['status']=='partial'
    assert not checked['result']['target_met']
    assert not checked['result']['local_quality']['target_met']
    assert checked['result']['local_quality']['maximum_regret_chips'] > 0
    assert checked['local_cases']
