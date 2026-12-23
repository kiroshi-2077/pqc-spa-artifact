"""Offline build for the Apple silicon reference experiment."""
import hashlib
import os
from pathlib import Path
from subprocess import run
import sys
import zipfile

base = Path(__file__).resolve().parents[2]/"benchmarks/uov"
work = Path(sys.argv[2]).resolve()
src = work / 'UOV-R3/Optimized_Implementation/neon/Ip_pkc'
archive = Path(sys.argv[1]).resolve()
if hashlib.sha256(archive.read_bytes()).hexdigest() != '13a1c0e9b3c17022c79e611f27e1210471d7ee0a65b4df6cccb872e8b115c7b9':
    sys.exit("Expected NIST UOV-R3.zip")
work.mkdir(exist_ok=True, parents=True)
with zipfile.ZipFile(archive) as z:
    for name in z.namelist():
        if name.startswith(str(src.relative_to(work))+'/') and name.endswith(('.c','.h')):
            z.extract(name, work)
ssl = Path(os.environ.get('OPENSSL_PREFIX','/opt/homebrew/opt/openssl@3'))
flags = ['clang','-std=c11','-O3','-flax-vector-conversions','-I'+str(src),'-I'+str(ssl/'include')]
run([*flags,'-c',*sorted(src.glob('*.c'))],check=True,cwd=work)
for c in sorted(base.glob('*.c')):
    run([*flags,'-Wall','-Wextra','-Werror',c,*[work/(s.stem+'.o') for s in sorted(src.glob('*.c'))],
         '-L'+str(ssl/'lib'),'-lcrypto','-pthread','-o',work/c.stem],check=True,cwd=work)
