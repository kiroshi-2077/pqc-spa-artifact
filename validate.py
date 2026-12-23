"""Offline verification of all reference results or an isolated native run."""
import sys
sys.dont_write_bytecode = True
from scripts import reproduce

if __name__ == "__main__":
    sys.argv.insert(1, "verify")
    try:
        reproduce.main()
    except (OSError, ValueError, AssertionError, KeyError, reproduce.sp.CalledProcessError) as exc:
        sys.exit(f"FAIL: {exc or type(exc).__name__}")
