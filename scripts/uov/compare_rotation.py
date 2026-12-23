"""Compare two renewal schedules over paired 16-slot cycles."""
from pathlib import Path
from statistics import median
import csv

base = Path(__file__).parent
with (base/'cohorts.csv').open() as f:
    rows=list(csv.DictReader(f))
assert len(rows)==96
with (base/'rotation_summary.csv').open('w',newline='') as f:
    out=csv.writer(f)
    out.writerow(['schedule','cycle','pps','median_window_p99_us','max_window_p99_us','full_calls','refreshed','fallback_groups','not_renewed_at_end'])
    for name in ('synchronous','staggered'):
        for cycle in range(3):
            seq=[r for r in rows if r['distribution']==name and int(r['rep'])//16==cycle]
            assert [int(r['rep'])%16 for r in seq]==list(range(16))
            assert all(int(r['valid'])==64 and int(r['packets'])==8192 and int(r['unique'])==8186 for r in seq)
            p99=[float(r['p99_us']) for r in seq]
            pps=round(16/sum(1/float(r['pps']) for r in seq))
            total=lambda k:sum(int(r[k]) for r in seq)
            assert total('refreshed')<=8186
            out.writerow([name,cycle,pps,median(p99),max(p99),total('full_calls'),total('refreshed'),
                          total('budget_fallbacks'),8186-total('refreshed')])
