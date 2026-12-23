"""Read-only review and isolated native reruns. Python 3.10+, standard library."""
import argparse
import datetime as dt
import hashlib
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess as sp
import sys
import tempfile

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
ROOT = Path(__file__).resolve().parents[1]
PQC = ROOT / "scripts"
SOURCES = json.loads((ROOT / "third_party/sources.json").read_text())
PYTHON = [sys.executable, "-B"]
SUITES = ["micro", "gateway", "mayo", "snova", "controls", "classic"]


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def archives(folder, names, download=False):
    if download:
        folder.mkdir(parents=True, exist_ok=True)
    selected = {}
    for name in sorted(names):
        entry = SOURCES[name]
        path = folder / entry["file"]
        if not path.exists() and download:
            print("Downloading", entry["url"], flush=True)
            with tempfile.TemporaryDirectory(dir=folder) as scratch:
                tmp = Path(scratch) / "download"
                sp.run(["curl", "-fsSL", "--proto", "=https", "--retry", "2",
                        "--max-time", "300", "-o", tmp, entry["url"]], check=True)
                if sha(tmp) != entry["sha256"]:
                    raise ValueError(f"Unexpected digest for {path.name}. Download discarded.")
                os.link(tmp, path)  # never overwrite another download
        if not path.is_file():
            raise ValueError(f"Missing {path}. Use 'fetch' or provide --archives DIR.")
        if sha(path) != entry["sha256"]:
            raise ValueError(f"Wrong SHA256: {path}. Existing archive left intact.")
        selected[name] = path
        print("SHA256 OK", path.name, flush=True)
    return selected


def probe(*args):
    try:
        return sp.check_output(args, stderr=sp.DEVNULL, text=True).strip()
    except (OSError, sp.CalledProcessError):
        return "unknown"


def environment(arm, stages):
    prefix = Path(os.getenv("OPENSSL_PREFIX", "/opt/homebrew/opt/openssl@3"))
    if arm:
        cpu = probe("sysctl", "-n", "machdep.cpu.brand_string")
        features = probe("sysctl", "hw.optional.neon", "hw.optional.arm.FEAT_AES", "hw.optional.arm.FEAT_PMULL")
        osver = probe("sw_vers")
    else:
        info = dict(line.split(":", 1) for line in Path("/proc/cpuinfo").read_text().split("\n\n")[0].splitlines() if ":" in line)
        cpuinfo = {k.strip(): v.strip() for k, v in info.items()}
        cpu, features = cpuinfo["model name"], cpuinfo["flags"]
        osver = platform.freedesktop_os_release()["PRETTY_NAME"]
        missing = {"avx2", "gfni", "aes"} - set(features.split())
        if missing and set(stages).intersection({'mayo','micro','gateway'}):
            raise ValueError(f"Missing required ISA: {missing}")
    return dict(cpu=cpu, features=features, os=osver, kernel=platform.release(),
                compiler=probe("clang" if arm else "gcc", "--version").splitlines()[0],
                openssl=probe(str(prefix/"bin/openssl") if arm else "openssl", "version"),
                cmake=probe("cmake", "--version").splitlines()[0], python=platform.python_version(),
                cpus=sorted(os.sched_getaffinity(0)) if hasattr(os,"sched_getaffinity") else os.cpu_count(),
                git=probe("git","-C",str(ROOT),"rev-parse","HEAD"))


def run(args):
    pair = platform.system(), platform.machine()
    if pair not in (("Darwin","arm64"), ("Linux","x86_64")):
        raise ValueError(f"Unsupported host: {pair}")
    arm = pair[0] == "Darwin"
    suite = args.suite
    if suite == "classic" and not arm:
        raise ValueError("The historical classic pilot is Apple silicon only.")
    stages = (SUITES if arm else SUITES[:-1]) if suite == "all" else [suite]
    if "gateway" in stages and "micro" not in stages:
        stages.insert(0, "micro")
    names = {s if s in SOURCES else "uov" for s in stages}
    sources = archives(args.archives.resolve(), names)
    meta = environment(arm, stages)
    stamp = dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%S.%fZ")
    out = args.out.resolve() if args.out else ROOT/"runs"/stamp
    out.mkdir(parents=True, exist_ok=False)
    print("New run:", out, flush=True)
    if "gateway" in stages and shutil.disk_usage(out).free < 5_500_000_000:
        raise ValueError("Gateway requires 5.5 GB of free scratch space.")
    meta.update(started_utc=stamp, stages=stages, architecture=pair[1],
                archives={s:SOURCES[s]["sha256"] for s in sources}, status="incomplete")
    record = out/"environment.json"
    record.write_text(json.dumps(meta,indent=2)+"\n")
    with tempfile.TemporaryDirectory(prefix="work-",dir=out) as tmp:
        work = Path(tmp)
        results = work/"results"
        results.mkdir()
        for path in sources.values():
            (work/path.name).symlink_to(path)
        env = dict(os.environ,CC="clang" if arm else "gcc",OMP_DYNAMIC="false",TMPDIR=tmp)
        if not arm:
            env["OPENSSL_PREFIX"]="/usr"

        def execute(cmd, dest=None, err=None):
            print("Running", *[Path(str(s)).name for s in cmd[:3]], flush=True)
            with (results/dest if dest else out/"build.log").open("wb" if dest else "ab") as log, \
                 (results/err if err else out/"build.log").open("wb" if err else "ab") as diag:
                sp.run(cmd,cwd=work,env=env,check=True,stdout=log,stderr=diag)

        def linux(target):
            execute(["bash",PQC/"x86/run.sh",target])

        try:
            if "micro" in stages:
                if arm:
                    execute([*PYTHON,PQC/"uov/build.py",sources["uov"],work])
                else:
                    linux("uov")
                if "gateway" in stages:
                    execute([work/"enroll","directory.bin","100000"],"enroll.txt")
                execute([work/"micro"],"micro.csv","micro.check")
            if "gateway" in stages:
                for tag,params in [("gateway",["directory.bin"]),("cohorts",["directory.bin","cohorts"]),("groups",["groups"])]:
                    execute([work/"gateway",*params],tag+".csv",tag+".check")
                if not arm:
                    execute(["bash",PQC/"x86/repeat.sh"])
                for f in ["summarize.py","compare_rotation.py"]:
                    shutil.copyfile(PQC/"uov"/f,results/f)
                    execute([*PYTHON,results/f])
                if not arm:
                    execute([*PYTHON,PQC/"x86/validate.py",results,"--repeat-only"])
            if "mayo" in stages:
                if arm:
                    for options,tag in [([],"mayo.txt"),(["--check"],"check.txt")]:
                        execute([*PYTHON,PQC/"mayo/run.py",sources["mayo"],*options],tag)
                else:
                    linux("mayo")
                    linux("check")
            for group,dest in [("controls","controls.csv"),("snova","snova.txt")]:
                if group in stages:
                    execute([*PYTHON,PQC/group/"run.py",sources[group]],dest)
            if "classic" in stages:
                execute([*PYTHON,PQC/"classic/run.py",sources["uov"]],"classic.txt")
        finally:
            for path in results.iterdir():
                if path.suffix in {".csv",".txt",".check"}:
                    shutil.copyfile(path,out/path.name)
    from audit import validate_run
    validate_run(out, meta)
    meta.update(status="complete",finished_utc=dt.datetime.now(dt.timezone.utc).isoformat())
    record.write_text(json.dumps(meta,indent=2)+"\n")
    (out/"sha256sums").write_text("".join(f"{sha(p)}  {p.name}\n" for p in sorted(out.iterdir()) if p.is_file()))
    print("PASS", out)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    subs = parser.add_subparsers(dest="action",required=True)
    review = subs.add_parser("verify",help="check published data offline, or verify a new run")
    review.add_argument("--run",type=Path)
    for verb in ("fetch","run"):
        p = subs.add_parser(verb)
        p.add_argument("--archives",type=Path,default=ROOT/".cache/archives")
        p.add_argument("--suite",choices=["all",*SUITES],default="all" if verb=="fetch" else "micro")
        if verb=="run":
            p.add_argument("--out",type=Path,help="new output directory (default runs/<UTC>)")
    args = parser.parse_args()
    if not __debug__:
        sys.exit("Please run without -O.")
    if args.action=="verify":
        from audit import verify
        verify(args.run)
        if not args.run:
            sp.run([*PYTHON, PQC/"check_batch_filter.py"],check=True)
    elif args.action=="fetch":
        names=set(SOURCES) if args.suite=="all" else {args.suite if args.suite in SOURCES else "uov"}
        archives(args.archives.resolve(),names,True)
    else:
        run(args)


if __name__=="__main__":
    try:
        main()
    except (OSError,ValueError,sp.CalledProcessError,AssertionError,KeyError) as exc:
        if isinstance(exc,sp.CalledProcessError) and exc.stderr:
            print(exc.stderr.decode(errors="replace") if isinstance(exc.stderr,bytes) else exc.stderr, file=sys.stderr)
        sys.exit(f"FAIL: {exc or type(exc).__name__}")
