"""Compare official archives against checked-out upstream code or generated submission trees.
No network or execution of upstream code. See README for generation commands.
"""
from pathlib import Path
from zipfile import ZipFile
import json
import hashlib
import argparse

root = Path(__file__).resolve().parents[1]
sources = json.loads((root/'third_party/sources.json').read_text())
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('archives', type=Path)
parser.add_argument('--uov', type=Path, help='pqov_nist_submission directory')
parser.add_argument('--mayo', type=Path, help='MAYO-C source checkout')
parser.add_argument('--snova', type=Path, help='nist/opt after submission.py')
args = parser.parse_args()
if not (args.uov or args.mayo or args.snova):
    parser.error("choose --uov, --mayo or --snova")


def compare(key, folder, prefix, paths, suffixes):
    spec = sources[key]
    src = args.archives/spec['file']
    if hashlib.sha256(src.read_bytes()).hexdigest()!=spec['sha256']:
        raise ValueError(f"Unexpected archive {src.name}")
    with ZipFile(src) as z:
        names = [s for s in z.namelist() if s.startswith(tuple(prefix+p+'/' for p in paths))
                 and s.endswith(suffixes)]
        mismatches = [s for s in names if z.read(s)!=(folder/s[len(prefix):]).read_bytes()]
        if mismatches or not names:
            raise ValueError(f"{key}: checked {len(names)} entries, differing files {mismatches}")
        print(key, prefix, len(names), 'byte-identical')


if args.uov:
    compare('uov',args.uov,'UOV-R3/',
            ['Reference_Implementation/Ip','Reference_Implementation/nistkat',
             'Optimized_Implementation/neon/Ip','Optimized_Implementation/neon/Ip_pkc',
             'Optimized_Implementation/gfni/Ip_pkc'],('.c','.h'))
if args.mayo:
    for arch in ('NEON','AVX2'):
        compare('mayo',args.mayo,f'MAYO/Additional_Implementations/{arch}/',
                ['src','include','KAT'],('.c','.h','_1.rsp','_2.rsp'))
if args.snova:
    compare('snova',args.snova,'SNOVA_Round3/Optimized_Implementation/',
            ['SNOVA_I_K','SNOVA_I_B','SNOVA_I_S'],('.c','.h'))
