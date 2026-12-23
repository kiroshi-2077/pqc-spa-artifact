"""Build and test the pinned official MAYO Round 3 NEON submission."""
from pathlib import Path
import hashlib, subprocess as sp, sys, tempfile, zipfile
src = Path(__file__).resolve().parents[2] / "benchmarks/mayo" / ('bench.c')
archive = Path(sys.argv[1]).resolve()
if hashlib.sha256(archive.read_bytes()).hexdigest() != 'aeadab9e7a9262bf43a1b763f49043cae842bb3179fd0d7c4f067b72eeb16eeb':
    sys.exit("Expected the Round 3 MAYO.zip from NIST")
with tempfile.TemporaryDirectory(prefix='check-mayo-') as td:
    name='MAYO/Additional_Implementations/NEON/'
    with zipfile.ZipFile(archive) as z:
        for e in z.namelist():
            if e.startswith(name):
                z.extract(e,td)
    root = Path(td)/name
    def run(cmd):
        sp.run(cmd,cwd=root,check=True,stdout=sys.stderr)
    run(['cmake','-S','.','-B','build','-DENABLE_STRICT=OFF','-DENABLE_TESTS=OFF','-DMAYO_BUILD_TYPE=neon','-DENABLE_AESNEON=ON','-DENABLE_PARAMS_DYNAMIC=OFF'])
    run(['cmake','--build','build','--target','mayo_1','mayo_2','mayo_common_sys','-j','4'])
    for var in (1,2):
        vectors = root / 'public.dat'
        with (root / f'KAT/PQCsignKAT_24_MAYO_{var}.rsp').open() as f, vectors.open('wb') as out:
            for line in f:
                if line.startswith(('pk = ', 'sm = ')):
                    out.write(bytes.fromhex(line[5:]))
        extra=['-O1','-fsanitize=address,undefined','-fno-sanitize-recover=all'] if '--check' in sys.argv else ['-O3']
        run(['clang','-std=gnu11','-mcpu=apple-m1','-funroll-loops','-Iinclude','-Isrc','-Isrc/common','-Isrc/neon','-Isrc/generic',
             '-DENABLE_AESNEON','-DMAYO_BUILD_TYPE_NEON','-DMAYO_NEON',f'-DMAYO_VARIANT=MAYO_{var}','-DTARGET_ARM64','-DTARGET_OS_MAC',*extra,src,
             f'build/src/libmayo_{var}.a','build/src/libmayo_common_sys.a','-o','bench'])
        sp.run([root/'bench',vectors],cwd=root,check=True)
