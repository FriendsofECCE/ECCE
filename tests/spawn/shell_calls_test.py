#!/usr/bin/env python3
"""Every system() and popen() in src is listed here with its reason.  A new
one fails: start programs with Spawn (util/Spawn.H), which needs no quoting."""
import collections
import os
import re
import sys

ALLOWED = {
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
    "src/apps/gateway/GatewayApp.C": (3, "ps | grep with the login name"),
    "src/dock/DockObabel.C": (2, "words quoted; its library is linked without ecceutil"),
    "src/wxgui/wxdialogs/WxDavAuth.C": (1, "account set-up; the name is checked first"),
    # Inside the wrappers.
    "src/util/genutil/Spawn.C": (0, ""),
}

root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
call = re.compile(r"(?<![\w:.>\"])(?:::)?(?:system|_?popen)\s*\(")
found = collections.Counter()
where = collections.defaultdict(list)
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
                for m in call.finditer(line):
                    if re.search(r"\b(static|virtual)\b", line):
                        continue
                    found[rel] += 1
                    where[rel].append("%s:%d" % (rel, n))
bad = 0
for rel in sorted(set(found) | set(ALLOWED)):
    allowed = ALLOWED.get(rel, (0, ""))[0]
    if found[rel] != allowed:
        bad += 1
        print("FAIL %s: %d calls of system()/popen(), %d listed %s"
              % (rel, found[rel], allowed, " ".join(where[rel])))
if bad:
    print("Use Spawn::run or Spawn::start, or list the call with its reason in "
          "tests/spawn/shell_calls_test.py.")
else:
    print("ok   %d calls, all listed" % sum(found.values()))
sys.exit(1 if bad else 0)
