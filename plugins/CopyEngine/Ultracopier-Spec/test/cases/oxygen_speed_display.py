#!/usr/bin/env python3
"""Oxygen theme speed display (interface.cpp Themes::detectedSpeed / isInPause / updateTitle):

  - the speed bar is scaled in KiB/s, so it still moves above 1GB/s (it was clamped at 999999999 B/s)
  - the speed label is always fed (macOS: QMacStyle draws no text on a QProgressBar)
  - with "Show progression in the title" the title carries the speed, or the pause state
  - pause and end of transfer drop the stale speed

In-process like window_close.py: builds + runs test/unit/speed_display_test.cpp against the REAL
Themes widget. Backend-independent; returns True iff the unit binary builds and exits 0."""
import sys, os, pathlib, subprocess, tempfile, shutil
_HERE = str(pathlib.Path(__file__).resolve().parent)
sys.path[:] = [p for p in sys.path if p not in ("", _HERE)]
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
from lib import harness as H   # noqa: F401  (symmetry with the other cases)

_UNIT_DIR = pathlib.Path(__file__).resolve().parents[1] / "unit"
_PRO = _UNIT_DIR / "speed_display_test.pro"


def _qmake() -> str:
    return shutil.which("qmake6") or shutil.which("qmake") or "qmake6"


def run(backends=None, memcheck=H.NONE) -> bool:
    bdir = pathlib.Path(tempfile.mkdtemp(prefix="uc-speed-display-unit-"))
    try:
        q = subprocess.run([_qmake(), "-o", str(bdir / "Makefile"), str(_PRO),
                            "CONFIG+=release", "-spec", "linux-g++"],
                           capture_output=True, text=True)
        if q.returncode != 0:
            print(f"    qmake failed:\n{q.stderr[-2000:]}")
            return False
        m = subprocess.run(["make", "-C", str(bdir), f"-j{os.cpu_count()}"],
                           capture_output=True, text=True)
        binp = bdir / "speed_display_test"
        if m.returncode != 0 or not binp.exists():
            errs = "\n".join(l for l in m.stdout.splitlines() + m.stderr.splitlines()
                             if "error:" in l or "undefined reference" in l)
            print(f"    build failed:\n{errs[-2500:]}")
            return False
        # offscreen QPA + blank DISPLAY: the Themes widget constructs without ever reaching a
        # real X display (no dialog can pop onto the operator's screen).
        env = dict(os.environ, QT_QPA_PLATFORM="offscreen", DISPLAY="")
        r = subprocess.run([str(binp)], capture_output=True, text=True, timeout=120, env=env)
        out = (r.stdout + r.stderr).strip()
        for line in out.splitlines():
            if "propagateSizeHints" not in line:   # harmless offscreen QPA chatter
                print(f"    {line}")
        ok = (r.returncode == 0)
        print(f"    [oxygen_speed_display] {'PASS' if ok else 'FAIL'}")
        return ok
    finally:
        shutil.rmtree(bdir, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(0 if run() else 1)
