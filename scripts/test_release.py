"""No native compiler, network, or writes to the archived data required."""
import hashlib
from pathlib import Path
import subprocess as sp
import shutil
import sys
import tempfile
import unittest

root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root))
from scripts.audit import recalc


class ReviewTests(unittest.TestCase):
    def cli(self,*args):
        return sp.run([sys.executable,'-B',root/'scripts/reproduce.py',*args],capture_output=True,text=True)

    def test_read_only(self):
        def snapshot():
            return {p:(p.stat().st_mtime_ns,hashlib.sha256(p.read_bytes()).hexdigest())
                    for p in (root/'results').rglob('*') if p.is_file()}
        before=snapshot()
        result=self.cli('verify')
        self.assertEqual(result.returncode,0,result.stderr)
        self.assertEqual(before,snapshot())

    def test_changed_summary(self):
        with tempfile.TemporaryDirectory() as scratch:
            folder=Path(scratch)
            for path in (root/'results/raw/arm64').glob('*.csv'):
                shutil.copy(path,folder)
            (folder/'summary.csv').write_text('incorrect\n')
            with self.assertRaisesRegex(ValueError,'Recomputed'):
                recalc(folder,False)

    def test_corrupt_archive(self):
        with tempfile.TemporaryDirectory() as scratch:
            path=Path(scratch)/'UOV-R3.zip'
            path.write_bytes(b'corrupt')
            result=self.cli('fetch','--archives',scratch,'--suite','micro')
            self.assertNotEqual(result.returncode,0)
            self.assertIn('Wrong SHA256',result.stderr)
            self.assertEqual(path.read_bytes(),b'corrupt')

    def test_tamper(self):
        with tempfile.TemporaryDirectory() as scratch:
            folder=Path(scratch)
            (folder/'environment.json').write_text('{}')
            (folder/'sha256sums').write_text('0'*64+'  environment.json\n')
            result=self.cli('verify','--run',scratch)
            self.assertNotEqual(result.returncode,0)
            self.assertIn('SHA256 mismatch',result.stderr)


if __name__=='__main__':
    unittest.main()
