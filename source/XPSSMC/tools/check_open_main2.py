#!/usr/bin/env python3
"""check_open_main.py <source dir> --allow <allow.json> [--allow more.json] (v2.1, XPS pane thread + Acer redesign, 17 Dec 2026)
Blocking gate: a pane or app must not run a process on the main thread outside a button/menu action. On macOS 13+
the legacy pane host gives up on a pane that keeps its main thread busy ("Couldn't communicate with a helper
application"); XPS pane 2.10.6 did with diskutil and networksetup at open.

A function "runs" when its body calls a runner: popen, system, posix_spawn(p), waitpid, fork, vfork, exec*,
NSTask's launch / launchAndReturnError: / waitUntilExit (by selector string), or a name listed as a runner in the
allow file, or (transitively) another function that runs.
It is fine when the function is
  - an action: an IMP registered for a selector that is used as a control action (setAction:, or the selector string
    passed to a control builder) and never as a timer / notification / performSelector target, or
  - listed in the allow file: "runner" (the runner itself), "bg" (background work: every caller must be bg work,
    a bg entry point or an action), "action_only" (every caller must be an action or another action_only entry).
Timer callbacks, notification observers and performSelector targets that run on the main thread are NOT actions,
even with (id self, SEL _cmd, id x) parameters.
Allow file (JSON): {"runner": {"name": "reason"}, "bg": {...}, "bg_entry": {...}, "action_only": {...}, "launch": {...}}.
"launch": main() of a window app before NSApplication runs, and what only main() calls (nothing is on screen yet).
A bg helper may also be called from an action_only one (only reached from clicks).
Each project keeps its own allow file beside its sources or in this folder (allow-<project>.json).
Exit 1 on any failure."""
import json, os, re, sys

args = sys.argv[1:]
if not args:
    sys.exit(__doc__)
d = args[0]
allow = {"runner": {}, "bg": {}, "bg_entry": {}, "action_only": {}, "launch": {}}
i = 1
while i < len(args):
    if args[i] == "--allow" and i + 1 < len(args):
        for k, v in json.load(open(args[i + 1])).items():
            if k in allow:
                allow[k].update(v)
        i += 2
    else:
        sys.exit("unknown argument %s" % args[i])

BASE_CALLS = ("popen", "system", "posix_spawn", "posix_spawnp", "waitpid", "fork", "vfork",
              "execv", "execve", "execvp", "execl", "execlp", "execle")
TASK_SELS = ("launch", "launchAndReturnError:", "waitUntilExit")

fn_re = re.compile(r'^(?:static\s+)?(?:inline\s+)?[A-Za-z_][\w\s\*]*?\b(\w+)\s*\(([^;{}()]*)\)\s*\{', re.M)
srcs = {}
for f in sorted(os.listdir(d)):
    if f.endswith((".c", ".inc", ".h", ".m")):
        srcs[f] = open(os.path.join(d, f), errors="replace").read()

def strip(body):
    body = re.sub(r'/\*.*?\*/', '', body, flags=re.S)
    body = re.sub(r"'(?:\\.|[^'\\])'", "' '", body)   # v2.1: char literals ('"') before strings
    body = re.sub(r'//[^\n]*', '', body)
    return body

funcs = {}          # name -> (file, line, params, body_no_comments_with_strings, body_no_strings)
for f, src in srcs.items():
    for m in fn_re.finditer(src):
        name, params = m.group(1), m.group(2)
        if name in ("if", "for", "while", "switch", "return", "sizeof"):
            continue
        j, depth = m.end(), 1
        while j < len(src) and depth:
            depth += {"{": 1, "}": -1}.get(src[j], 0)
            j += 1
        b = strip(src[m.end():j])
        funcs[name] = (f, src.count("\n", 0, m.start()) + 1, params, b, re.sub(r'"(?:\\.|[^"\\])*"', '""', b))

alltext = "\n".join(strip(s) for s in srcs.values())
# selector -> IMP function: {"sel:", (IMP)fn} tables and class_addMethod(c, S("sel:"), (IMP)fn, ...)
imp = {}
for m in re.finditer(r'"(\w+:?)"\s*\)?\s*,\s*\(IMP\)\s*(\w+)', alltext):
    imp.setdefault(m.group(2), set()).add(m.group(1))
# selectors used as non-action targets (timers, notifications, performSelector..., threads)
nonact = set()
for m in re.finditer(r'(?:selector|Selector|performSelector\w*|scheduledTimer\w*|addObserver\w*|'
                     r'detachNewThread\w*|afterDelay\w*)[^;]*?S\("(\w+:?)"\)', alltext):
    nonact.add(m.group(1))
# selectors used as control actions: setAction: S("x:"), or a "x:" string passed to a builder call
acts = set(re.findall(r'setAction:"\s*,\s*S\("(\w+:)"\)', alltext))
for m in re.finditer(r'\b\w+\s*\([^;]*?"(\w+:)"', alltext):
    acts.add(m.group(1))
acts |= set(re.findall(r'"(\w+:)"', " ".join(re.findall(r'\w+\[\w*\]\s*=\s*\{[^}]*\}', alltext))))

def is_action(name):
    sels = imp.get(name, set())
    return bool(sels) and bool(sels & acts) and not (sels & nonact) and \
        re.search(r'SEL\s+\w+\s*,\s*id\s+\w+', funcs[name][2]) is not None

runners = set(BASE_CALLS) | set(allow["runner"])
def direct_runs(name):
    _, _, _, b, bs = funcs[name]
    hits = [r for r in runners if re.search(r'\b%s\s*\(' % re.escape(r), bs)]
    hits += ['NSTask %s' % s for s in TASK_SELS        # only as a selector: S("launch") or a send helper's argument
             if re.search(r'(?:\bS\(|\bm[0-9A-Z]\w*\([^;()]*,)\s*"%s"' % re.escape(s), b)]
    return hits

# transitive closure: a function runs when it calls a runner or a running function
runs = {n: direct_runs(n) for n in funcs}
changed = True
while changed:
    changed = False
    for n in funcs:
        if runs[n] or n in allow["bg"] or n in allow["bg_entry"]:
            continue
        bs = funcs[n][4]
        for o in funcs:
            if o != n and runs[o] and o not in allow["bg"] and o not in allow["bg_entry"] and \
               re.search(r'\b%s\s*\(' % re.escape(o), bs):
                runs[n] = ["%s()" % o]
                changed = True
                break

fails = 0
def fail(name, why):
    global fails
    f, line, _, _, _ = funcs[name]
    print("FAIL %s:%d: %s() %s" % (f, line, name, why))
    fails += 1

ok_names = set(allow["runner"]) | set(allow["bg"]) | set(allow["bg_entry"]) | set(allow["action_only"]) | set(allow["launch"])
for n in funcs:
    if runs[n] and n not in ok_names and not is_action(n):
        why = "runs %s and is not an action or listed background work" % ", ".join(runs[n][:3])
        if imp.get(n, set()) & nonact:
            why += " (it is a timer/notification/perform target, which runs on the main thread)"
        fail(n, why)

def callers(target):
    return [n for n in funcs if n != target and re.search(r'\b%s\s*\(' % re.escape(target), funcs[n][4])]
for t in allow["bg"]:
    for c in callers(t):
        if c not in allow["bg"] and c not in allow["bg_entry"] and c not in allow["action_only"] and not is_action(c):
            fail(c, "calls bg-only %s() and is not background work or an action" % t)
for t in allow["action_only"]:
    for c in callers(t):
        if c not in allow["action_only"] and not is_action(c):
            fail(c, "calls action-only %s() and is not an action" % t)
for t in allow["launch"]:                          # v2.1: before NSApplication runs: main() and what only it calls
    for c in callers(t):
        if c != "main" and c not in allow["launch"]:
            fail(c, "calls launch-only %s() outside main()" % t)
for k in ("runner", "bg", "bg_entry", "action_only", "launch"):
    for n in allow[k]:
        if n not in funcs:
            print("note: allow %s entry %s() is not in these sources" % (k, n))
print("check_open_main: %d failure(s)" % fails)
sys.exit(1 if fails else 0)
