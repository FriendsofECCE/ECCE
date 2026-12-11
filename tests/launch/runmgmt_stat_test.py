#!/usr/bin/env python3
"""Parity test for RunMgmt::checkOnMachine's output-stat shell snippet (#868).

Extracts the shell snippet directly from src/comm/commtools/RunMgmt.C and
compares its stdout against the original Perl `stat($ARGV[0])` one-liner across
file shapes, POSIX shells, GNU stat, simulated BSD stat, python3 fallback, and
garbage stat output.
"""

import ast
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

REPO = Path(__file__).resolve().parents[2]
RUNMGMT = REPO / "src/comm/commtools/RunMgmt.C"
PERL_REF = (
    '@s = stat($ARGV[0]); '
    'print "ecce-check out $s[9] $s[7]\\n" if @s'
)


def sh_quote(s):
    """Match RCommand::shQuote in src/comm/rcommand/RCommand.C."""
    return "'" + s.replace("'", "'\\''") + "'"


def extract_stat_snippet():
    """Extract the `if (!c.outputName.empty())` shell template from RunMgmt.C."""
    src = RUNMGMT.read_text(encoding="utf-8")
    m = re.search(
        r'if \(!c\.outputName\.empty\(\)\)\s*\{\s*script \+= (.*?);\s*\}',
        src, re.S,
    )
    assert m, "Could not find `if (!c.outputName.empty())` block in RunMgmt.C"
    body = m.group(1)
    assert "perl" not in body.lower(), "RunMgmt.C stat snippet still mentions perl"
    # Replace RCommand::quotePath(c.outputName) with a placeholder and evaluate
    # the concatenated C++ string literals (valid Python string literals too).
    placeholder = "__ECCE_QUOTED_PATH__"
    expr = body.replace("RCommand::quotePath(c.outputName)", repr(placeholder))
    # Remove C++ '+' operators between string literals so adjacent literals join.
    parts = []
    for tok in re.findall(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', expr):
        parts.append(ast.literal_eval(tok))
    template = "".join(parts)
    assert placeholder in template, "Extracted snippet missing quoted path placeholder"
    return template, placeholder


def run_snippet(shell_bin, snippet, cwd, env):
    # Mirror RCommand::execout's `exec 2>&1` so stray stderr cannot hide.
    proc = subprocess.run(
        [shell_bin, "-c", "exec 2>&1\n" + snippet],
        cwd=str(cwd), env=env,
        stdout=subprocess.PIPE, stderr=subprocess.PIPE,
    )
    return proc.returncode, proc.stdout.decode("utf-8", "replace")


def perl_expected(path, cwd):
    if shutil.which("perl"):
        proc = subprocess.run(
            ["perl", "-e", PERL_REF, "--", path],
            cwd=str(cwd),
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=True,
        )
        return proc.stdout.decode("utf-8", "replace")
    full = Path(cwd) / path
    try:
        st = os.stat(str(full))
    except OSError:
        return ""
    return "ecce-check out {} {}\n".format(int(st.st_mtime), st.st_size)


def make_exe(path, content):
    path.write_text(content, encoding="utf-8")
    path.chmod(0o755)


def main():
    template, placeholder = extract_stat_snippet()
    shells = [shutil.which(s) for s in ("sh", "dash", "bash") if shutil.which(s)]
    assert shells, "No POSIX shell found"

    with tempfile.TemporaryDirectory(prefix="ecce-runmgmt-stat-") as tmp:
        root = Path(tmp)
        work = root / "run"
        work.mkdir()

        # Build representative output targets.
        (work / "calc.out").write_bytes(b"energy = -76.123456\n" * 17)
        os.utime(str(work / "calc.out"), (1700000123, 1700000123))
        (work / "empty.out").write_bytes(b"")
        os.utime(str(work / "empty.out"), (1700000456, 1700000456))
        (work / "link.out").symlink_to("calc.out")
        (work / "dangling.out").symlink_to("no-such-target.out")
        (work / "space 'q' $var `id`.out").write_bytes(b"hello world\n")
        os.utime(str(work / "space 'q' $var `id`.out"), (1700000789, 1700000789))
        (work / "-dash.out").write_bytes(b"leading dash\n")
        os.utime(str(work / "-dash.out"), (1700000999, 1700000999))

        targets = [
            "calc.out",
            "empty.out",
            "link.out",
            "dangling.out",
            "missing.out",
            "space 'q' $var `id`.out",
            "-dash.out",
        ]

        # 1. Native environment (GNU stat on Linux / MSYS2, BSD stat on macOS).
        checked = 0
        for sh_bin in shells:
            for name in targets:
                snippet = template.replace(placeholder, sh_quote(name))
                rc, got = run_snippet(sh_bin, snippet, work, os.environ)
                want = perl_expected(name, work)
                assert rc == 0 and got == want, (
                    "native %s %r: rc=%d got=%r want=%r" % (sh_bin, name, rc, got, want)
                )
                checked += 1

        # 2. Simulated BSD/macOS stat (rejects -c, supports -L -f '%m %z' -- FILE;
        #    no python3 on PATH so the BSD stat branch must succeed on its own).
        bsd_bin = root / "bsd_bin"
        bsd_bin.mkdir()
        make_exe(
            bsd_bin / "stat",
            "#!" + sys.executable + "\n"
            "import os, sys\n"
            "args = sys.argv[1:]\n"
            "if '-c' in args:\n"
            "    sys.stderr.write('stat: illegal option -- c\\n')\n"
            "    sys.exit(1)\n"
            "assert args[:3] == ['-L', '-f', '%m %z'], args\n"
            "rest = args[3:]\n"
            "if rest and rest[0] == '--':\n"
            "    rest = rest[1:]\n"
            "st = os.stat(rest[0])\n"
            "print(int(st.st_mtime), st.st_size)\n",
        )
        bsd_env = dict(os.environ, PATH=str(bsd_bin))
        for sh_bin in shells:
            for name in targets:
                snippet = template.replace(placeholder, sh_quote(name))
                rc, got = run_snippet(sh_bin, snippet, work, bsd_env)
                want = perl_expected(name, work)
                assert rc == 0 and got == want, (
                    "bsd-stat %s %r: rc=%d got=%r want=%r" % (sh_bin, name, rc, got, want)
                )
                checked += 1

        # 3. Simulated host with no stat binary at all -> must fall back to python3.
        py_bin = root / "py_bin"
        py_bin.mkdir()
        (py_bin / "python3").symlink_to(sys.executable)
        py_env = dict(os.environ, PATH=str(py_bin))
        for sh_bin in shells:
            for name in targets:
                snippet = template.replace(placeholder, sh_quote(name))
                rc, got = run_snippet(sh_bin, snippet, work, py_env)
                want = perl_expected(name, work)
                assert rc == 0 and got == want, (
                    "python3-fallback %s %r: rc=%d got=%r want=%r"
                    % (sh_bin, name, rc, got, want)
                )
                checked += 1

        # 4. Broken stat printing multi-line GNU -f filesystem output with rc=0
        #    and no python3 -> case guard must reject garbage (emit nothing).
        bad_bin = root / "bad_bin"
        bad_bin.mkdir()
        make_exe(
            bad_bin / "stat",
            "#!/bin/sh\n"
            "for a in \"$@\"; do [ \"$a\" = -c ] && exit 1; done\n"
            "printf '  File: \"%s\"\\n    ID: 12345 67890\\n' \"$1\"\n"
            "exit 0\n",
        )
        bad_env = dict(os.environ, PATH=str(bad_bin))
        for sh_bin in shells:
            snippet = template.replace(placeholder, sh_quote("calc.out"))
            rc, got = run_snippet(sh_bin, snippet, work, bad_env)
            assert rc == 0 and got == "", (
                "garbage-stat %s: expected empty output, got rc=%d %r" % (sh_bin, rc, got)
            )
            checked += 1

    print(
        "PASS runmgmt_stat: %d checks across %d shells (GNU stat, BSD stat, python3 fallback, garbage guard)"
        % (checked, len(shells))
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
