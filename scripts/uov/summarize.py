"""Check the experiment matrix and summarize repeated trials without pooling latencies."""
import csv
from collections import defaultdict
from pathlib import Path
from statistics import median

base=Path(__file__).parent
groups=defaultdict(list)
with (base/'gateway.csv').open() as f:
    for row in csv.DictReader(f):
        key=tuple(row[k] for k in ['keys','distribution','workers','mode'])
        rows=groups[key]
        assert int(row['rep'])==len(rows)
        n=int(row['packets'])
        assert int(row['valid'])==(0 if key[1]=='empty' else (n+127)//128)
        assert int(row['unique'])<=int(key[0]) and int(row['full_calls'])>=int(row['valid'])
        assert int(row['peak_workers'])<=int(key[2])
        if key[3]=='full': assert int(row['full_calls'])==n
        if key[1]=='sweep': assert int(row['unique'])==100000
        if key[1]=='rotate': assert int(row['refreshed'])>0 and int(row['budget_fallbacks'])>0
        if key[1]=='hot': assert int(row['unique'])==64
        rows.append(row)
expected={(str(n),d,str(t),m) for n in (1000,10000,100000) for d in ('hot','spread')
          for t in (1,4) for m in ('full','simd','secret','adaptive')}
expected.update(('100000',d,'4','adaptive') for d in ('sweep','empty','rotate'))
assert set(groups)==expected
fields=['pps','p50_us','p95_us','p99_us','p999_us','valid_p99_us','full_calls',
        'expanded_hits','expanded_misses','refreshed','budget_fallbacks','unique']
with (base/'summary.csv').open('w',newline='') as f:
    out=csv.writer(f)
    out.writerow(['keys','distribution','workers','mode','runs',*fields,'min_pps','max_pps'])
    for key,rows in sorted(groups.items(),key=lambda kv:(int(kv[0][0]),kv[0][1:])):
        assert len(rows)==(1 if key[1]=='sweep' else 3)
        speeds=[int(r['pps']) for r in rows]
        out.writerow([*key,len(rows),*(median(float(r[k]) for r in rows) for k in fields),min(speeds),max(speeds)])
print('Configurations:',len(groups),'Trials:',sum(map(len,groups.values())),
      'Packets:',sum(int(r['packets']) for rows in groups.values() for r in rows))

with (base/'groups.csv').open() as f:
    more=defaultdict(list)
    for row in csv.DictReader(f):
        scenario=row['distribution']
        assert int(row['valid'])=={'one':128,'four':512}[scenario]
        assert int(row['unique'])==512 and int(row['packets'])==8192
        more[scenario,row['mode']].append(row)
assert len(more)==10
with (base/'groups_summary.csv').open('w',newline='') as f:
    out=csv.writer(f)
    fields=['pps','p99_us','valid_p99_us','full_calls','new_rows','switches']
    out.writerow(['input','policy',*fields])
    for key,rows in sorted(more.items()):
        assert len(rows)==3
        out.writerow([*key,*(median(float(r[k]) for r in rows) for k in fields)])
