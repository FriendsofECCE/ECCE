#!/usr/bin/env python3
"""
What Register Machines finds and shows of a code's program comes from the
code's .edml (#475): the names looked for, the signature, the example paths,
the command and the hints equal program_texts.json.  Needs no build.

    program_texts_test.py
"""
import json
import os
import re
import sys
import xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
KEYS = {"names": "ProgramNames", "signature": "ProgramSignature",
        "examples": "ProgramExample", "command": "ProgramCommand",
        "environment": "ProgramEnvironmentExample",
        "own_command": "ProgramCommandExample", "rows": "ProgramRows"}
LISTS = ("names", "examples", "rows")
failures = []


def check(ok, what):
    print("%s  %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)


def text(*path):
    with open(os.path.join(REPO, *path), encoding="utf-8") as h:
        return h.read()


with open(os.path.join(HERE, "program_texts.json")) as h:
    stored = json.load(h)
reader = text("src", "comm", "commtools", "CodePrograms.C")
page = text("src", "apps", "machregister", "WxMachineRegister.C")
for tag in KEYS.values():
    check('"%s"' % tag in reader, "CodePrograms.C reads <%s>" % tag)

for code, want in stored.items():
    root = ET.parse(os.path.join(REPO, "data", "client", "cap", code + ".edml")).getroot()
    for key, tag in KEYS.items():
        found = [e.text or "" for e in root.iter(tag)]
        # JCode::getValue takes the first element and trims blanks and tabs only.
        value = found[0].strip(" \t") if found else ""
        if key in LISTS:
            # get_string_list splits at blanks and tabs, so no line breaks.
            value = [v for v in re.split("[ \t]+", value) if v]
        check(len(found) < 2 and value == want[key], "%s: %s" % (code, key))
    for name in want["names"]:
        check(re.fullmatch(r"[A-Za-z0-9._+][A-Za-z0-9._+-]*", name) is not None,
              "%s: %s may go into the shell script" % (code, name))
    for path in want["examples"]:
        check(os.path.basename(path) in want["names"],
              "%s: %s ends in a name looked for" % (code, path))
    for row in want["rows"]:
        check(re.search(r'addCodeLine\(page, [^"]*"%s"' % row, page) is not None,
              "%s: the page has a row %s" % (code, row))

if failures:
    print("FAILED:", failures)
    sys.exit(1)
