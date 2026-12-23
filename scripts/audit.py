"""Validate recorded measurements. Never run native code or edit the source data."""
import csv
import hashlib
import json
import math
import re
import shutil
import statistics
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PQC = ROOT/"scripts"
X = ROOT/"results/raw/x86_64"
ARM = ROOT/"results/raw/arm64"


def require(test, message):
    if not test:
        raise ValueError(message)


def rows(p):
    with p.open(newline="",encoding="utf8") as f:
        return list(csv.DictReader(f))


def hashes(base, manifest):
    entries = {}
    for line in manifest.read_text().splitlines():
        digest, name = line.split("  ", 1)
        require(name not in entries and (base/name).resolve().is_relative_to(base.resolve()),name)
        entries[name] = digest
        path = base/name
        if base==X and name.endswith('summary.csv'):
            path=ROOT/'results/processed/x86_64'/name
        require(hashlib.sha256(path.read_bytes()).hexdigest()==digest, f"SHA256 mismatch: {name}")
    require(entries, "Empty manifest")
    print(f"SHA256 OK: {len(entries)} files")
    return entries


def control_check(path):
    tests = rows(path)
    expected={(alg,case) for alg in ('ML-DSA-44','Falcon-512-padded','ED25519','HMAC-SHA256')
              for case in ('valid','changed_message','random_proof')}
    require(len(tests)==12 and {(r['algorithm'],r['scenario']) for r in tests}==expected,path)
    for r in tests:
        values=[float(r[f'r{i}_us']) for i in range(1,10)]
        require(all(math.isfinite(v) and v>0 for v in values),path)
        require(statistics.median(values)==float(r['median_us']),f"{path}: median")
        require(int(r['payload_B'])==96+int(r['proof_B']),path)


def micro_check(path):
    data=rows(path)
    cases=[('valid',2**i) for i in range(7)]+[(case,64) for case in ('random','changed','sparse')]
    expected={(case,n,mode) for case,n in cases for mode in ('full','simd','secret','adaptive','legacy')}
    require(len(data)==50 and {(r['input'],int(r['group']),r['policy']) for r in data}==expected,path)
    for r in data:
        n=int(r['group'])
        calls=int(r['full_calls'])
        require(0<=calls<=n and (calls==n or (r['input']!='valid' and r['policy']!='full')),path)
        require(abs(float(r['us_group'])/n-float(r['us_packet']))<0.00011,path)


def check_gateway(d, x86):
    cases={'gateway':151,'groups':30,'cohorts':96}
    if x86:
        cases['repeat']=68
    trials=packets=valid=0
    for stem,count in cases.items():
        records=rows(d/(stem+'.csv'))
        require(len(records)==count,stem)
        for r in records:
            kind=r['distribution']
            n=int(r['packets'])
            hits=int(r['valid'])
            require(n==(100032 if kind=='sweep' else 8192),stem)
            require(hits==dict(sweep=782,empty=0,one=128,four=512).get(kind,64),stem)
            require(hits<=int(r['full_calls'])<=n and float(r['pps'])>0,stem)
            require(1<=int(r['peak_workers'])<=int(r['workers']),stem)
            q=[float(r[f'p{k}_us']) for k in ('50','95','99','999')]
            require(q==sorted(q) and all(math.isfinite(v) and v>=0 for v in q), stem)
            trials+=1
            packets+=n
            valid+=hits
    print(f"UDP: {trials} trials, {packets:,} packets, {valid:,} valid")


def recalc(d,x86):
    output=ROOT/"results/processed"/d.name if d in (ARM,X) else d
    # Original writers default to files beside their own source; use scratch copies.
    with tempfile.TemporaryDirectory(prefix="audit-spa-") as name:
        tmp=Path(name)
        for path in d.glob('*.csv'):
            if not path.name.endswith('summary.csv'):
                shutil.copyfile(path,tmp/path.name)
        for script in ('summarize.py','compare_rotation.py'):
            shutil.copyfile(PQC/"uov"/script,tmp/script)
            subprocess.run([sys.executable,'-B',tmp/script],check=True,capture_output=True)
        if x86:
            subprocess.run([sys.executable,'-B',PQC/'x86/validate.py',tmp,'--repeat-only'],check=True)
        for name in ('summary','groups_summary','rotation_summary')+(('repeat_summary',) if x86 else ()):
            path=output/(name+'.csv')
            require(rows(path)==rows(tmp/path.name),f"Recomputed table differs: {path}")
    check_gateway(d,x86)
    main=rows(output/'summary.csv')
    for r in main:
        if r['distribution']=='spread' and r['workers']=='4' and r['keys']=='100000':
            print(f"  {r['mode']:9} {float(r['pps']):,.0f} pps, P99 {r['p99_us']} us")


def check_mayo(data, check):
    for text in (data,check):
        require(text.count("400 projected output comparisons passed")==2,"MAYO KAT")
        for count in [383680,91805]:
            require(f"{count} individual writes checked" in text,"MAYO layout")
    require(len(re.findall(r'^\w+_us [\d.]+  full_calls ',data,re.M))==24,"MAYO timings")


def check_snova(text):
    require(text.count('100 valid and 200 changed inputs matched all three paths')==3,"SNOVA KAT")
    for kind in ['changed','random_invalid','valid']:
        require(text.count('\n'+kind+' api_us=')==3,"SNOVA timings")


def check_classic(text):
    require('2400 scalar-vs-NEON projected values OK' in text and 'All positions OK' in text,
            "classic validation markers")


def validate_run(d,meta):
    stages=meta['stages']
    x86=meta['architecture']=='x86_64'
    require(bool(stages) and set(stages)<={'classic','gateway','micro','controls','mayo','snova'},'Unknown stages')
    if 'micro' in stages:
        micro_check(d/'micro.csv')
        require('bit 63 OK' in (d/'micro.check').read_text(),'UOV threshold tests')
        if x86:
            require('10176 row checks OK' in (d/'rows.txt').read_text(),'UOV row tests')
    if 'gateway' in stages:
        recalc(d,x86)
    if 'controls' in stages:
        control_check(d/'controls.csv')
    if 'mayo' in stages:
        check_mayo((d/'mayo.txt').read_text(),(d/'check.txt').read_text())
    if 'snova' in stages:
        check_snova((d/'snova.txt').read_text())
    if 'classic' in stages:
        check_classic((d/'classic.txt').read_text())


def verify(run_dir=None):
    if run_dir is not None:
        d=run_dir.resolve()
        require('environment.json' in hashes(d,d/'sha256sums'),'Missing environment record')
        meta=json.loads((d/'environment.json').read_text())
        require(meta['status']=='complete','Incomplete run')
        validate_run(d,meta)
        print('PASS: new run',d)
        return
    listed=hashes(ROOT,ROOT/'SHA256SUMS')
    expected={p.relative_to(ROOT).as_posix() for p in (ROOT/'results/raw').rglob('*')
              if p.is_file() and not p.name.startswith('.')}
    require(set(listed)==expected,'Missing or extra raw files')
    hashes(X,X/'sha256sums')
    print('ARM')
    recalc(ARM,False)
    micro_check(ARM/'micro.csv')
    control_check(ARM/'controls.csv')
    check_mayo((ARM/'mayo.txt').read_text(),(ARM/'sanitizer.txt').read_text())
    check_snova((ARM/'snova.txt').read_text())
    check_classic((ARM/'classic.txt').read_text())
    print('x86')
    validate_run(X,dict(architecture='x86_64',stages=['micro','gateway','controls','mayo','snova']))
    print('PASS: rebuilt UDP summaries, control medians, verification markers and file integrity')
