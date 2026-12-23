"""Reproduce the offline experiment on Apple silicon. Requires the NIST UOV-R3 zip."""
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile

ARCHIVE_SHA = '13a1c0e9b3c17022c79e611f27e1210471d7ee0a65b4df6cccb872e8b115c7b9'
RSP_SHA = '0ff65c2284215009dfecf873128d6dafa35d4b73d1873da27c9eb87a36a478dd'
SOURCE = Path(__file__).resolve().parents[2] / "benchmarks/classic" / ('bench.c')


def digest(p):
    h = hashlib.sha256()
    with p.open('rb') as f:
        for block in iter(lambda: f.read(2**20), b''):
            h.update(block)
    return h.hexdigest()


def export_vectors(response, output):
    # The reference file includes synthetic secret keys. Export only public fields.
    if digest(response) != RSP_SHA:
        raise ValueError('Unexpected local reference vector set')
    count = 0
    with response.open('rb') as f, output.open('wb') as out:
        for line in f:
            if line.startswith(b'pk = '):
                pk = bytes.fromhex(line[5:].decode('ascii'))
            if line.startswith(b'sm = '):
                sm = bytes.fromhex(line[5:].decode('ascii'))
                count += 1
                if len(pk) != 321300 or len(sm) != 33 * count + 135:
                    raise ValueError('Malformed reference vector')
                out.write(pk)
                out.write(sm)
    if count != 100:
        raise ValueError('Wrong vector count')


def main(archive, work):
    if digest(archive) != ARCHIVE_SHA:
        raise ValueError('Need the exact NIST UOV-R3.zip, see the report')
    ref = work / 'UOV-R3/Reference_Implementation'
    neon = work / 'UOV-R3/Optimized_Implementation/neon/Ip'
    keep = [str(p.relative_to(work)) + '/' for p in (ref/'Ip', ref/'nistkat', neon)]
    with zipfile.ZipFile(archive) as z:
        for name in z.namelist():
            if name.startswith(tuple(keep)) and name.endswith(('.c', '.h')):
                z.extract(name, work)

    ssl = Path(os.getenv('OPENSSL_PREFIX', '/opt/homebrew/opt/openssl@3'))
    def build(src, exe, extra, options):
        flags = ['clang', '-O3', '-std=c11', '-I'+str(src), '-I'+str(ssl/'include')]
        subprocess.run([*flags, *options, *sorted(src.glob('*.c')), *extra,
                        '-L'+str(ssl/'lib'), '-lcrypto', '-o', work/exe], cwd=work, check=True)
    kat = ref / 'nistkat'
    build(ref/'Ip', 'genkat', [kat/'PQCgenKAT_sign.c', kat/'rng.c'], ['-I'+str(kat), '-D_NIST_KAT_'])
    subprocess.run([work/'genkat'], cwd=work, check=True)
    export_vectors(work/'PQCsignKAT_278087.rsp', work/'public.bin')
    build(neon, 'bench', [SOURCE], ['-flax-vector-conversions'])
    subprocess.run([work/'bench', work/'public.bin'], cwd=work, check=True)


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit('python3 run.py /path/to/UOV-R3.zip')
    with tempfile.TemporaryDirectory(prefix='uov-spa-') as temp:
        main(Path(sys.argv[1]).resolve(), Path(temp))
