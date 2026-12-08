"""Alternating updates must match literal half commits and remain cancellable."""
import os
from pathlib import Path
import subprocess
import pytest

@pytest.mark.parametrize('precision',['float32','float64'])
def test_alternating_matches_literal_reference_and_rolls_back(tmp_path, precision):
    root=Path(__file__).resolve().parents[1]
    target=tmp_path/'alternating'
    command=[os.environ.get('CXX','/usr/bin/clang++' if os.uname().sysname=='Darwin' else 'c++'),'-std=c++17','-O2','-pthread','-lz','-I',str(root/'engine'),str(root/'tests/player_updates_harness.cpp'),'-o',str(target)]
    if precision=='float32':command.insert(1,'-DRAZZ_RANK_FLOAT32=1')
    subprocess.run(command,check=True,capture_output=True,timeout=180)
    result=subprocess.run([str(target)],capture_output=True,text=True,timeout=120)
    assert result.returncode==0,result.stderr
    assert result.stdout.strip()=='{"ok":true}'


def test_native_resume_retains_schedule_and_legacy_defaults(tmp_path):
    import json
    import copy
    from backend.engine import ENGINE
    from backend.presets import presets
    def solve(name, **options):
        request=dict(spot=copy.deepcopy(presets()[0]['spot']),iterations=3,seconds=120,memory_mb=1024,threads=2,target_pot_fraction=1e-12,
                     output=str(tmp_path/f'{name}.json'),checkpoint=str(tmp_path/f'{name}.razz'))
        request.update(options)
        path=tmp_path/f'{name}.request.json';path.write_text(json.dumps(request))
        run=subprocess.run([str(ENGINE),'solve',str(path)],check=True,capture_output=True,text=True,timeout=120)
        return json.loads(run.stdout)
    initial=solve('alternating')
    assert initial['player_updates']=='alternating'
    resumed=solve('resumed',resume_from=str(tmp_path/'alternating.razz'),iterations=2)
    fresh=solve('fresh',iterations=5)
    assert resumed['player_updates']=='alternating'
    assert resumed['quality']==fresh['quality']
    legacy_reference=solve('legacy-reference',player_updates='simultaneous',iterations=50)
    assert legacy_reference['source_quality']['value_seat0']==pytest.approx(-9.009326984264206,abs=2e-6,rel=0)
    simultaneous=solve('simultaneous',player_updates='simultaneous')
    continued=solve('simultaneous-resumed',resume_from=str(tmp_path/'simultaneous.razz'),iterations=2)
    expected=solve('simultaneous-fresh',player_updates='simultaneous',iterations=5)
    assert continued['player_updates']=='simultaneous'
    assert continued['quality']==expected['quality']
    # Exercise the separately installed binary too; pre-change headers omit the schedule.
    legacy_engine=Path(__file__).resolve().parents[1]/'build/razz-engine'
    if legacy_engine.resolve()!=Path(ENGINE).resolve():
        req=tmp_path/'legacy.request.json';legacy=json.loads((tmp_path/'simultaneous.request.json').read_text())
        legacy.update(output=str(tmp_path/'legacy.json'),checkpoint=str(tmp_path/'legacy.razz'));legacy.pop('player_updates')
        req.write_text(json.dumps(legacy))
        production=subprocess.run([str(legacy_engine),'solve',str(req)],check=True,capture_output=True,text=True,timeout=120)
        production_schedule=json.loads(production.stdout).get('player_updates','simultaneous')
        legacy_resumed=solve('legacy-resumed',resume_from=str(tmp_path/'legacy.razz'),iterations=2)
        assert legacy_resumed['player_updates']==production_schedule
        assert legacy_resumed['quality']==(expected if production_schedule=='simultaneous' else fresh)['quality']
