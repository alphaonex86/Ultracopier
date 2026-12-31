#!/usr/bin/env python3
"""Cancel or skip a transfer while its thread is still creating the destination folder.

On a slow share mkdir() can take seconds. Nothing is open yet, so no close event ever answers the
stop: the transfer must see it when mkpath() returns. The fs_preload verb mkdirhold blocks mkdir()
until the driver (unit/mkpath_stop_test.cpp, real CopyEngine, ASan) has acted. The races release it
right after the action, so that it lands around the open of the files: the open must not erase the
stop (engine never released) nor answer it twice (the NEXT file ended as copied without being copied).

Required: the engine is released (cancel) or the job goes on and finishes (skip), nothing is asked
after a cancel, no file is left half done or lost, and a cancelled copy does not read its source."""
import sys, os, pathlib, shutil, subprocess
from concurrent.futures import ThreadPoolExecutor
_HERE = str(pathlib.Path(__file__).resolve().parent)
sys.path[:] = [p for p in sys.path if p not in ("", _HERE)]
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
from lib import harness as H
from lib import casekit as K

_PRO = pathlib.Path(__file__).resolve().parents[1] / "unit" / "mkpath_stop_test.pro"
_FLAGS = ["CONFIG+=release", "QMAKE_CXXFLAGS+=-fsanitize=address -fno-omit-frame-pointer -g",
          "QMAKE_LFLAGS+=-fsanitize=address"]
_FILES = {"a.bin": b"content of a " * 400000, "b.bin": b"content of b " * 400000}   # several blocks each

# (mode, action, mkdir succeeds)
_SCENARIOS = [
    ("copy", "cancel", True),
    ("copy", "cancel", False),
    ("move", "cancel", True),
    ("move", "cancel", False),
    ("copy", "skip", True),
    ("copy", "skip", False),
    ("move", "skip", True),
    ("move", "skip", False),
]

_HELD_US = 3000000          # the action is over long before mkdir() returns
_RACE_US = (0, 20, 50, 100, 150, 200, 300, 500, 1000, 2000)
_RACE_ROUNDS = 6            # per action and delay
_PARALLEL = 16


def _content(path):
    return path.read_bytes() if path.is_file() else None


def _check_race(src, copied, first):
    """The action may come before, during or after the copy of the first file."""
    problems = []
    for name, content in _FILES.items():
        if _content(src / name) != content:
            problems.append("source altered")
        if _content(copied / name) not in (None, content):
            problems.append(f"partial {'first' if name == first else 'next'} file at the destination")
    return problems


def _check_files(mode, action, mkdir_ok, src, copied, first):
    problems = []
    second = "b.bin" if first == "a.bin" else "a.bin"   # the list follows the readdir order
    kept, arrived = _content(src / first), _content(copied / first)
    if mode == "copy":
        if kept != _FILES[first]:
            problems.append("source altered")
        if arrived is not None:
            problems.append("the stopped file is at the destination")
    elif sorted([kept is None, arrived is None]) != [False, True] or _FILES[first] not in (kept, arrived):
        problems.append("the moved file is not whole in exactly one place")
    if action == "skip" and mkdir_ok and _content(copied / second) != _FILES[second]:
        problems.append("the next file was not transferred")
    if (action == "cancel" or not mkdir_ok) and _content(src / second) != _FILES[second]:
        problems.append("the next file left its source")
    return problems


def _one(binary, env, root, mode, action, mkdir_ok, delay_us=_HELD_US):
    race = delay_us != _HELD_US
    src, dest, release, readlog = root / "src", root / "dest", root / "release", root / "readlog"
    src.mkdir(parents=True)
    dest.mkdir()
    for name, content in _FILES.items():
        (src / name).write_bytes(content)
    if not mkdir_ok:
        dest.chmod(0o555)
    env = dict(env, UC_FS_SCENARIO=f"mkdirhold:{dest / 'src'}:{release}",
               UC_FS_READLOG_MATCH=f"{src}/", UC_FS_READLOG_PATH=str(readlog))
    try:
        r = subprocess.run([binary, mode, action, str(src), str(dest), str(release), str(delay_us)],
                           env=env, capture_output=True, text=True, errors="replace", timeout=120)
        out, code = r.stdout + r.stderr, r.returncode
    except subprocess.TimeoutExpired as e:
        out, code = (e.stdout or b"").decode(errors="replace"), "hang"
    finally:
        dest.chmod(0o755)
    problems = [l.strip() for l in out.splitlines() if "ERROR: AddressSanitizer" in l]
    if "finished=0" in out:
        problems.append("a question was asked" if "asked=1" in out else "never finished")
    first = next((l.split()[1] for l in out.splitlines() if l.startswith("FIRST ")), "")
    if first not in _FILES:
        return False, f"exit={code} mkdir never reached: {out.strip()[-300:]}"
    if race:
        problems += _check_race(src, dest / "src", first)
        second = "b.bin" if first == "a.bin" else "a.bin"
        if action == "skip" and _content(dest / "src" / second) != _FILES[second]:
            problems.append("the next file was not transferred")
    else:
        problems += _check_files(mode, action, mkdir_ok, src, dest / "src", first)
    read = int(readlog.read_text() or 0) if readlog.is_file() else 0
    if action == "cancel" and mode == "copy" and read and not race:
        problems.append(f"{read} bytes of the source read after the cancel")
    if code != 0 and not problems:
        problems.append(out.strip()[-300:])
    return code == 0 and not problems, f"exit={code} " + "; ".join(problems)


def run(backends=None, memcheck=H.NONE) -> bool:
    if os.geteuid() == 0:
        print("    [mkpath_stop] FAIL: must not run as root (mkdir has to be refused)")
        return False
    libasan = subprocess.run(["gcc", "-print-file-name=libasan.so"], capture_output=True, text=True).stdout.strip()
    ok_all = True
    for backend, extra in ((H.ASYNC, []), (H.IO_URING, ["CONFIG+=uring"])):
        if backends is None or backend in backends:
            build = H.SOURCES / "build" / f"unit-mkpath-stop-{backend}"
            try:
                H.qmake_build(build, _PRO, _FLAGS + extra)
            except RuntimeError as e:
                print(f"    {e}")
                return False
            home = pathlib.Path(K.fresh_dest("mkpath_stop_home"))
            env = dict(os.environ, HOME=str(home), XDG_CONFIG_HOME=str(home / ".config"),
                       QT_QPA_PLATFORM="offscreen", DISPLAY="", ASAN_OPTIONS="detect_leaks=0",
                       LD_PRELOAD=f"{libasan}:{K.fs_so()}")
            binary = str(build / "mkpath_stop_test")
            base = pathlib.Path(K.fresh_dest("mkpath_stop"))
            jobs = [(f"{m} {a} mkdir={'ok' if mk else 'refused'}", (m, a, mk)) for m, a, mk in _SCENARIOS]
            jobs += [(f"copy {a} race {us}us", ("copy", a, True, us)) for a in ("cancel", "skip")
                     for us in _RACE_US for _ in range(_RACE_ROUNDS)]

            def job(indexed):
                index, (name, args) = indexed
                root = base / str(index)
                ok, why = _one(binary, env, root, *args)
                if ok:
                    shutil.rmtree(root)
                return name, ok, why

            with ThreadPoolExecutor(_PARALLEL) as pool:
                results = list(pool.map(job, enumerate(jobs)))
            for name, ok, why in results:
                if " race " not in name or not ok:
                    print(f"      [{backend} {name}] " + ("PASS" if ok else "FAIL " + why))
            races = [ok for name, ok, _ in results if " race " in name]
            print(f"      [{backend} races] {sum(races)}/{len(races)}")
            ok_all = ok_all and all(ok for _, ok, _ in results)
    print(f"    [mkpath_stop] {'PASS' if ok_all else 'FAIL'}")
    return ok_all


if __name__ == "__main__":
    sys.exit(0 if run() else 1)
