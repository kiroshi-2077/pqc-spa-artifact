"""Reproduce offline SNOVA R3 signature verification measurements from NIST's zip."""
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from zipfile import ZipFile

ZIP_SHA256 = "93f36a50f816a7222290e4b5f66b4086fe5c16e84d2d0e2bef4afd0cfaf18b15"
SRC = Path(__file__).resolve().parents[2] / "benchmarks/snova" / ("bench.c")


def replace_once(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f"Unexpected reference source near {old}")
    return text.replace(old, new)


def add_filter(src):
    # Keep the complete verifier intact. A temporary copy of its public output
    # evaluation is used only for early rejection. Nothing modifies signing.
    start = "int SNOVA_NAMESPACE(verify)("
    if src.count(start) != 1:
        raise ValueError("Unknown verification interface")
    check = src[src.index(start):]
    check = replace_once(check, start, "static int prefix_mismatch(")
    check = replace_once(check, "mi < SNOVA_o;", "mi < 1;")
    check = replace_once(check, "i1 < SNOVA_o * SNOVA_lr;", "i1 < SNOVA_lr;")
    check = replace_once(check, "i < GF16_HASH;", "i < SNOVA_lr;")
    # The only public entry point for this path ALWAYS verifies all surviving signatures.
    return src + "\n// Local first-block screening experiment; original verifier above.\n" + check + """
int screened_verify(const expanded_PK *pkx, const uint8_t *sig, const uint8_t *digest, unsigned *full_calls) {
    if (prefix_mismatch(pkx, sig, digest, BYTES_DIGEST) != 0) return -1;
    ++*full_calls;
    return SNOVA_NAMESPACE(verify)(pkx, sig, digest, BYTES_DIGEST);
}
"""


def public_cases(data, out):
    # Published known answer files. Copy only the already public PK and signed message.
    count = 0
    with out.open("wb") as f:
        for line in data.decode("ascii").splitlines():
            label, _, value = line.partition(" = ")
            if label == "pk":
                pk = bytes.fromhex(value)
            if label == "msg":
                msg = bytes.fromhex(value)
            if label == "sm":
                sm = bytes.fromhex(value)
                count += 1
                if len(msg) != 33 * count or not sm.endswith(msg):
                    raise ValueError("Unexpected KAT layout")
                f.write(pk)
                f.write(sm)
    if count != 100:
        raise ValueError("Unexpected KAT count")


def main(path):
    if hashlib.sha256(path.read_bytes()).hexdigest() != ZIP_SHA256:
        raise ValueError("Use the pinned NIST SNOVA_Round3.zip")
    with ZipFile(path) as z, tempfile.TemporaryDirectory(prefix="snova-spa-") as tmp:
        for name in ("SNOVA_I_K", "SNOVA_I_B", "SNOVA_I_S"):
            d = Path(tmp) / name
            d.mkdir()
            prefix = f"SNOVA_Round3/Optimized_Implementation/{name}/"
            for member in z.namelist():
                if member.startswith(prefix) and member.endswith((".c", ".h", "LICENSE")):
                    (d / Path(member).name).write_bytes(z.read(member))
            src = (d / "snova_opt_16.c").read_text()
            (d / "screen.c").write_text(add_filter(src))
            public_cases(z.read(f"SNOVA_Round3/KAT/{name}/PQCsignKAT_{name}.rsp"), d/"kat.bin")
            subprocess.run([os.environ.get("CC","clang"), "-std=gnu11" if sys.platform=="linux" else "-std=c11",
                            "-O3", "-I.", SRC, "screen.c",
                            "symmetric.c", "rng.c", "sign.c", "aes.c", "-o", "bench"],
                           cwd=d, check=True)
            subprocess.run([d / "bench"], cwd=d, check=True)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("python3 run.py /path/to/SNOVA_Round3.zip")
    main(Path(sys.argv[1]).resolve())
