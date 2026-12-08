#!/usr/bin/env python3
"""Run fixed fifth-street readiness cases through the app, then grade real hands.

The app owns each solve; cases appear in Library and existing jobs are preserved.
Run one instance at a time. Policies stay in Library rather than being duplicated.
Use --quick only against a disposable app workspace to check the workflow.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import random
import time
from urllib.request import Request, urlopen

ROOT = Path(__file__).resolve().parents[1]
RANKS = 'A23456789TJQK'


def atomic_json(path, data):
    temp = path.with_suffix(path.suffix + '.tmp')
    temp.write_text(json.dumps(data, indent=2, allow_nan=False) + '\n')
    temp.replace(path)


def api(base, path, body=None):
    data = None if body is None else json.dumps(body).encode()
    request = Request(base + '/api' + path, data=data,
                      headers={'Content-Type': 'application/json'})
    with urlopen(request, timeout=120) as response:
        return json.load(response)


def frozen_cases(quick=False):
    base = dict(game='rank-hu-fifth-v1', boards=[list('K78'), list('269')],
                ranges=[None, None], dead=[], paid=[9, 9], bet=8, bet_cap=4)
    weights = [dict(ranks=[a, b], weight=1+(12-i)/4+(12-j)/7)
               for i, a in enumerate(RANKS)
               for j, b in enumerate(RANKS) if j >= i]
    cases = [dict(name='unpaired', spot=base),
             dict(name='paired', spot=dict(base, boards=[list('K77'), list('269')])),
             dict(name='nonuniform', spot=dict(base, ranges=[weights, weights]))]
    if quick:
        return [dict(name='control', spot=dict(base, bet_cap=1, ranges=[
            [dict(ranks=list('A3'), weight=1)], [dict(ranks=list('A4'), weight=1)]]))]
    return cases


def assess(policy, folder, seeds):
    import subprocess
    # One native loader is reused; only observable probes and feedback are saved.
    with (folder / 'assessment-native.log').open('w') as log:
        process = subprocess.Popen([str(ROOT/'build/razz-engine'), 'rpc', str(policy)],
                                   stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                   stderr=log, text=True, bufsize=1)
        def rpc(message):
            process.stdin.write(json.dumps(message)+'\n'); process.stdin.flush()
            line = process.stdout.readline()
            if not line:
                raise RuntimeError('Assessment RPC ended; see assessment-native.log')
            reply = json.loads(line)
            if not reply['ok']:
                raise RuntimeError(reply['error'])
            return reply['result']
        began = time.monotonic()
        decisions = []
        try:
            metadata = rpc(dict(cmd='metadata'))
            load_seconds = time.monotonic()-began
            for mode_index, mode in enumerate(['profile', 'passive']):
                for hero in [0, 1]:
                    for offset in range(seeds):
                        seed = 8000+mode_index*100+hero*1000+offset
                        rng = random.Random(seed+90000)
                        state = rpc(dict(cmd='new', hero=hero, seed=seed))
                        for step in range(30):
                            view = state['view']
                            if view['terminal']:
                                break
                            feedback = rpc(dict(cmd='advice', internal=state['internal']))
                            internal = state['internal']
                            private = sorted(c//4 for c in internal['hands'][hero][:2])
                            if view['street'] == 7:
                                private.append(internal['hands'][hero][6]//4)
                            probe = dict(hero=hero, street=view['street'], history=internal['history'],
                                         private=private, sixth=[h[5]//4 for h in internal['hands']]
                                         if view['street'] >= 6 else None)
                            probe['id'] = hashlib.sha256(json.dumps(probe, sort_keys=True).encode()).hexdigest()[:20]
                            covered = feedback['policy']['covered']
                            decisions.append(dict(mode=mode, seed=seed, hero=hero, step=step,
                                street=view['street'], covered=covered, graded=feedback['graded'],
                                local_regret=feedback['local_regret'],
                                comparison_tolerance=feedback['comparison_tolerance'], probe=probe))
                            atomic_json(folder/'decisions.json', decisions)
                            actions = feedback['policy']['actions']
                            if mode == 'profile':
                                action = rng.choices(actions, weights=feedback['policy']['probabilities'])[0]
                            else:
                                action = next(a for a in ['check','call'] if a in actions)
                            state = rpc(dict(cmd='step', internal=internal, action=action))
                        else:
                            raise RuntimeError('Hand did not terminate in 30 hero actions')
                        print(f"  assessed {mode} seat {hero+1} seed {seed}", flush=True)
        finally:
            process.stdin.close()
            try:
                process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                process.terminate(); process.wait(timeout=10)
        def group(rows):
            return dict(decisions=len(rows), graded=sum(r['graded'] for r in rows),
                graded_fraction=sum(r['graded'] for r in rows)/len(rows) if rows else None,
                strict_local_passes=sum(r['covered'] and r['local_regret'] <= .001*sum(metadata['spot']['paid']) for r in rows),
                maximum_local_regret=max((r['local_regret'] for r in rows), default=None),
                streets=dict(Counter(str(r['street']) for r in rows)))
        report = dict(scope='Fixed seeded hands; profile and passive-path samples, not all information sets',
            seeds_per_seat_per_mode=seeds, load_seconds=load_seconds,
            elapsed_seconds=time.monotonic()-began, profile=group([r for r in decisions if r['mode']=='profile']),
            passive=group([r for r in decisions if r['mode']=='passive']),
            by_street={str(s):group([r for r in decisions if r['street']==s]) for s in [5,6,7]})
        atomic_json(folder/'assessment.json', report)
        return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--base-url', default='http://127.0.0.1:8787')
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--workspace', type=Path, default=ROOT/'workspace')
    parser.add_argument('--seconds', type=int, default=600)
    parser.add_argument('--seeds', type=int, default=8)
    parser.add_argument('--quick', action='store_true')
    parser.add_argument('--cases', type=Path, help='Explicit additional conditional cases, frozen into the campaign manifest')
    parser.add_argument('--title-prefix', default='Readiness 0.1%')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    if (args.output/'manifest.json').exists():
        parser.error('Use a new output directory; existing campaign is immutable')
    if api(args.base_url, '/health')['active_solve']:
        parser.error('A Mac solve is already running; leave it untouched')
    cases = json.loads(args.cases.read_text()) if args.cases else frozen_cases(args.quick)
    if not cases or any(not c.get('name') or '/' in c['name'] or c['name'] in {'.','..'} for c in cases):
        parser.error('Cases need safe, nonempty names')
    if len({c['name'] for c in cases}) != len(cases):
        parser.error('Case names must be unique')
    manifest = dict(cases=cases, quick_control=args.quick, target_pot_fraction=.001,
        grading_pot_fraction=.01, practical_wall_limit_seconds=600,
        profile_graded_fraction_gate=.9, seeds_per_seat_per_mode=args.seeds,
        nonuniform_weights='1 + (12-rank_index_low)/4 + (12-rank_index_high)/7 per physical combo; full support',
        engine_sha256=hashlib.sha256((ROOT/'build/razz-engine').read_bytes()).hexdigest())
    atomic_json(args.output/'manifest.json', manifest)
    summary = []
    for case in cases:
        folder = args.output/case['name']; folder.mkdir()
        body = dict(title=f"{args.title_prefix} · {case['name']} · cap {case['spot']['bet_cap']}",
            spot=case['spot'], range_note='Conditional analysis ranges; uniform or synthetic full-support low-card-biased weights. No upstream equilibrium claim.',
            options=dict(iterations=1000, seconds=args.seconds, memory_mb=10240, threads=8,
                target_pot_fraction=.001, grading_pot_fraction=.01, keep_checkpoint=False))
        atomic_json(folder/'input.json', body)
        plan = api(args.base_url, '/plan', body); atomic_json(folder/'plan.json', plan)
        print(f"Starting {case['name']}: {plan.get('numeric_table_bytes')} table bytes", flush=True)
        began = time.monotonic(); job = api(args.base_url, '/jobs', body)
        atomic_json(folder/'job.json', job)
        print('  Library job', job['id'], flush=True)
        last = None
        while job['status'] in ['running','finalizing']:
            time.sleep(2)
            job = next(j for j in api(args.base_url, '/jobs') if j['id']==job['id'])
            progress = job.get('progress', {})
            message = (job['status'], progress.get('state'), progress.get('iterations'))
            if message != last:
                print(' ', message, flush=True); last = message
            atomic_json(folder/'job.json', job)
            if time.monotonic()-began > args.seconds+660:
                raise RuntimeError('Job exceeded native training plus finalization limits; inspect Library')
        wall = time.monotonic()-began
        record = dict(case=case['name'], job_id=job['id'], status=job['status'],
                      observed_wall_seconds=wall, result=job.get('result'), error=job.get('error'))
        if job.get('has_policy'):
            policy = args.workspace/'jobs'/job['id']/'policy.razz'
            record['assessment'] = assess(policy, folder, args.seeds)
        profile = record.get('assessment', {}).get('profile', {})
        record['pack_gate_passed'] = bool((job.get('result') or {}).get('target_met') and wall<=600
            and (profile.get('graded_fraction') or 0)>=.9
            and all(record['assessment']['by_street'][str(s)]['decisions'] for s in range(
                {'rank-hu-fifth-v1':5,'rank-hu-sixth-v1':6,'rank-hu-seventh-v1':7}[case['spot']['game']],8)))
        summary.append(record); atomic_json(args.output/'summary.json', summary)
        print(f"Finished {case['name']}: wall={wall:.1f}s pack_gate={record['pack_gate_passed']}", flush=True)
    print('All campaign pack gates passed:', all(r['pack_gate_passed'] for r in summary), flush=True)


if __name__ == '__main__':
    main()
