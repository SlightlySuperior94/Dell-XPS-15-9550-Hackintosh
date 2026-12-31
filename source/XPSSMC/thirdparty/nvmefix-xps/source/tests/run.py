#!/usr/bin/env python3
"""Runs the driver's own code on the host against simulated hardware. run.py [source dir]"""
import re, subprocess, sys, tempfile
from pathlib import Path
tests = Path(__file__).resolve().parent
src = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else tests.parent / "src"
text = {n: (src / n).read_text() for n in ("NVMeFixPlugin.hpp", "nvme_pm.cpp", "nvme_apst.cpp", "NVMeFix.cpp")}
header, pm, apst, main = text["NVMeFixPlugin.hpp"], text["nvme_pm.cpp"], text["nvme_apst.cpp"], text["NVMeFix.cpp"]

def section(t, first, following):
    start = t.index(first)
    return t[start:t.index(following, start)]

def function(t, first):
    return section(t, first, "\n}\n") + "\n}\n"

with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    (work / "entry.inc").write_text(section(header, "enum class APSTState", "evector<ControllerEntry*>"))
    (work / "pm.inc").write_text(section(header, "struct PM {", "\n};\n"))
    (work / "methods.inc").write_text(
        apst[apst.index("uint64_t NVMeFixPlugin::latencyLimit"):]
        + section(pm, "bool NVMeFixPlugin::PM::init(", "OSDefineMetaClassAndStructors")
        + section(pm, "void NVMePMProxy::free()", "bool NVMeFixPlugin::PM::solveSymbols")
        + pm[pm.index("bool NVMeFixPlugin::PM::activityTickle"):]
        + "".join(function(main, f) for f in (
            "bool NVMeFixPlugin::terminatedNotificationHandler(", "NVMeFixPlugin::ControllerEntry* NVMeFixPlugin::entryForController",
            "void NVMeFixPlugin::handleController(", "void NVMeFixPlugin::useProfileLimit(", "bool NVMeFixPlugin::ssdAnswers(",
            "void NVMeFixPlugin::describe(", "IOReturn NVMeFixPlugin::shuttingDown(", "void NVMeFixPlugin::drain(",
            "void NVMeFixPlugin::powerSourceUpdated(")))
    (work / "init.inc").write_text(function(main, "void NVMeFixPlugin::init("))
    (work / "features.inc").write_text(function(main, "IOReturn NVMeFixPlugin::NVMeFeatures(") + function(main, "IOReturn NVMeFixPlugin::identify("))
    # Apple's own drivers, if there are any: run.py <source dir> <IONVMeFamily binary>=<Darwin version> ...
    (work / "funcs.inc").write_text(section(header, "	struct {\n		template <typename T, typename... Args>", "	/*\n	 * How far should we"))
    (work / "apple.inc").write_text("".join(function(main, f) for f in (
        "bool NVMeFixPlugin::solveSymbols(", "bool NVMeFixPlugin::validateRequestLayout(", "void NVMeFixPlugin::solveEnableRetry(",
        "IOReturn NVMeFixPlugin::wrapEnableController(", "void NVMeFixPlugin::watchEnable("))
        .replace("IOReturn NVMeFixPlugin::wrapEnableController(", section(main, "struct EnableOps {", "\n};\n") + "\n};\nIOReturn NVMeFixPlugin::wrapEnableController(")
        + function(pm, "bool NVMeFixPlugin::PM::solveSymbols("))
    if len(sys.argv) > 2:
        hde = Path("/tmp/kb/Lilu/hde")
        subprocess.run(["gcc", "-O1", "-w", "-c", str(hde / "hde64.c"), "-o", str(work / "hde.o")], check=True)
        subprocess.run(["g++", "-std=gnu++23", "-g", "-w", "-I", str(src), "-I", tmp, "-I", str(hde), str(tests / "apple.cpp"), str(work / "hde.o"), "-o", str(work / "apple")], check=True)
    for arg in sys.argv[2:]:
        binary, darwin = arg.split("=")
        load = "300000000"
        subprocess.run([sys.executable, "-I", str(tests / "flat.py"), binary, str(work / "drv"), load], check=True, stdout=subprocess.DEVNULL)
        print(f"Apple's driver from Darwin {darwin} ({Path(binary).name}):", flush=True)
        subprocess.run([str(work / "apple"), str(work / "drv"), load, darwin], check=True)
    if len(sys.argv) > 2:
        sys.exit()
    for name, flags in (("units", []), ("setup", []), ("features", []), ("policy", []), ("policy", ["-DDEBUG"])):
        binary = work / name
        if not (tests / f"{name}.cpp").exists():
            continue
        for san in ("address,undefined", "thread"):
            subprocess.run(["g++", "-std=gnu++23", "-g", "-w", f"-fsanitize={san}", "-fno-sanitize-recover=all", *flags,
                            "-I", str(src), "-I", tmp, str(tests / f"{name}.cpp"), "-o", str(binary), "-lpthread"], check=True)
            print(f"[{san}{' debug' if flags else ''}] ", end="", flush=True)
            subprocess.run([str(binary)], check=True)
