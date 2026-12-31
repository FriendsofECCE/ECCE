"""A test script that ends well but ran none of its checks fails (#1309).

Python loads this before the script (sitecustomize.py; CMakeLists.txt sets
the path for every test).  It notes which check lines (checklines.py) run,
and at the end prints in one fixed form, which tests/summary.py reads:

    CHECKS: 12 of 14 check lines ran
    PARTLY SKIPPED: rotation: xdotool is not installed
    SKIPPED: no gmx

Exit 0 with no check line run becomes 1, or 77 when the script printed that
it skips.  A script without a line known as a check is left alone; the lint
tests/tools/tests_check_something_test.py is there for those.
Needs Python 3.12 (sys.monitoring); an older one runs the tests unguarded.
"""

import atexit
import builtins
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TESTS = os.path.dirname(HERE) + os.sep
SKIP = 77
#  "SKIP: why", "SKIPPED part: why", "skip  why"; not "skipped 3 files".
SAID = re.compile(r"^\W*(?:SKIP(?:PED|PING|S)?\b[:\s-]*|skip(?:ped|ping)?:\s*)(?=\S)(.*)")


def _script():
    """The script Python was started with, if it is one of the tests."""
    for arg in sys.orig_argv[1:]:
        if arg in ("-c", "-m", "-"):
            return None
        if arg.endswith(".py"):
            path = os.path.abspath(arg)
            return path if path.startswith(TESTS) else None
    return None


def _forget():
    """What the test itself starts is not a test."""
    kept = [p for p in os.environ.get("PYTHONPATH", "").split(os.pathsep)
            if p and os.path.abspath(p) != HERE]
    if kept:
        os.environ["PYTHONPATH"] = os.pathsep.join(kept)
    else:
        os.environ.pop("PYTHONPATH", None)


class Guard(object):

    def __init__(self, script):
        self.script = script
        self.pid = os.getpid()
        self.lines = {}         # file -> its check lines
        self.ran = {}           # file -> those that ran
        self.skips = []
        self.main = None        # code object of the script
        self.status = None
        #  `# ecce-checks: N`: fewer checks run than that fails (#1309).
        self.declared = None
        self.tally = {}         # file -> lines of which each run is a check
        self.counted = 0        # checks run: calls of a check + tallied lines
        try:
            import checklines
            with open(script, encoding="utf-8") as f:
                self.declared = checklines.declared(f.read())
        except (OSError, ValueError):
            pass

    def wanted(self, name):
        path = os.path.abspath(name)
        if path != self.script and not (
                path.startswith(TESTS) and re.search(r"(_test|run_tests?)\.py$", path)):
            return None
        if path not in self.lines:
            import checklines
            try:
                with open(path, encoding="utf-8") as f:
                    source = f.read()
                self.lines[path] = checklines.counted(source, path)
                if self.declared is not None:
                    self.tally[path] = checklines.tallied(source, path)
            except (OSError, SyntaxError, ValueError):
                self.lines[path] = set()
            self.ran[path] = set()
        return path

    def watch(self):
        mon = sys.monitoring
        tool = next((i for i in (4, 3) if mon.get_tool(i) is None), None)
        if tool is None:
            return
        mon.use_tool_id(tool, "ecce-checks")
        ev = mon.events

        def started(code, _offset):
            if code.co_filename.startswith("<"):
                return mon.DISABLE
            path = self.wanted(code.co_filename)
            if path:
                events = ev.LINE
                if self.declared is not None:
                    events |= ev.CALL
                if path == self.script and code.co_name == "<module>" and not self.main:
                    self.main = code
                    events |= ev.PY_RETURN
                mon.set_local_events(tool, code, events)
            return mon.DISABLE

        def line(code, number):
            path = os.path.abspath(code.co_filename)
            if number in self.lines.get(path, ()):
                self.ran[path].add(number)
            if number in self.tally.get(path, ()):
                self.counted += 1
                return None     # every run of it is one more check
            return mon.DISABLE

        import checklines

        def called(code, _offset, func, _arg0):
            #  A call made inside a check function is part of that check.
            if checklines._is_check_name(code.co_name):
                return mon.DISABLE
            name = getattr(func, "__name__", None) or type(func).__name__
            if checklines._is_check_name(name) or type(func).__name__ == "Checks":
                self.counted += 1
                return None
            return mon.DISABLE

        def returned(code, _offset, _value):
            if code is self.main:
                self.status = 0

        def unwound(code, _offset, exc):
            if code is self.main:
                self.status = 1
                if isinstance(exc, SystemExit):
                    self.status = exc.code if isinstance(exc.code, int) else \
                        0 if exc.code is None else 1

        mon.register_callback(tool, ev.PY_START, started)
        mon.register_callback(tool, ev.LINE, line)
        mon.register_callback(tool, ev.CALL, called)
        mon.register_callback(tool, ev.PY_RETURN, returned)
        mon.register_callback(tool, ev.PY_UNWIND, unwound)
        mon.set_events(tool, ev.PY_START | ev.PY_UNWIND)

    def listen(self):
        plain = builtins.print

        def heard(*args, **kwargs):
            if args and isinstance(args[0], str) and "file" not in kwargs:
                for text in " ".join(map(str, args)).splitlines():
                    said = SAID.match(text)
                    if said and said[1] not in self.skips:
                        self.skips.append(said[1].strip())
            return plain(*args, **kwargs)
        builtins.print = heard

    def verdict(self):
        """(exit status, lines to print) for a script that ended by itself."""
        known = self.lines.get(self.script) or set()
        ran = sum(len(r) for r in self.ran.values())
        why = "; ".join(self.skips)
        if self.status == SKIP:
            return SKIP, ["SKIPPED: " + why] if why else []
        if self.status:
            return self.status, []
        if self.declared is not None and self.declared < 1:
            return 1, ["FAIL: declares %d checks; a test must check something"
                       % self.declared]
        if known and not ran:
            if why:
                return SKIP, ["SKIPPED: " + why]
            return 1, ["FAIL: 0 of %d check lines ran, nothing was tested"
                       % len(known)]
        out = []
        if known:
            mine = self.ran.get(self.script, ())
            out.append("CHECKS: %d of %d check lines ran" % (len(mine), len(known)))
        if self.declared is not None:
            out.append("COUNTED: %d of %d declared checks ran"
                       % (self.counted, self.declared))
            if self.counted < self.declared and not why:
                out.append("FAIL: only %d of %d declared checks ran"
                           % (self.counted, self.declared))
                return 1, out
        if why:
            out.append("PARTLY SKIPPED: " + why)
        return 0, out

    def end(self):
        if os.getpid() != self.pid or self.status is None:
            return
        status, lines = self.verdict()
        try:
            for text in lines:
                sys.stdout.write(text + "\n")
            sys.stdout.flush()
            sys.stderr.flush()
        except (OSError, ValueError, AttributeError):
            pass
        if status != self.status:
            os._exit(status)


def start():
    script = _script()
    if not script:
        return
    _forget()
    if not hasattr(sys, "monitoring"):
        return
    guard = Guard(script)
    #  Registered first, so it runs after the script's own clean-up.
    atexit.register(guard.end)
    guard.listen()
    guard.watch()
