"""Windows Python helper. All descendants inherit our kill-on-close job."""
import ctypes as ct
import os
import subprocess
import sys
import threading
from pathlib import Path


def own_job():
    from ctypes import wintypes as w

    class Basic(ct.Structure):
        _fields_ = [("process_time", ct.c_longlong), ("job_time", ct.c_longlong),
                    ("flags", w.DWORD), ("minimum", ct.c_size_t), ("maximum", ct.c_size_t),
                    ("active", w.DWORD), ("affinity", ct.c_size_t), ("priority", w.DWORD),
                    ("scheduling", w.DWORD)]

    class Extended(ct.Structure):
        _fields_ = [("basic", Basic), ("io", ct.c_ulonglong * 6), ("memory", ct.c_size_t * 4)]

    kernel = ct.WinDLL("kernel32", use_last_error=True)
    kernel.CreateJobObjectW.restype = w.HANDLE
    job = w.HANDLE(kernel.CreateJobObjectW(None, None))
    limits = Extended()
    limits.basic.flags = 0x2000  # JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE
    if not (job and kernel.SetInformationJobObject(job, 9, ct.byref(limits), ct.sizeof(limits))
            and kernel.AssignProcessToJobObject(job, w.HANDLE(-1))):
        raise ct.WinError(ct.get_last_error())
    # The non-inheritable handle closes on process exit, even on interruption.


def watch_parent():
    try:
        os.read(0, 1)
    finally:
        os._exit(125)


if __name__ == "__main__":
    own_job()
    Path(sys.argv[2]).touch()  # Tells the launcher that WSL did start us.
    threading.Thread(target=watch_parent, daemon=True).start()
    sys.path.insert(0, sys.argv[3])
    import private_desktop

    try:
        result = private_desktop.run(sys.argv[4:], timeout=float(sys.argv[1]), force_private=True)
        sys.exit(result.returncode)
    except subprocess.TimeoutExpired:
        sys.exit(124)
