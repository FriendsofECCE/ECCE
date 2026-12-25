#!/usr/bin/env python3
"""What people attach to a public page holds no names and no secrets (#143).

A made-up home folder, computer, calculation and one secret of each kind are
planted in the logs, the settings and the environment. None may be in what
ecce-diagnose writes, nor in a cleaned `ecce --bug` folder, nor in the
Windows report; versions, services and errors must still be readable.
"""
import glob
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
PACKAGING = os.path.join(os.path.dirname(os.path.dirname(HERE)), "packaging")
sys.dont_write_bytecode = True
sys.path.insert(0, PACKAGING)

# None of these may be left, in any case of the letters.
PRIVATE = """zoeq quillfeather barium7 cluster9 chem-example secretsite xq99
quuxolate spodumol plughite wibblium proj-4711 192.0.2.17 2001:db8 52:54:00
pw-aaa111 tok-bbb222 ggg777ggg key-ccc333 url-ddd444 bea-eee555 env-fff666
hush-ggg777 wobblegroup""".split()

LOG = """12:34:56 mosquitto version 2.0.21 starting
Error: Address already in use on port 1883
opened file:///home/zoeq/chem/quuxolate_opt/run.out for writing
calculation quuxolate_opt failed with code 7
connect to barium7.chem-example.se (192.0.2.17) port 22 failed
fe80 peer 2001:db8::17 and card 52:54:00:12:34:56, listening on 127.0.0.1:8095
ssh zoeq@cluster9.chem-example.se: Permission denied
Accepted publickey for user zoeq from 192.0.2.17
GET http://barium7:8096/Ecce/users/zoeq/spodumol%20study/plughite HTTP/1.1
copied to /pfs/proj-4711/z/zoeq/wibblium__a8Xq2Z/submit__wibblium
copied to "/data/my work/plughite 2/out.log"
C:\\Users\\zoeq\\ECCE\\spodumol study\\x.log
wibblium.out: no such file; plughite-2 and Spodumol Study skipped
#SBATCH -A proj-4711
#SBATCH --mail-user=zoeq@chem-example.se
Name: Zoe Quillfeather <zoe.quillfeather@chem-example.se>
-rw-r--r-- 1 zoeq wobblegroup 12 Jan  1 00:00 mosquitto.log
password=pw-aaa111
api_token: tok-bbb222
token ghp_ggg777ggg777ggg
-----BEGIN PRIVATE KEY-----
key-ccc333
-----END PRIVATE KEY-----
proxy http://joe:url-ddd444@proxy.chem-example.se/
Authorization: Bearer bea-eee555
libwx_gtk3u-3.2.so.0 => /usr/lib/x86_64-linux-gnu/libwx_gtk3u-3.2.so.0
std::bad_alloc in PropTable::value() at PropTable.C:120
last line of the log
"""
READABLE = ["mosquitto version 2.0.21", "Address already in use on port 1883",
            "failed with code 7", "Permission denied", "12:34:56",
            "127.0.0.1:8095", "/usr/lib/x86_64-linux-gnu/libwx_gtk3u-3.2.so.0",
            "std::bad_alloc in PropTable::value() at PropTable.C:120",
            "last line of the log"]
failures = []


def check(ok, what):
    print("%s  %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as handle:
        handle.write(text)


def contents(folder):
    text = ""
    for base, _, files in os.walk(folder):
        for f in files:
            with open(os.path.join(base, f), errors="replace") as handle:
                text += "\n%s\n%s" % (
                    os.path.relpath(os.path.join(base, f), folder),
                    handle.read())
    return text


def judge(what, text):
    for word in PRIVATE:
        lines = [l for l in text.splitlines() if word in l.lower()]
        check(not lines, "%s: no %s%s" % (what, word,
                                          "  %r" % lines[:2] if lines else ""))
    for words in READABLE:
        check(words in text, "%s: still has %r" % (what, words))


def main():
    with tempfile.TemporaryDirectory() as root:
        home = os.path.join(root, "home", "zoeq")
        state, ecce = os.path.join(home, ".ECCE"), os.path.join(root, "ecce")
        write(os.path.join(ecce, "data", "client", "config", "Version"),
              "9.8.0\n")
        write(os.path.join(state, "mosquitto.log"), LOG)
        write(os.path.join(state, "dataserver", "logs", "error_log"), LOG)
        write(os.path.join(state, "MyMachines"),
              "cluster9\tcluster9.chem-example.se\tGeneric\n")
        write(os.path.join(state, "CONFIG.cluster9"),
              "NWChem: /home/zoeq/bin/nwchem\nsecret: hush-ggg777\n")
        write(os.path.join(home, ".ssh", "config"),
              "Host barium7\n  HostName xq99.secretsite\n")
        write(os.path.join(home, ".bashrc"), "export X_TOKEN=env-fff666\n")
        users = os.path.join(state, "dataserver", "htdocs", "Ecce", "users",
                             "zoeq")
        for name in ("spodumol study/plughite", "quuxolate_opt", "wibblium"):
            os.makedirs(os.path.join(users, name))
        run = os.path.join(root, "runs", "wibblium__a8Xq2Z")
        write(os.path.join(run, "submit__wibblium"),
              "#!/bin/sh\n#SBATCH -A proj-4711\necho plughite\nexit 3\n")
        write(os.path.join(run, "plughite.nw"), "title \"plughite\"\n")
        tools = os.path.join(root, "bin")
        for name, does in (("ssh", "exit 1"), ("hostname", "echo barium7"),
                           ("journalctl", "exit 1"), ("dmesg", "exit 1")):
            write(os.path.join(tools, name), "#!/bin/sh\n%s\n" % does)
            os.chmod(os.path.join(tools, name), 0o755)
        env = {"HOME": home, "USER": "zoeq", "ECCE_REALUSER": "zoeq",
               "ECCE_HOME": ecce, "ECCE_TMPDIR": root, "TMPDIR": root,
               "HOSTNAME": "barium7", "WANDB": "env-fff666",
               "ECCE_SERVER_LOGIN": "zoeq", "LANG": "C.UTF-8",
               "PATH": tools + ":/usr/bin:/bin:/usr/sbin:/sbin"}
        cleaner = os.path.join(PACKAGING, "ecce_report.py")

        bug = os.path.join(root, "ecce-bug-1")
        write(os.path.join(bug, "session.log"), LOG)
        write(os.path.join(bug, "jobs", "job1", "submit__wibblium"), "x\n")
        result = subprocess.run([sys.executable, cleaner, "--clean", bug],
                                env=env, timeout=60)
        check(result.returncode == 0, "the folder of ecce --bug is cleaned")
        judge("ecce --bug", contents(bug))

        if os.name != "nt":
            out = os.path.join(root, "out")
            result = subprocess.run(
                ["/bin/bash", os.path.join(PACKAGING, "ecce-diagnose"), "-o",
                 out, run], env=env, cwd=root, timeout=280,
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            check(result.returncode == 0, "ecce-diagnose ends well: %s" %
                  result.stdout.decode()[-300:])
            check(b"Read the file before" in result.stdout and
                  b"Nothing was sent" in result.stdout, "it says to read it")
            text = contents(out)
            judge("ecce-diagnose", text)
            check("9.8.0" in text, "ECCE's version")
            check(not glob.glob(os.path.join(root, "ecce-diagnose.*")),
                  "nothing unmasked is left behind")

        # The part for Windows, with stand-ins for what only Windows has
        os.environ.clear()
        os.environ.update(env)
        import ecce_report
        ecce_report._registry = lambda path, name: \
            "Some Adapter" if path.endswith("0000") else ""
        ecce_report._run = lambda *command: \
            '"mosquitto.exe","1"\n"private-thing.exe","2"\n'
        text = ecce_report.maskSecrets(ecce_report.windowsReport().encode()
                                       ).decode()
        names = ecce_report.Names()
        names.learn(text)
        text = names.mask(text)
        judge("Windows", text)
        for words in ("9.8.0", "Some Adapter", "mosquitto.exe"):
            check(words in text, "Windows: has " + words)
        check("private-thing" not in text, "Windows: ECCE's programs only")
    print("%d failed" % len(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
