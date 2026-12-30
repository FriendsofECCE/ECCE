"""Which lines of a test script are checks (#1309).

A check line is an assert, the call of a function named like a check, or an
`if` that records a failure.  A script with none of these may end the run
itself (`if ...: return 1`); those lines count only then, because the same
form is used for "the program is not built".
"""

import ast
import re

NAMED = re.compile(
    r"^_*(check|expect|verify|require|assert|compare|same|equal|close|near|"
    r"ok|okay|test|case|must|report_?case|passed)(?![a-z])|"
    r"^_*(check|expect|verify|assert)[A-Z_]\w*|_(check|ok)$", re.I)
#  Runs a program and says nothing about its result being right.
NOT_CHECKS = {"check_output", "check_call", "checkpoint", "test_dir",
              "ok_button", "compare_digest"}
FAILED = re.compile(r"fail|bad|err|problem|wrong|missing|fault|differ|broken|"
                    r"mismatch|complain", re.I)


def _name(node):
    if isinstance(node, ast.Call):
        node = node.func
    if isinstance(node, ast.Attribute):
        return node.attr
    return node.id if isinstance(node, ast.Name) else ""


def _full(node):
    try:
        return ast.unparse(node)
    except Exception:
        return ""


def _records(stmt):
    """Does this statement note a failure and go on?"""
    if isinstance(stmt, ast.AugAssign):
        return bool(FAILED.search(_full(stmt.target)))
    if isinstance(stmt, ast.Assign):
        value = stmt.value
        if not isinstance(value, ast.Constant):
            return False
        for target in stmt.targets:
            name = _full(target)
            if value.value is False and re.search(r"\b(ok|good|passed|success)\w*$", name, re.I):
                return True
            if value.value in (True, 1) and FAILED.search(name):
                return True
        return False
    if isinstance(stmt, ast.Expr) and isinstance(stmt.value, ast.Call):
        func = stmt.value.func
        if isinstance(func, ast.Attribute) and func.attr in ("append", "extend", "add"):
            return bool(FAILED.search(_full(func.value)))
        return bool(re.match(r"_*(fail|die|bad|wrong|error)", _name(func), re.I))
    return False


def _ends(stmt):
    """Does this statement end the run as failed?"""
    if isinstance(stmt, ast.Raise):
        return True
    value = None
    if isinstance(stmt, ast.Return):
        value = stmt.value
        if isinstance(value, ast.Call) and re.match(r"_*fail", _name(value), re.I):
            return True
    elif isinstance(stmt, ast.Expr) and _name(stmt.value) in ("exit", "_exit"):
        value = stmt.value.args[0] if stmt.value.args else None
    if isinstance(value, ast.Constant):
        return value.value is not True and value.value not in (None, 0, 77, "")
    return isinstance(value, (ast.JoinedStr, ast.BinOp))


def _tells(stmt):
    """`failed += got != want`, `bad = [x for x in ...]`: no `if` needed."""
    if isinstance(stmt, ast.AugAssign):
        return not isinstance(stmt.value, ast.Constant) and \
            bool(FAILED.search(_full(stmt.target)))
    if isinstance(stmt, ast.Assign):
        return any(FAILED.search(_full(t)) or
                   re.match(r"(all_?)?(ok|good|passed|same)$", _full(t), re.I)
                   for t in stmt.targets) and \
            isinstance(stmt.value, (ast.ListComp, ast.SetComp, ast.DictComp,
                                    ast.Compare, ast.BoolOp))
    return False


def _emptied(tree):
    """Names that start as an empty list or 0: what the checks fill."""
    names = set()
    for node in ast.walk(tree):
        if isinstance(node, ast.Assign):
            v = node.value
            if (isinstance(v, (ast.List, ast.Dict)) and not getattr(v, "elts", None)
                    and not getattr(v, "keys", None)) or \
                    (isinstance(v, ast.Constant) and v.value in (0, False)
                     and v.value is not None):
                names.update(_full(t) for t in node.targets)
    return names


def find(source, filename="<test>"):
    """(lines that check, lines that end the run) of a script."""
    tree = ast.parse(source, filename)
    emptied = _emptied(tree)
    strong, weak = set(), set()
    for node in ast.walk(tree):
        if isinstance(node, ast.Assert):
            strong.add(node.lineno)
        elif isinstance(node, ast.Call):
            name = _name(node)
            if name not in NOT_CHECKS and NAMED.search(name):
                strong.add(node.lineno)
        elif _tells(node):
            strong.add(node.lineno)
        elif isinstance(node, ast.If):
            bodies = list(node.body)
            if any(_records(s) for s in bodies + node.orelse):
                strong.add(node.test.lineno)
            elif any(_ends(s) for s in bodies) and \
                    not {_full(n) for n in ast.walk(node.test)} & emptied:
                weak.add(node.test.lineno)
    return strong, weak


def counted(source, filename="<test>"):
    """The lines of which one at least must run; empty: no known form."""
    strong, weak = find(source, filename)
    return strong or weak


def _is_check_name(name):
    return bool(name) and name not in NOT_CHECKS and bool(NAMED.search(name))


def tallied(source, filename="<test>"):
    """Lines of which each run is one check: asserts and ifs that record a
    failure.  Those inside a check function are left out, because the call
    of that function is what is counted."""
    tree = ast.parse(source, filename)
    inside = set()
    for f in ast.walk(tree):
        if isinstance(f, (ast.FunctionDef, ast.AsyncFunctionDef)) and _is_check_name(f.name):
            inside.update(range(f.lineno, (f.end_lineno or f.lineno) + 1))
    lines = set()
    for node in ast.walk(tree):
        if isinstance(node, ast.Assert):
            lines.add(node.lineno)
        elif isinstance(node, ast.If) and any(_records(s) for s in node.body + node.orelse) \
                and not any(isinstance(n, ast.Call) and _is_check_name(_name(n))
                            for n in ast.walk(node.test)):
            #  `if not check(...)`: the call is counted already.
            lines.add(node.test.lineno)
    return lines - inside


DECLARED = re.compile(r"^#\s*ecce-checks:\s*(-?\d+)\s*$", re.M)


def declared(source):
    """The count a script states with `# ecce-checks: N`, or None."""
    found = DECLARED.search(source)
    return int(found[1]) if found else None
