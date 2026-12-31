#!/usr/bin/env python3
"""The transfer window closes while a modal dialog of the copy engine is open (PR #132).

A modal dialog runs a nested event loop, and there Core deletes the window (the dialog's parent) and
then the engine itself. Returning into the slot that opened the dialog was a crash: a dialog on the
stack or already deleted, or a dead CopyEngine. Every dialog the engine can open is closed that way
under ASan with the real CopyEngine (unit/modal_close_test.cpp); 'reload' replaces only the window
(theme change), 'nested' closes it under a second dialog opened from the first, 'accept' checks that the file choosers still return the chosen path.

Backend-independent: the dialogs live in CopyEngine, the driver links the async engine."""
import sys, os, re, pathlib, subprocess
_HERE = str(pathlib.Path(__file__).resolve().parent)
sys.path[:] = [p for p in sys.path if p not in ("", _HERE)]
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
from lib import harness as H
from lib import casekit as K

_PRO = pathlib.Path(__file__).resolve().parents[1] / "unit" / "modal_close_test.pro"
_BUILD = H.SOURCES / "build" / "unit-modal-close-asan"
_FLAGS = ["CONFIG+=release", "QMAKE_CXXFLAGS+=-fsanitize=address -fno-omit-frame-pointer -g",
          "QMAKE_LFLAGS+=-fsanitize=address"]

# (label, driver dialog, mode, class of the dialog that must open)
_SCENARIOS = [
    ("addfile", "addfile", "close", "QFileDialog"),
    ("addfolder", "addfolder", "close", "QFileDialog"),
    ("export", "export", "close", "QFileDialog"),
    ("import", "import", "close", "QFileDialog"),
    ("exporterror", "exporterror", "close", "QFileDialog"),
    ("askdestination", "askdestination", "close", "QFileDialog"),
    ("samedestination", "samedestination", "close", "QMessageBox"),
    ("listwarning", "listwarning", "close", "QMessageBox"),
    ("listerror", "listerror", "close", "QMessageBox"),
    ("filters", "filters", "close", "Filters"),
    ("renamingrules", "renamingrules", "close", "RenamingRules"),
    ("diskspace", "diskspace", "close", "DiskSpace"),
    ("file_exists", "copy", "close", "FileExistsDialog"),
    ("file_is_same", "copy", "close", "FileIsSameDialog"),
    ("folder_exists", "copy", "close", "FolderExistsDialog"),
    ("file_error", "copy", "close", "FileErrorDialog"),
    ("folder_error", "copy", "close", "FileErrorDialog"),
    ("mkpath_error", "copy", "close", "FileErrorDialog"),
    ("transfer_mkpath_error", "copy", "close", "FileErrorDialog"),
    ("transfer_mkpath_error", "copy", "skip", "FileErrorDialog"),
    ("transfer_mkpath_error", "copy", "retry", "FileErrorDialog"),
    ("native_copy_error", "nativecopy", "close", "FileErrorDialog"),
    ("native_copy_error", "nativecopy", "skip", "FileErrorDialog"),
    ("diskspace", "diskspace", "reload", "DiskSpace"),
    ("file_exists", "copy", "reload", "FileExistsDialog"),
    ("file_is_same", "copy", "reload", "FileIsSameDialog"),
    ("folder_exists", "copy", "reload", "FolderExistsDialog"),
    ("file_error", "copy", "reload", "FileErrorDialog"),
    ("folder_error", "copy", "reload", "FileErrorDialog"),
    ("mkpath_error", "copy", "reload", "FileErrorDialog"),
    ("filters", "filters", "nested", "FilterRules"),
    ("file_exists", "copy", "nested", "QMessageBox"),
    ("file_is_same", "copy", "nested", "QMessageBox"),
    ("folder_exists", "copy", "nested", "QMessageBox"),
    ("addfile", "addfile", "accept", "QFileDialog"),
    ("addfolder", "addfolder", "accept", "QFileDialog"),
    ("export", "export", "accept", "QFileDialog"),
]


def _dialogs_outside_exec_modal():
    """Source ratchet: a new dialog that bypasses CopyEngine::execModal() brings the crash back."""
    spec = pathlib.Path(__file__).resolve().parents[2]
    allowed_exec = 1  # the one inside execModal()
    found = []
    for path in [spec / "CopyEngine.cpp", spec / "CopyEngine-collision-and-error.cpp", *sorted(spec.glob("*Dialog.cpp"))]:
        for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            code = line.split("//")[0]
            if re.search(r"(->|\.)exec\(\)", code):
                if path.name == "CopyEngine.cpp" and allowed_exec:
                    allowed_exec -= 1
                else:
                    found.append(f"{path.name}:{number}: {line.strip()}")
            elif re.search(r"QFileDialog::get\w+\(|QMessageBox::(question|warning|critical|information)\((?!NULL)", code):
                found.append(f"{path.name}:{number}: {line.strip()}")
    return found


def _fixture(label, mode):
    """Create the source/destination that makes the real engine open this dialog."""
    root = pathlib.Path(K.fresh_dest("modal_close"))
    src, dest = root / "src", root / "dest"
    src.mkdir(parents=True)
    dest.mkdir()
    (src / "f.bin").write_bytes(b"new content" * 1000)
    if label == "file_exists":
        (dest / "f.bin").write_bytes(b"old")
        return src / "f.bin", dest
    if label == "file_is_same":
        return src / "f.bin", src
    if label == "folder_exists":
        (dest / "src").mkdir()
        return src, dest
    if label in ("file_error", "native_copy_error"):
        (src / "f.bin").chmod(0)
        return src / "f.bin", dest
    if label == "folder_error":
        (src / "locked").mkdir()
        (src / "locked").chmod(0)
        return src, dest
    if label == "mkpath_error":
        (src / "f.bin").unlink()  # an empty folder: only MkPath works on it
        dest.chmod(0o555)
        return src, dest
    if label == "transfer_mkpath_error":
        dest.chmod(0o555)  # the transfer thread creates dest/src itself before the file
        return src, dest
    if label == "addfolder":
        return src, dest
    if label == "export" and mode == "accept":
        return src / "f.bin", dest / "out.lst"
    return src / "f.bin", dest


def _accepted(label, src, dest):
    if label == "export":
        return dest.is_file()
    copied = dest / src.name
    return subprocess.run(["diff", "-rq", "--no-dereference", str(src), str(copied)],
                          capture_output=True).returncode == 0


def run(backends=None, memcheck=H.NONE) -> bool:
    if os.geteuid() == 0:
        print("    [modal_close] FAIL: must not run as root (the error dialogs need a permission denied)")
        return False
    try:
        H.qmake_build(_BUILD, _PRO, _FLAGS)
    except RuntimeError as e:
        print(f"    {e}")
        return False
    home = pathlib.Path(K.fresh_dest("modal_close_home"))
    env = dict(os.environ, HOME=str(home), XDG_CONFIG_HOME=str(home / ".config"),
               QT_QPA_PLATFORM="offscreen", DISPLAY="", ASAN_OPTIONS="detect_leaks=0")
    bypass = _dialogs_outside_exec_modal()
    for line in bypass:
        print(f"      dialog outside execModal(): {line}")
    failed = 0
    for label, dialog, mode, expected in _SCENARIOS:
        src, dest = _fixture(label, mode)
        try:
            r = subprocess.run([str(_BUILD / "modal_close_test"), dialog, mode, str(src), str(dest)],
                               env=env, capture_output=True, text=True, errors="replace", timeout=120)
            out, code = r.stdout + r.stderr, r.returncode
        except subprocess.TimeoutExpired as e:
            out, code = (e.stdout or b"").decode(errors="replace"), "hang"
        reasons = [l.strip() for l in out.splitlines() if "ERROR: AddressSanitizer" in l
                   or l.startswith(("VIOLATION", "TIMEOUT", "unable to"))]
        if f"DIALOG {expected}" not in out:
            reasons.append(f"{expected} never opened")
        if mode in ("accept", "retry") and not _accepted(label, src, dest):
            reasons.append("the accepted path was not used")
        ok = code == 0 and not reasons
        failed += not ok
        print(f"      [{label} {mode}] {'PASS' if ok else 'FAIL'}"
              + ("" if ok else f" exit={code} " + ("; ".join(reasons) or out.strip()[-300:])))
    print(f"    [modal_close] {len(_SCENARIOS) - failed}/{len(_SCENARIOS)} {'PASS' if not failed and not bypass else 'FAIL'}")
    return not failed and not bypass


if __name__ == "__main__":
    sys.exit(0 if run() else 1)
