#!/usr/bin/env python3
"""Every test script has a line that checks something (#1309).

tests/guard fails a run in which none of these lines ran; a script in which it
finds none would pass whatever happens.  Write `check(got == want, "what")`
with failures collected, or an assert.
"""
import ast
import os
import re
import sys

TESTS = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(TESTS, "guard"))
import checklines

# Scripts that check in another form: where the check is.
ELSEWHERE = {
    "apps/examples_stored_paths_test.py": "a loop over the machine paths found",
    "apps/pbc_layers_test.py": "problems() is run by the test it imports",
    "apps/popup_calls_test.py": "a list of the plain calls found",
    "gromacs_md/tool_views_test.py": "gaps() lists what is missing",
    "long_lines/run_test.py": "the program it runs checks, by its exit status",
    "martini/gmx_test.py": "a table of named results, all() of them",
    "packaging/units_text_test.py": "a list of the lines found",
    "parsers/import_sibling_test.py": "a table of named results, all() of them",
    "tools/tests_registered_test.py": "a list of the scripts not registered",
}


def scripts():
    for folder, _, names in os.walk(TESTS):
        for name in sorted(names):
            if re.search(r"(_test|run_tests?)\.py$", name):
                path = os.path.join(folder, name)
                yield os.path.relpath(path, TESTS).replace(os.sep, "/"), path


def lost(source):
    """`if not check(...)` where check() returns nothing: always taken."""
    tree = ast.parse(source)
    silent = {f.name for f in tree.body if isinstance(f, ast.FunctionDef)
              and checklines.NAMED.search(f.name)
              and not any(isinstance(n, (ast.Return, ast.Yield)) and n.value is not None
                          for n in ast.walk(f))}
    for node in ast.walk(tree):
        if isinstance(node, (ast.If, ast.While, ast.IfExp)):
            tests = [node.test]
        elif isinstance(node, ast.BoolOp):
            tests = node.values
        else:
            continue
        for test in tests:
            if isinstance(test, ast.UnaryOp):
                test = test.operand
            if isinstance(test, ast.Call) and isinstance(test.func, ast.Name) \
                    and test.func.id in silent:
                yield test.lineno, test.func.id


def main():
    failures = []

    def check(ok, what):
        if not ok:
            failures.append(what)
            print("FAIL %s" % what)

    #  The lint itself, on two small scripts.
    check(not checklines.counted("import sys\nprint('PASS')\nsys.exit(0)\n"), "an empty script is found")
    check(list(lost("def check(ok):\n    print(ok)\nif not check(1):\n    pass\n")),
          "a check() without its return is found")
    read, seen = 0, set()
    for name, path in scripts():
        read += 1
        with open(path, encoding="utf-8") as f:
            source = f.read()
        if checklines.counted(source, name):
            check(name not in ELSEWHERE, "%s: has check lines now, take it off the list" % name)
        else:
            check(name in ELSEWHERE, "%s: no line checks anything" % name)
        seen.add(name)
        for line, func in lost(source):
            check(False, "%s:%d: %s() returns nothing, its result is used" % (name, line, func))
    check(read > 500, "the test scripts were read (%d)" % read)
    check(not set(ELSEWHERE) - seen, "on the list but gone: %s" % sorted(set(ELSEWHERE) - seen))
    print("%d scripts read, %d faults" % (read, len(failures)))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
