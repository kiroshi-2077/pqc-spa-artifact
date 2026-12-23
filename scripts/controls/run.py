"""Offline benchmark. Usage: python3 run.py /path/to/Falcon-impl-20211101.zip"""
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile

SOURCE = Path(__file__).resolve().parents[2] / "benchmarks/controls" / ('controls.c')
FOLDER = 'Falcon-impl-20211101'
SHA = 'd9f982bd825b9903b57b686d6d26018dac173a1dff09f224cc39302f9d85a595'
FILES = 'codec common falcon fft fpr keygen rng shake sign vrfy'.split()


def run(archive, work):
    if hashlib.sha256(archive.read_bytes()).hexdigest() != SHA:
        raise ValueError('Expected the official Falcon-impl-20211101.zip')
    with zipfile.ZipFile(archive) as z:
        for name in [*(base + '.c' for base in FILES), 'config.h', 'falcon.h', 'fpr.h', 'inner.h']:
            z.extract(FOLDER + '/' + name, work)
    falcon = work / FOLDER
    prefix = Path(os.getenv('OPENSSL_PREFIX', '/opt/homebrew/opt/openssl@3'))
    flags = [os.environ.get('CC','clang'), '-O3', '-std=gnu11' if sys.platform=='linux' else '-std=c11',
             '-I'+str(falcon), '-I'+str(prefix/'include')]
    subprocess.run([*flags, SOURCE, *(falcon/(name+'.c') for name in FILES),
                    '-L'+str(prefix/'lib'), '-lcrypto', '-lm', '-o', work/'bench'],
                   cwd=work, check=True)
    subprocess.run([work/'bench'], cwd=work, check=True)


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    with tempfile.TemporaryDirectory(prefix='spa-controls-') as tmp:
        run(Path(sys.argv[1]).resolve(), Path(tmp))
