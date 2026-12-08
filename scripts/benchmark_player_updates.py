#!/usr/bin/env python3
"""Compare equal two-traversal DCFR sweeps with exact best-response curves.
Build tests/player_updates_harness.cpp with Release flags, then pass --engine.
Output stays outside Git; run pairs sequentially to avoid timing contention.
"""
import argparse
import json
from pathlib import Path
import subprocess
import time

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--engine',type=Path,required=True)
parser.add_argument('--output',type=Path,required=True)
parser.add_argument('--iterations',type=int,default=400)
args=parser.parse_args();args.output.mkdir(parents=True,exist_ok=True)
ranks='A23456789TJQK'
base=dict(game='rank-hu-sixth-v1',boards=[list('K78J'),list('269Q')],ranges=[None,None],paid=[9,9],bet=8,bet_cap=4)
cases={ 'sixth-unpaired':base,
 'sixth-paired':dict(base,boards=[list('K77J'),list('269Q')]),
 'sixth-weighted':dict(base,ranges=[[dict(ranks=[a,b],weight=1+(12-i)/4+(12-j)/7) for i,a in enumerate(ranks) for j,b in enumerate(ranks) if j>=i] for _ in range(2)]),
 'river-unpaired':dict(base,game='rank-hu-seventh-v1'),
 'fifth-cap-one':dict(base,game='rank-hu-fifth-v1',boards=[list('K78'),list('269')],bet_cap=1)}
summary=[]
for n,(name,spot) in enumerate(cases.items()):
    for mode in (['simultaneous','alternating'] if n%2==0 else ['alternating','simultaneous']):
        key=f'{name}-{mode}';request=args.output/f'{key}.request.json'
        request.write_text(json.dumps(dict(spot=spot,player_updates=mode,threads=8,iterations=args.iterations)))
        print(f'Starting {key}',flush=True);began=time.monotonic()
        result=subprocess.run([str(args.engine.resolve()),str(request)],check=True,capture_output=True,text=True,timeout=600)
        data=json.loads(result.stdout);(args.output/f'{key}.json').write_text(json.dumps(data,indent=2))
        row=dict(case=name,mode=mode,elapsed_seconds=time.monotonic()-began,final=data['curve'][-1])
        summary.append(row);(args.output/'summary.json').write_text(json.dumps(summary,indent=2))
        print(f"Finished {key}: {row['elapsed_seconds']:.2f}s, {row['final']['quality']['exploitability_mbb']:.5f} mbb",flush=True)
