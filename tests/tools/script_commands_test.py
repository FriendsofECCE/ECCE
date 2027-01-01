#!/usr/bin/env python3
"""The commands of the Builder's two test scripts, and which script knows each (#1304).

    tests/tools/script_commands_test.py            check
    tests/tools/script_commands_test.py --write    write both lists anew
    tests/tools/script_commands_test.py --list     print them

The Builder script (ECCE_BUILDER_SCRIPT) and the scene script
(ECCE_VIEWER_SCENE) hand a command that only the other one knows to it.  They
decide by src/apps/builder/ScriptCommands.inc, which this program writes from
the names both dispatchers compare with; docs/AGENTS.md gets the same list.
Fails when either is out of date.  Needs no build.
"""
import os
import re
import sys
import textwrap

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
BUILDER = "src/apps/builder/"
INC = BUILDER + "ScriptCommands.inc"
DOC = "docs/AGENTS.md"
BEGIN = "<!-- script commands: tests/tools/script_commands_test.py --write -->"
END = "<!-- end of script commands -->"

# The scene commands that the Builder's own dispatcher forwards to.
SCENE_FUNCTIONS = {
    "BuilderDisplayHooks.C": ["displayCommand"],
    "BuilderShotHooks.C": ["shotHookCommand", "clipCommand"],
    "BuilderPlotShot.C": ["plotShotCommand", "densityMapCommand", "selectOverlayCommand",
                          "atomNumbersCommand", "densityProfileCommand", "opdosCommand"],
    "BuilderPbcTest.C": ["pbcTestCommand"],
    "BuilderTraceStress.C": ["traceStressCommand", "ensembleCommand", "nmodeTestCommand"],
}

# The same name, but not the same thing.  Each script keeps its own meaning.
DIFFERENT = {
    "cmd": "the Builder script also fits the view afterwards",
    "columnwidth": "the Builder script sets the width of the Properties pane; the scene script "
                   "drags the edge of the column beside the view",
    "display": "Builder script: `display info` goes to the log; scene script: "
               "`display info NAME` writes a file, and `display open` exists",
    "measure": "atoms from 1 in the Builder script; in the scene script `measure I J` counts "
               "from 1, `measure dist|angle|torsion I J [K [L]]` from 0",
    "mosurf": "Builder script: to the log; scene script: `mosurf NAME` writes a file",
    "rotate": "about the world axis; the two turn the camera itself in a different order",
    "rotatex": "as `rotate`",
    "select": "`select 0` clears in the Builder script only; use `deselect` in a scene",
    "shot": "waits at most 90 s in the Builder script, 120 s in the scene script",
    "translate": "`translate X Y Z selected` in the Builder script only",
    "zoom": "a factor above 1 zooms out in the Builder script, in in the scene script",
}

NAME = re.compile(r'(?:\bw\[0\]|\bc|\bcmd)\s*[!=]=\s*"([^"]+)"')
failures = []


def check(ok, what):
    print("%s: %s" % ("ok" if ok else "FAILED", what), flush=True)
    if not ok:
        failures.append(what)


def read(path):
    with open(os.path.join(REPO, path), encoding="utf-8", errors="replace") as f:
        return f.read()


def between(text, start, end):
    i = text.index(start)
    return text[i:text.index(end, i)]


def function(path, name):
    """The definition of Builder::name, up to its closing brace in column 1."""
    m = re.search(r"^\w[\w:]* Builder::%s\(.*?^\}" % name, read(path), re.S | re.M)
    if not m:
        sys.exit("no Builder::%s in %s" % (name, path))
    return m.group(0)


def commands():
    """(names the Builder script knows, names the scene script knows)."""
    ensemble = set(NAME.findall(function(BUILDER + "BuilderTraceStress.C", "ensembleCommand")))
    tab = set(NAME.findall(function(BUILDER + "BuilderScript.C", "prepareScript")))
    tab = (tab | ensemble) - {"gtenkind"}      # excluded from the Builder script's gten...
    scene = set(NAME.findall(between(read("src/wxviz/viewer/SceneScript.C"),
                                     "bool SceneScript::exec(", "\n}\n")))
    scene |= set(NAME.findall(function(BUILDER + "Builder.C", "sceneCommand")))
    for path, names in SCENE_FUNCTIONS.items():
        for name in names:
            scene |= set(NAME.findall(function(BUILDER + path, name)))
    return tab, scene


def table(tab, scene):
    rows = ["// Written by tests/tools/script_commands_test.py --write"]
    for n in sorted(tab | scene):
        place = "BOTH_SCRIPTS" if n in tab and n in scene else \
            "TAB_SCRIPT" if n in tab else "SCENE_SCRIPT"
        rows.append('{"%s", %s},' % (n, place))
    return "\n".join(rows) + "\n"


def words(names):
    return textwrap.fill(" ".join("`%s`" % n for n in sorted(names)), 78,
                         break_long_words=False, break_on_hyphens=False)


def doc(tab, scene):
    both = tab & scene
    out = [BEGIN, "Both scripts:", "", words(both - set(DIFFERENT)), "",
           "Both scripts, but not the same thing (each script keeps its own meaning):", ""]
    out += ["- `%s`: %s." % (n, DIFFERENT[n]) for n in sorted(DIFFERENT)]
    out += ["", "Builder script (`ECCE_BUILDER_SCRIPT`), usable from a scene script too, "
            "except `quit`:", "", words(tab - scene), "",
            "Scene script (`ECCE_VIEWER_SCENE`), usable from a Builder script too:", "",
            words(scene - tab), END]
    return "\n".join(out)


def main():
    tab, scene = commands()
    inc, text = table(tab, scene), doc(tab, scene)
    if "--list" in sys.argv:
        print(text)
        return 0
    agents = read(DOC)
    if BEGIN not in agents or END not in agents:
        sys.exit("%s has no place for the list (%s)" % (DOC, BEGIN))
    old = between(agents, BEGIN, END) + END
    if "--write" in sys.argv:
        with open(os.path.join(REPO, INC), "w", encoding="utf-8") as f:
            f.write(inc)
        with open(os.path.join(REPO, DOC), "w", encoding="utf-8") as f:
            f.write(agents.replace(old, text))
        print("written: %d Builder, %d scene, %d both" % (len(tab), len(scene), len(tab & scene)))
        return 0

    check(len(tab) > 200 and len(scene) > 180, "the names are found in the sources: "
          "%d in the Builder script, %d in the scene script" % (len(tab), len(scene)))
    check({"wait", "import", "gtenrows"} <= tab and {"snap", "dmstate", "mopanel"} <= scene
          and "snap" not in tab and "wait" not in scene, "known names are in the right script")
    again = "; run tests/tools/script_commands_test.py --write"
    check(os.path.exists(os.path.join(REPO, INC)) and read(INC) == inc,
          "ScriptCommands.inc is what the sources say" + again)
    check(old == text, "the list in docs/AGENTS.md is what the sources say" + again)
    check(set(DIFFERENT) <= tab & scene, "every name with two meanings is in both scripts")

    # A prefix the Builder script compares with takes a name before the scene
    # script can get it; the scene script asks for the place first.
    prefixes = re.findall(r'w\[0\]\.compare\(0, \d+, "([^"]+)"\) == 0',
                          function(BUILDER + "BuilderScript.C", "prepareScript"))
    taken = [n for n in scene - tab for p in prefixes if n.startswith(p) and n != "gtenkind"]
    check(prefixes and not taken, "no scene command is taken by a prefix of the Builder "
          "script: %s" % (taken or prefixes))
    own = function(BUILDER + "Builder.C", "sceneCommand")
    check("isTabCommand" in own and own.index("isTabCommand") < own.index("w[0].compare("),
          "the scene script asks for a Builder command before its prefixes")
    print("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
