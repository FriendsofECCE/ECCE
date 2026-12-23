#!/usr/bin/env python3
"""No panel asks for the scene while it is being made.

    getfw_in_constructor_test.py [--source DIR] [-v]

A tool panel is connected to the viewer's scene after its constructor and
Create(); getFW() before that throws "Viz framework not set" and ends the
program at its start.  This lists every class whose constructor or Create()
reaches getFW()
  - itself or through its own (or an inherited) member function,
  - through a named lambda it calls,
  - through a callback: another class hands it a lambda with getFW() at `new`,
    and its constructor calls that.
Lambdas bound to an event run later and do not count.  It reads the text of
src/ only, no build.  Calls through another object are not followed: the test
smoke_windows starts the programs and sees those.
"""

import argparse
import os
import re
import sys

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

# Class::function -> why its getFW() is safe there.
CONNECTED_FIRST = ("the Builder makes property panels with the empty constructor, "
                   "connects them, then calls Create(calculation, ...)")
NOT_USED = ("the constructor with arguments, which nothing calls: "
            "the panel is made with the empty one")
ALLOWED = {
    "Builder::Builder": "the Builder is the framework itself and connects itself first",
    "Builder::Create": "the Builder is the framework itself and connects itself first",
}
for _panel in ("MoPanel", "MullikenPanel", "NModePanel", "PartialCharges", "VecAtomSpectrum"):
    ALLOWED["%s::Create" % _panel] = CONNECTED_FIRST
    ALLOWED["%s::%s" % (_panel, _panel)] = NOT_USED
ALLOWED["TableAtomCoords::TableAtomCoords"] = NOT_USED

KEYWORDS = {"if", "for", "while", "switch", "return", "catch", "sizeof", "new",
            "delete", "throw", "else", "do"}
# Calls that only keep a lambda for later.
KEEP = re.compile(r"(Bind|Connect|CallAfter|push_back|emplace_back|\bset\w*|\bon\w*)$")
LAMBDA = re.compile(r"\[[^\[\]]*\]\s*(?:\((?:[^()]|\([^()]*\))*\))?\s*(?:mutable\s*)?"
                    r"(?:->\s*[\w:<>*&\s]+?)?\s*\{")
FUNCTION = re.compile(r"(?m)^[ \t]*(?:[\w:<>,*&~][\w:<>,*&\s]*[\s*&])?(\w+)::(~?\w+)\s*\(")


def clean(text):
    """The text without comments and string contents, same length."""
    def blank(m):
        s = m.group(0)
        if s[0] in "\"'":
            return s[0] + " " * (len(s) - 2) + s[0]
        return re.sub(r"[^\n]", " ", s)
    return re.sub(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])+\'',
                  blank, text, flags=re.S)


def closing(text, at):
    """Index of the bracket that closes the one at `at`."""
    pairs = {"(": ")", "{": "}", "[": "]"}
    opened, close = text[at], pairs[text[at]]
    depth = 0
    for m in re.finditer("[%s]" % re.escape(opened + close), text[at:]):
        depth += 1 if m.group(0) == opened else -1
        if depth == 0:
            return at + m.start()
    return len(text) - 1


def body(text, at):
    """(start, end) of the function's code after its parameter list (which ends
    at `at`), the initialiser list included; None for a declaration or a call."""
    i, inits = at + 1, False
    while i < len(text):
        c = text[i]
        if c in ";,)}=" and not (inits and c == ","):
            return None
        if c == ":":
            inits = True
        elif c == "(":
            i = closing(text, i)
        elif c == "{":
            before = text[at + 1:i].rstrip()
            if not (inits and re.search(r"[\w>]$", before)):
                return at + 1, closing(text, i) + 1
            i = closing(text, i)          # member{value}
        i += 1
    return None


def arguments(text):
    """The top-level arguments of "a, b(c, d)"."""
    out, depth, last = [], 0, 0
    for i, c in enumerate(text):
        depth += (c in "([{") - (c in ")]}")
        if c == "," and depth == 0:
            out.append(text[last:i])
            last = i + 1
    return out + [text[last:]]


class Function(object):
    def __init__(self, params, code):
        self.params = [p for p in params if p.strip()]
        self.lambdas = {}        # name -> code, for the ones with a name
        self.handed = []         # (class, argument number, code) at a `new`
        self.now = self.strip(code)

    def strip(self, code):
        """The code that runs when the function runs."""
        out, at = [], 0
        while True:
            m = LAMBDA.search(code, at)
            while m and re.search(r"[\w\])]$", code[:m.start()].rstrip()) and \
                    not re.search(r"\breturn$", code[:m.start()].rstrip()):
                m = LAMBDA.search(code, m.start() + 1)     # an index, not a lambda
            if not m:
                return "".join(out) + code[at:]
            end = closing(code, m.end() - 1) + 1
            inner = self.strip(code[m.end():end - 1])
            before = code[:m.start()]
            out.append(code[at:m.start()])
            named = re.search(r"(?:auto|>)\s*&?\s*(\w+)\s*=\s*$", before)
            call = self.enclosing(before)
            if named:
                self.lambdas[named.group(1)] = inner
            elif call and call[0].startswith("new "):
                self.handed.append((call[0][4:], call[1], inner))
            elif not (re.search(r"=\s*$", before) or not call or KEEP.search(call[0])):
                out.append("{" + inner + "}")              # std::sort and the like
            at = end

    @staticmethod
    def enclosing(before):
        """(callee, argument number) of the call whose argument starts here."""
        depth = commas = 0
        for i in range(len(before) - 1, -1, -1):
            c = before[i]
            if c in ")]}":
                depth += 1
            elif c in "([{":
                if depth == 0:
                    m = re.search(r"(new\s+)?([\w:]+)\s*$", before[:i])
                    if c != "(" or not m:
                        return None
                    return ("new " if m.group(1) else "") + m.group(2).split("::")[-1], commas
                depth -= 1
            elif c == "," and depth == 0:
                commas += 1
            elif c == ";" and depth == 0:
                return None
        return None

    def calls(self):
        """Names called on the object itself, and the named lambdas it calls."""
        code, seen = self.now, set()
        while True:
            text = code.replace("this->", " ")
            names = set()
            for m in re.finditer(r"(?<![\w.>:~])(\w+)\s*\(", text):
                given = text[m.end():closing(text, m.end() - 1)]
                names.add((m.group(1), len(arguments(given)) if given.strip() else 0))
            more = {n for n, _ in names if n in self.lambdas and n not in seen}
            if not more:
                return code, {n for n in names if n[0] not in KEYWORDS}
            for n in more:
                seen.add(n)
                code += "\n" + self.lambdas[n]


def load(source):
    functions, bases = {}, {}
    for top in ("src", "include"):
        for folder, _, files in os.walk(os.path.join(source, top)):
            for name in sorted(files):
                if not name.endswith((".C", ".H", ".cpp", ".h")):
                    continue
                with open(os.path.join(folder, name), errors="replace") as handle:
                    text = clean(handle.read())
                for m in re.finditer(r"\bclass\s+(?:\w+\s+)?(\w+)\s*(?:final\s*)?:([^;{]*)\{", text):
                    bases.setdefault(m.group(1), []).extend(
                        re.findall(r"(?:public|protected|private)\s+(?:virtual\s+)?(?:\w+::)*(\w+)",
                                   m.group(2)))
                if not name.endswith((".C", ".cpp")):
                    continue
                for m in FUNCTION.finditer(text):
                    end = closing(text, m.end() - 1)
                    span = body(text, end)
                    if span:
                        functions.setdefault(m.group(1), {}).setdefault(m.group(2), []).append(
                            Function(arguments(text[m.end():end]), text[span[0]:span[1]]))
    return functions, bases


def find(functions, bases, cls, name, seen=()):
    """The functions `name` means inside `cls`, its bases searched too."""
    own = functions.get(cls, {}).get(name)
    if own or cls in seen:
        return own or []
    for base in bases.get(cls, []):
        got = find(functions, bases, base, name, seen + (cls,))
        if got:
            return got
    return []


def reaches(functions, bases, cls, start, wanted):
    """The path of names from cls::start to code matching `wanted`, or None."""
    todo, seen = [(f, [start]) for f in functions[cls][start]], set()
    while todo:
        f, path = todo.pop(0)
        code, names = f.calls()
        if wanted.search(code):
            return path
        for n, count in sorted(names - seen):
            seen.add((n, count))
            if n == cls:
                continue
            # Fewer arguments than parameters may be defaults, unless another
            # overload takes exactly that many.
            group = find(functions, bases, cls, n)
            exact = [g for g in group if len(g.params) == count]
            todo += [(g, path + [n]) for g in
                     exact or [g for g in group if len(g.params) > count]]
    return None


GETFW = re.compile(r"(?<![.>\w])(?:this->\s*)?getFW\s*\(")


def findings(source):
    functions, bases = load(source)
    out = {}
    for cls in sorted(functions):
        for start in (cls, "Create"):
            if start not in functions[cls]:
                continue
            path = reaches(functions, bases, cls, start, GETFW)
            if path:
                out["%s::%s" % (cls, start)] = " -> ".join(path) + " -> getFW()"
    for giver in sorted(functions):
        for name, group in functions[giver].items():
            for f in group:
                for cls, number, code in f.handed:
                    if not GETFW.search(code) or cls not in functions.get(cls, {}):
                        continue
                    path = callback(functions, bases, cls, number)
                    if path:
                        out.setdefault("%s::%s" % (cls, cls), " -> ".join(path) +
                                       " -> the callback with getFW() from %s::%s" % (giver, name))
    return out, len(functions)


def callback(functions, bases, cls, number):
    """How the constructor of cls runs its argument `number`, or None."""
    for f in functions[cls][cls]:
        if number >= len(f.params):
            continue
        m = re.search(r"(\w+)\s*(?:=.*)?$", f.params[number].strip(), re.S)
        if not m:
            continue
        arg = m.group(1)
        names = {arg} | set(re.findall(
            r"(\w+)\s*(?:[({]|=)\s*(?:std::move\s*\(\s*)?%s\b" % arg, f.now)) - KEYWORDS
        path = reaches(functions, bases, cls, cls, re.compile(
            r"(?<![.>\w])(?:%s)\s*\(\s*\)" % "|".join(sorted(names))))
        if path:
            return path
    return None


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--source", default=REPO)
    parser.add_argument("-v", "--verbose", action="store_true")
    args = parser.parse_args()
    found, classes = findings(args.source)
    bad = 0
    for name, path in sorted(found.items()):
        if name not in ALLOWED:
            bad += 1
            print("FAIL %s asks for the scene before it is connected: %s" % (name, path))
        elif args.verbose:
            print("allowed %s: %s (%s)" % (name, path, ALLOWED[name]))
    for name in sorted(set(ALLOWED) - set(found)):
        bad += 1
        print("FAIL %s is in the list of allowed cases but no longer does it" % name)
    if classes < 200:
        bad += 1
        print("FAIL only %d classes read under %s" % (classes, args.source))
    print("%d classes read, %d allowed, %d wrong" % (classes, len(ALLOWED), bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
