"""Verify raw results and emit the per-policy distribution for the warm-set study."""
import csv, hashlib, statistics, sys
from pathlib import Path

if not __debug__:
    raise RuntimeError("Run with assertions enabled")
root=Path(sys.argv[1]) if len(sys.argv)>1 else Path('results')
def read(stem):
    with (root/(stem+'.csv')).open() as f:
        return list(csv.DictReader(f))

manifest=root/'sha256sums'
if manifest.exists():
    for record in manifest.read_text().splitlines():
        digest, name=record.split()
        assert hashlib.sha256((root/name).read_bytes()).hexdigest()==digest,name
packets=valid=trials=0
repeat_only = '--repeat-only' in sys.argv[2:]
for name,n in [('gateway',151),('groups',30),('cohorts',96),('repeat',68)]:
    if repeat_only and name!='repeat':
        continue
    rows=read(name)
    assert len(rows)==n
    for row in rows:
        group=row['distribution']
        count=int(row['packets'])
        assert count==(100032 if group=='sweep' else 8192)
        hits=int(row['valid'])
        assert hits==dict(sweep=782,empty=0,one=128,four=512).get(group,64)
        assert hits<=int(row['full_calls'])<=count and int(row['unique'])<=int(row['keys'])
        assert int(row['peak_workers'])<=int(row['workers'])
        if group=='sweep':assert int(row['unique'])==100000
        if row['mode']=='full':assert int(row['full_calls'])==count
        lat=[float(row[k]) for k in ('p50_us','p95_us','p99_us','p999_us')]
        assert lat==sorted(lat)
        packets+=count
        valid+=hits
        trials+=1
print(trials,packets,valid)
if not repeat_only:
    for filename in ('mayo.txt','check.txt'):
        assert (root/filename).read_text().count('400 projected output comparisons passed')==2
    assert (root/'snova.txt').read_text().count('100 valid and 200 changed inputs')==3
    assert len(read('controls'))==12
    assert len(read('micro'))==50
    assert '10176 row checks OK' in (root/'rows.txt').read_text()
report=[]
rates={}
for mode in ('full','simd','secret','adaptive'):
    sample=[r for r in read('repeat') if r['mode']==mode and int(r['rep'])>=0]
    assert [int(r['rep']) for r in sample]==list(range(16))
    assert all(int(r['new_rows'])>=0 and int(r['unique'])==8186 for r in sample)
    rates[mode]=[int(r['pps']) for r in sample]
    q=statistics.quantiles(rates[mode],n=4,method='exclusive')
    fields=['p99_us','valid_p99_us','full_calls']
    report.append([mode,*q,*(round(statistics.median(float(r[k]) for r in sample),4) for k in fields)])
with (root/'repeat_summary.csv').open('w',newline='') as f:
    out=csv.writer(f)
    out.writerow(['mode','q1_pps','median_pps','q3_pps','median_p99_us','median_valid_p99_us','median_full_calls'])
    out.writerows(report)
for k in ('full','simd','secret'):
    ratios=[a/b for a,b in zip(rates['adaptive'],rates[k])]
    print('adaptive compared with',k,'wins',sum(r>1 for r in ratios),'median paired ratio',statistics.median(ratios))
