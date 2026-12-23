#!/usr/bin/env python3
"""Every system(), popen(), Ecce::readCommand/runCommand and wxExecute in src
is listed here with its reason.  A new one fails: start programs with Spawn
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
    "src/apps/metadyn/MetaEd.C": (2, "dialog command from the code's description, in the background"),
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

KINDS = [
    ("system()/popen()", SHELL,
     re.compile(r"(?<![\w:.>\"])(?:::)?(?:system|_?popen)\s*\(")),
    ("Ecce::readCommand/runCommand", COMMAND,
     re.compile(r"\bEcce::(?:read|run)Command\s*\(")),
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
