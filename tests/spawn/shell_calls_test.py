#!/usr/bin/env python3
"""Every system(), popen(), Ecce::readCommand/runCommand, wxExecute, fork(),
exec and CreateProcess in src is listed here with its reason.  A new one fails: start programs with Spawn
(util/Spawn.H), or ewxExecute (wxgui/ewxExecute.H) where a wxProcess is needed;
both take a list of arguments, which needs no quoting."""
import collections
import os
import re
import sys

SHELL = {
    # A command line on purpose: it holds options, "nohup ... &" or a script.
    "src/util/genutil/BrowserHelp.C": (1, "the browser command is the user's, with options"),
    "src/apps/launcher/WxLauncherScript.C": (1, "'exec' of a test script"),
    "src/apps/jobstore/eccejobmaster.C": (1, "nohup and a log file; words quoted by RCommand::quotePath"),
    "src/comm/commxt/Launch.C": (1, "nohup ... &; starts the job master"),
    "src/comm/commtools/CodePrograms.C": (1, "macOS: asks the login shell for its PATH"),
    # Fixed text, nothing from a user in it.
    "src/apps/gateway/Gateway.C": (2, "stops the session's services"),
    "src/apps/organizer/CalcMgr.C": (3, "the same, and a test hook that reads the environment"),
    # Still to move.
    "src/dock/DockObabel.C": (2, "words quoted; its library is linked without ecceutil"),
    "src/wxgui/wxdialogs/WxDavAuth.C": (1, "account set-up; the name is checked first"),
}

# Ecce::readCommand and Ecce::runCommand: a command line, on Linux for sh.
COMMAND = {
    # A helper program reading and writing temporary files, in double quotes.
    "src/tdat/chemistry/SymmetryOps.C": (5, "temporary files only"),
    "src/tdat/chemistry/Fragment.C": (2, "temporary files only"),
    "src/tdat/chemistry/MoFragments.C": (1, "a group name, letters and digits only"),
    # Sign-in and job submission; every word goes through a quoting function.
    "src/comm/rcommand/RCommand.C": (2, "sign-in dialogs; words quoted for each system"),
    "src/comm/commxt/Launch.C": (3, "sign-in and job id dialogs; words quoted or fixed text"),
}

# wxExecute: a line is split into words by wx, which a quote or, on Linux, a
# backslash in a name breaks; a list of arguments is not.
WXEXECUTE = {
    "include/wxgui/ewxExecute.H": (2, "the wrapper"),
    "src/apps/builder/StructureFetchDialog.C": (1, "a list"),
    "src/wxgui/wxdialogs/DiffractionDialog.C": (1, "a list"),
    "src/wxgui/wxdialogs/GlobalPrefs.C": (1, "a list"),
    "src/wxgui/wxtools/WxEditSessionMgr.C": (1, "a list"),
    "src/wxgui/mdtools/GromacsPreparePanel.C": (1, "a list"),
    "src/wxgui/ewxClasses/ewxReportProblem.C": (1, "fixed text"),
    "src/wxgui/wxdialogs/WxDavAuth.C": (1, "sign-in window; the program's own path and fixed text"),
    "src/apps/builder/BuilderPbcTest.C": (1, "test hook"),
}

# A process started without the helper.  No shell, so no quoting, but on Windows
# fork() always fails, and a caller that does not look takes that for success.
PROCESS = {
    "src/util/genutil/Spawn.C": (2, "the helper"),
    "include/util/PosixCompat.H": (1, "Windows: the fork() that always fails"),
    "src/util/genutil/BrowserHelp.C": (1, "Windows: opens an address, starts no program of ours"),
    "src/apps/flock/ecce-flock.c": (2, "C without our libraries; runs its own arguments"),
    "src/mlp/mlpdriver.cpp": (2, "without our libraries; a list, and talks to the program"),
    # fork() alone: a copy of this program goes on, nothing is started.
    "src/apps/jobstore/eccejobcontrol.C": (1, "the supervisor"),
    "src/apps/jobstore/eccejobmaster.C": (1, "writes the sign-in pipe"),
    "src/comm/commxt/JobStore.C": (1, "the monitor in the background"),
    "src/comm/commxt/Launch.C": (1, "the monitor on a server"),
    # Sign-in, ssh and what gets a channel from this program.
    "src/apps/gateway/GatewayApp.C": (2, "closes ssh masters; a list"),
    "src/comm/commtools/EcceShell.C": (3, "a list; reports what did not start"),
    "src/comm/rcommand/DirectTransport.C": (6, "runs jobs on this machine"),
    "src/comm/rcommand/DirectTransportWin.C": (2, "the same on Windows"),
    "src/comm/rcommand/RCommand.C": (3, "remote shell"),
    "src/wxgui/jms/WxJMSMessageDispatch.C": (3, "gives a tool the sign-in socket"),
    "src/apps/organizer/CalcMgrApp.C": (1, "Windows: starts ECCE again, output to a log"),
}

KINDS = [
    ("system()/popen()", SHELL,
     re.compile(r"(?<![\w:.>\"])(?:::)?(?:system|_?popen)\s*\(")),
    ("Ecce::readCommand/runCommand", COMMAND,
     re.compile(r"\bEcce::(?:read|run)Command\s*\(")),
    ("fork/exec/CreateProcess", PROCESS,
     re.compile(r"(?<![\w.>\"])(?:v?fork|exec(?:l|lp|le|v|vp|ve|vpe)|posix_spawnp?|"
                r"CreateProcess[AW]?|ShellExecute(?:Ex)?[AW]?|_?w?spawn[lv]p?e?)\s*\(")),
    ("wxExecute", WXEXECUTE, re.compile(r"\bwxExecute\s*\(")),
]

root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
found = [collections.Counter() for _ in KINDS]
where = [collections.defaultdict(list) for _ in KINDS]
for top in ("src", "include"):
    for folder, _, names in os.walk(os.path.join(root, top)):
        if "/test" in folder.replace(os.sep, "/")[len(root):]:
            continue
        for name in names:
            if not name.endswith((".C", ".H", ".c", ".h", ".cpp", ".cc")):
                continue
            path = os.path.join(folder, name)
            rel = os.path.relpath(path, root).replace(os.sep, "/")
            if rel == "include/util/Ecce.H":      # runCommand, readCommand
                continue
            with open(path, encoding="utf-8", errors="replace") as f:
                text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group().count("\n"),
                              f.read(), flags=re.S)
            for n, line in enumerate(text.split("\n"), 1):
                line = re.sub(r'"(\\.|[^"\\])*"', '""', line).split("//")[0]
                if re.search(r"\b(static|virtual)\b", line):
                    continue
                for k, (_, _, call) in enumerate(KINDS):
                    for m in call.finditer(line):
                        found[k][rel] += 1
                        where[k][rel].append("%s:%d" % (rel, n))
bad = 0
for k, (what, listed, _) in enumerate(KINDS):
    for rel in sorted(set(found[k]) | set(listed)):
        allowed = listed.get(rel, (0, ""))[0]
        if found[k][rel] != allowed:
            bad += 1
            print("FAIL %s: %d calls of %s, %d listed %s"
                  % (rel, found[k][rel], what, allowed, " ".join(where[k][rel])))
if bad:
    print("Use Spawn::run, Spawn::start or ewxExecute, or list the call with its "
          "reason in tests/spawn/shell_calls_test.py.")
else:
    print("ok   " + ", ".join("%d %s" % (sum(found[k].values()), KINDS[k][0])
                              for k in range(len(KINDS))) + ", all listed")
sys.exit(1 if bad else 0)
