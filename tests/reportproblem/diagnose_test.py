#!/usr/bin/env python3
"""ecce-diagnose, as Help > Report a Problem... runs it (#1100).

Runs the script as on macOS (a stand-in `uname`), in a home folder of its own
with crash reports, a job log and settings that hold made-up secrets: it must
reach its last section, copy only ECCE's crash reports and quote no secret.

  diagnose_test.py <ecce-diagnose>
"""
import glob
import os
import re
import subprocess
import sys
import tempfile
import time

SECRETS = {
    "MY_TOKEN=%s": "tok-aaa111", "FOO_KEY=%s": "key-bbb222",
    "MYPW=%s": "pw-ccc333", "DB_PWD=%s": "pwd-ddd444",
    "PROXY=http://joe:%s@proxy.example:80/": "url-eee555",
    "HEADER=Bearer %s": "bea-fff666", "OTHER=ghp_%s": "ggg777ggg777ggg",
}
LOG = """started
Authorization: Basic log-hhh888
run --password log-iii999 --cores 4
{"password": "log-jjj000", "user": "joe"}
-----BEGIN OPENSSH PRIVATE KEY-----
log-kkk111
-----END OPENSSH PRIVATE KEY-----
    bG9nLW1tbTMzMw==
    -----END PRIVATE KEY-----
{\\"api_token\\": \\"log-nnn444\\"}
finished normally
"""

failures = []


def check(ok, what):
    print("%s  %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)


def write(path, text, mode=0o644):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as handle:
        handle.write(text)
    os.chmod(path, mode)


def caseLabels(source):
    """Lines the bash 3.2 of macOS stops at: a case label without its
    opening parenthesis inside a $( ) of several lines."""
    bad, inside = [], False
    for number, line in enumerate(source.splitlines(), 1):
        if inside and re.match(r"\s*[^\s(#][^()]*\)\s+\S.*;;\s*$", line):
            bad.append(number)
        if re.search(r"\$\([^)]*(do|then|in|\{)\s*$", line):
            inside = True
        elif re.match(r"\s*(done|fi|esac|\})?[^(]*\)", line) and \
                ";;" not in line:
            inside = False
    return bad


def masked(script, text):
    """What mask() of the script makes of the bytes; None when it fails."""
    with open(script) as handle:
        rules = re.search(r"^mask\(\) [({]\n.*?^[)}]\n", handle.read(),
                          re.M | re.S).group(0)
    # A UTF-8 locale, in which the sed of macOS stops at other bytes
    env = dict(os.environ, LC_ALL="en_US.UTF-8")
    result = subprocess.run(["/bin/bash", "-c", rules + "mask"], input=text,
                            env=env, capture_output=True, timeout=60)
    return None if result.returncode else result.stdout


def masking(script):
    table = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                         "masking.txt")
    count = 0
    with open(table) as handle:
        for line in handle.read().split("\n"):
            if not line or line.startswith("#"):
                continue
            count += 1
            line = line.replace("<TAB>", "\t").replace("<LF>", "\n") + "\n"
            text, arrow, want = line.partition(" ==> ")
            got = masked(script, (text + "\n" if arrow else line).encode())
            want = want if arrow else line
            check(got == want.encode(), "%r%s" % (
                want, "" if got == want.encode() else "   got: %r" % got))
    check(count > 80, "%d lines in the table" % count)
    check(masked(script, b"caf\xe9 12\npassword=abc\n") ==
          b"caf\xe9 12\npassword=<masked>\n", "a byte that is not UTF-8")
    start = time.time()
    got = masked(script, b"x http://a:b@c/ bearer abc, " * 2000 + b"\n" +
                 b"y" * 5000000 + b"\n")
    check(got is not None and b"b@c" not in got and len(got) < 100000 and
          time.time() - start < 20, "long lines (%.1f s)" %
          (time.time() - start))


def cannotMask(script, root):
    """Without a working sed for the last pass nothing unmasked stays."""
    tools, out = os.path.join(root, "nosed"), os.path.join(root, "out2")
    write(os.path.join(tools, "ssh"), "#!/bin/sh\nexit 1\n", 0o755)
    write(os.path.join(tools, "sed"), "#!/bin/sh\nexit 1\n", 0o755)
    result = subprocess.run(
        ["/bin/bash", script, "-o", out], cwd=root, capture_output=True,
        env={"HOME": root, "ECCE_REALUSER": "nobody", "ECCE_TMPDIR": root,
             "PATH": tools + ":/usr/bin:/bin:/usr/sbin:/sbin"}, timeout=280)
    check(result.returncode != 0 and os.listdir(out) == [],
          "masking fails: status %d, files %s" % (result.returncode,
                                                  os.listdir(out)))


def main(script):
    with open(script) as handle:
        bad = caseLabels(handle.read())
    check(not bad, "case labels that bash 3.2 can read (lines %s)" % bad)
    check(subprocess.run(["/bin/bash", "-n", script]).returncode == 0,
          "this machine's bash can read the script")
    masking(script)

    with tempfile.TemporaryDirectory() as root:
        home, out = os.path.join(root, "home"), os.path.join(root, "out")
        tools = os.path.join(root, "bin")
        write(os.path.join(tools, "uname"), "#!/bin/sh\necho Darwin\n", 0o755)
        # No connection to anything from a test
        write(os.path.join(tools, "ssh"), "#!/bin/sh\nexit 1\n", 0o755)
        reports = os.path.join(home, "Library", "Logs", "DiagnosticReports")
        write(os.path.join(reports, "organizer-2026-01-01-000000.ips"),
              '{"stack": 1}\nrun --db-password ips-ooo555\n', 0o444)
        write(os.path.join(reports, "python3-2026-01-01-000001.ips"),
              '{"parent": "ecce"}')
        write(os.path.join(reports, "python3-2026-01-01-000002.ips"),
              '{"parent": "other"}')
        write(os.path.join(reports, "Mail-2026-01-01-000000.ips"), "{}")
        write(os.path.join(home, ".ECCE", "CONFIG.test"),
              "site: test\npassword: cfg-lll222\n")
        user = "reporttest"
        job = os.path.join(root, "ecce_" + user, "jobs", "job1")
        write(os.path.join(job, "eccejobstore.conf"), "codeName: test\n")
        write(os.path.join(job, "eccejobmaster.log"), LOG)
        # Longer than what is quoted; the cut must not free a secret
        with open(os.path.join(job, "eccejobstore.log"), "w") as handle:
            handle.write("password=" + "log-ppp666" * 300000 + "\n")
            handle.write("end of the store log\n")
        env = {"HOME": home, "ECCE_REALUSER": user, "ECCE_TMPDIR": root,
               "PATH": tools + ":/usr/bin:/bin:/usr/sbin:/sbin"}
        for pattern, secret in SECRETS.items():
            name, value = (pattern % secret).split("=", 1)
            env[name] = value
        result = subprocess.run(["/bin/bash", script, "-o", out], env=env,
                                capture_output=True, text=True, timeout=280,
                                cwd=root)
        check(result.returncode == 0, "exit status %d" % result.returncode)
        check("syntax error" not in result.stderr, "no syntax error")
        texts = glob.glob(os.path.join(out, "ecce-diagnostics-*"))
        check(len(texts) == 1, "one text file: %s" % texts)
        text = open(texts[0], errors="replace").read() if texts else ""
        check("===== End =====" in result.stdout + text,
              "all sections, to the last one")
        check("finished normally" in text, "the job's log is quoted")
        check("end of the store log" in text and len(text) < 3000000,
              "only the end of a long log (%d)" % len(text))
        copied = sorted(os.path.basename(f) for f in
                        glob.glob(os.path.join(out, "crash-reports", "*")))
        check(copied == ["organizer-2026-01-01-000000.ips",
                         "python3-2026-01-01-000001.ips"],
              "ECCE's crash reports only: %s" % copied)
        report = os.path.join(out, "crash-reports",
                              "organizer-2026-01-01-000000.ips")
        with open(report) as handle:
            text += handle.read()
        check('"stack": 1' in text and os.access(report, os.W_OK),
              "a read-only crash report is masked, not lost")
        secrets = list(SECRETS.values()) + re.findall(r"log-\w+", LOG) + \
            ["cfg-lll222", "ips-ooo555", "log-ppp666", "bG9nLW1tbTMzMw"]
        check(len(secrets) == 16, "16 secrets planted (%d)" % len(secrets))
        for secret in secrets:
            check(secret not in text, "not in the text: " + secret)
        cannotMask(script, root)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(os.path.abspath(sys.argv[1])))
