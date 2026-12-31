#!/usr/bin/env python3
"""Breaks the driver on purpose, one change at a time: every change must make a test fail. mutate.py <src> [<IONVMeFamily>=<Darwin>]"""
import shutil, subprocess, sys, tempfile
from pathlib import Path
src = Path(sys.argv[1]).resolve()
here = Path(__file__).resolve().parent
apple = sys.argv[2:]
M = [  # file, old, new, needs Apple's driver
    ("enable_retry.hpp", "timedOut || tookMs > maxTimeoutMs", "tookMs > maxTimeoutMs", 0),
    ("enable_retry.hpp", "if (!ops.present())", "if (false)", 0),
    ("NVMeFix.cpp", "funcs.SetPreventPolledIO(controller, prevented);", "", 1),
    ("NVMeFix.cpp", "if (first == kIOReturnSuccess)\n\t\treturn first;", "return first;", 1),
    ("enable_retry.hpp", "status != ErrGone && status != ErrFatal", "status != ErrGone", 0),
    ("start_guard.hpp", "case '2': return {true, '3', '2'};", "case '2': return {true, '1', '2'};", 0),
    ("start_guard.hpp", "same || value[0] == '4'", "same", 0),
    ("start_guard.hpp", "return f.ssdAnswers ? '0' : 0;", "return '0';", 0),
    ("start_guard.hpp", "return f.cleanEnd ? before : 0;", "return before;", 0),
    ("start_guard.hpp", "? GuardLogin : ends(server", "? GuardScreen : ends(server", 0),
    ("NVMeFix.cpp", "== kIOReturnSuccess || atomic_load_explicit(&closing, memory_order_acquire);", "== kIOReturnSuccess;", 0),
    ("NVMeFix.cpp", 'Guard::giveUp("the driver could not start");', "", 0),
    ("nvme_apst.cpp", "transition_ms < entry.profile->slowIdleMs", "false", 0),
    ("nvme_pm.cpp", "entry.appliedLimitUs != UINT64_MAX && entry.appliedLimitUs != plugin.latencyLimit(entry)", "false", 0),
    ("nvme_pm.cpp", "if (!atomic_load_explicit(&entry->awake, memory_order_acquire)) {", "if (false) {", 0),
    ("NVMeFix.cpp", "ctrl->psd[state].exit_lat <= entry.profile->acLimitUs", "true", 0),
    ("NVMeFix.cpp", "if (!atomic_exchange_explicit(&plugin->closing, true, memory_order_acq_rel)) {", "if (true) {", 0),
    ("NVMeFix.cpp", "||\n\t\tatomic_load_explicit(&plugin.closing, memory_order_acquire))", ")", 1),
]
def run(d, args):
    r = subprocess.run([sys.executable, str(here / "run.py"), str(d), *args], capture_output=True, text=True)
    return r.returncode
for i in (0, 1):   # both kinds of command refuse to start once macOS shuts down
    M.append(("NVMeFix.cpp", ("if (atomic_load_explicit(&closing, memory_order_acquire))", i), "if (false)", 0))
missed = 0
for f, old, new, needs in M:
    if needs and not apple: continue
    with tempfile.TemporaryDirectory() as t:
        d = Path(t) / "src"; shutil.copytree(src, d)
        s = (d / f).read_text()
        old, nth = old if isinstance(old, tuple) else (old, None)
        assert s.count(old) == (1 if nth is None else 2), (f, old, s.count(old))
        parts = s.split(old); at = (nth or 0) + 1
        (d / f).write_text(old.join(parts[:at]) + new + old.join(parts[at:]))
        ok = run(d, apple[:1] if needs else [])
    print(("caught " if ok else "MISSED ") + f + ": " + " ".join(old.split())[:70], flush=True); missed += not ok
sys.exit(bool(missed))
