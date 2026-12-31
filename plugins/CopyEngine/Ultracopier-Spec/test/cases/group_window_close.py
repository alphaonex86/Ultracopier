#!/usr/bin/env python3
"""The transfer window closes by itself while Core asks "group the transfer with a running one?".

The question was a static QMessageBox parented to that window: closing the window deleted a dialog
living on the stack of Core::newTransfer() (same family as modal_close.py, but outside the engine).
Real binary, driven through the catchcopy socket: a copy runs (held by fs_preload mkdirhold), a second order opens the question,
nobody answers, the first copy ends and its window closes. The process must survive and the second
order must run in a window of its own. Also checks that no other question of Core.cpp has a window
as parent of a static QMessageBox. Backend-independent (Core)."""
import sys, pathlib, re, shutil, time

_CASES_DIR = str(pathlib.Path(__file__).resolve().parent)
sys.path[:] = [p for p in sys.path if p not in ("", _CASES_DIR)]
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
from lib import harness as H
from lib import casekit as K
from lib import uclaunch as U

_CORE = pathlib.Path(__file__).resolve().parents[5] / "Core.cpp"


def _ask_to_group(inst):
    conf = inst.home / ".config" / "Ultracopier" / "Ultracopier.conf"
    text = conf.read_text()
    conf.write_text(text.replace("GroupWindowWhen=0", "GroupWindowWhen=5")
                        .replace("confirmToGroupWindows=false", "confirmToGroupWindows=true"))


def _window_closes_under_question(root, memcheck) -> bool:
    first_src, second_src = root / "first", root / "second.txt"
    first_dest, second_dest, release = root / "dest1", root / "dest2", root / "release"
    for folder in (first_src, first_dest, second_dest):
        folder.mkdir(parents=True)
    (first_src / "a.txt").write_bytes(b"first")
    second_src.write_bytes(b"second")
    inst = U.Instance("groupclose", backend=H.ASYNC, memcheck=memcheck)
    inst.env.update(LD_PRELOAD=K.fs_so(), UC_FS_SCENARIO=f"mkdirhold:{first_dest / 'first'}:{release}")
    if memcheck == H.SANITIZE:
        inst.env["ASAN_OPTIONS"] += ":verify_asan_link_order=0"
    _ask_to_group(inst)
    first, second = first_dest / "first" / "a.txt", second_dest / "second.txt"
    with inst:
        if not inst.wait_listening("catchcopy", 60):
            print("    [group_window_close] FAIL: the instance does not listen")
            return False
        with U.Catchcopy(inst) as client:
            client.handshake(1)
            client.send(2, ["cp", str(first_src), str(first_dest)])
            if not inst.wait_until(pathlib.Path(f"{release}.begin").exists, 30):
                print("    [group_window_close] FAIL: the first copy did not start")
                return False
            client.send(3, ["cp", str(second_src), str(second_dest)])
            time.sleep(1 * inst.slow)
            question_open = inst.alive() and not second.exists()
            release.touch()
            inst.wait_until(lambda: not inst.alive() or second.exists(), 30)
            time.sleep(1)
            alive = inst.alive()
        copied = first.exists() and first.read_bytes() == b"first" and second.exists() and second.read_bytes() == b"second"
        errors = inst.mem_errors()
    ok = question_open and alive and copied and errors == 0
    print(f"    [group_window_close] {'PASS' if ok else 'FAIL'} question_open={question_open} alive={alive} "
          f"exit={inst.exit_code() if not alive else None} copied={copied} mem_errors={errors}")
    return ok


def _no_static_question_on_a_window() -> bool:
    found = re.findall(r"QMessageBox::(?:question|warning|critical|information)\((?!NULL|nullptr)[^,]*", _CORE.read_text())
    if found:
        print(f"    [group_window_close] FAIL: static message box parented to a window in Core.cpp: {found}")
    return not found


def run(backends=None, memcheck=H.NONE) -> bool:
    if memcheck == H.TSAN:
        print("    [group_window_close] SKIP under TSan (the full app cannot run under it, see listener_socket.py)")
        return True
    root = pathlib.Path(K.fresh_dest("group_window_close"))
    try:
        behaviour = _window_closes_under_question(root, memcheck)
        return _no_static_question_on_a_window() and behaviour
    finally:
        H._kill_all_ultracopier()
        shutil.rmtree(root, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(0 if run() else 1)
