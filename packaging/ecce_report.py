#!/usr/bin/env python3
"""What leaves the computer in a problem report (#143, #1100).

  ecce_report.py --clean PATH...   replace secrets and names in files/folders
  ecce_report.py --secrets         secrets only, standard input to output
  ecce_report.py [-o directory]    Windows: collect one text file

People attach these files to a public page, so names are taken out as well as
passwords: user, computers, addresses, folders and calculations. Paths are
kept only where they are known to be harmless. Rather too much than too
little. Standard library only; it sends nothing.
util/SecretMask has the same rules for secrets; tests/reportproblem/masking.txt
runs through both.
"""
import base64
import getpass
import os
import platform
import re
import shutil
import socket
import subprocess
import sys
import time
import unicodedata
import urllib.parse

# ---------------------------------------------------------------- secrets
_B = rb"[ \t]"
_W = rb"[A-Za-z0-9_\x01-]"
_N = rb"[^A-Za-z0-9_\x01-]"
# A name ends after 80 characters: without an end, one long word takes minutes
_SECRET = (rb"(?:(?:pass|secret|token|credential|cookie|auth)" + _W +
           rb"{0,80}|pwd|pw|key)")
_PW = rb"(?:password|passwd|passphrase)"
_DQ = rb'"(?:[^"\\]|\\.)*(?:\\?$|")'
_SQ = rb"'[^']*(?:'|$)"
# one argument as a shell reads it; a quote left open runs to the end
_ARG = (rb"(?:" + _DQ + rb"|" + _SQ + rb"|\\" + _B + rb"|[^ \t\"'=:])(?:" +
        _DQ + rb"|" + _SQ + rb"|\\" + _B + rb"|[^ \t\"'])*")
_WORDS = (rb"is|are|was|were|has|have|had|for|of|on|in|to|or|and|not|no|from|"
          rb"with|by|at|as|if|the|must|may|can|cannot|will|should|needs|"
          rb"required|incorrect|wrong|invalid|expired|changed|accepted|"
          rb"rejected|failed|missing|empty|protected|authentication|auth|"
          rb"file|files|prompt|dialog|field|entry|login")
_PLAIN = (rb"(^|[^A-Za-z])(au|pa|bypa|compa|bypas|compas|monk|donk|turk|hock|"
          rb"jock|np|ap|lap|flap)(thoritative|thorities|thority|thoring|"
          rb"thored|thors|thor|ssivation|ssivated|ssively|ssive|ssages|ssage|"
          rb"ssing|sses|ssed|s|ey|w)(?=[^A-Za-z]|$)")
_I = re.I
# \x01 inside a harmless word (author, compass, PWD) and \x02 after one keep
# the later rules from matching it.
_RULES = [(re.compile(p, f), r) for p, f, r in (
    (rb"(://[^/: \t]*:)[^/ \t]+@", 0, rb"\1<masked>@"),
    (rb"(^|[^A-Za-z0-9])(?:sk-|hf_|gh[a-z]_|github_pat_|glpat-|xox[a-z]-|AKIA|"
     rb"eyJ)[A-Za-z0-9_/+.-]{8,}", 0, rb"\1<masked>"),
    (rb"^([^A-Za-z0-9_-]*" + _PW + _B + rb"+)[^ \t=:].*", _I, rb"\1<masked>"),
    (_PLAIN, _I, b"\\1\\2\x01\\3"),
    (rb"(^|[^A-Za-z])(pa|pubkey|preferred)(sswordau|au)(thentications?)", _I,
     b"\\1\\2\x01\\3\x01\\4"),
    (rb"(^|[^A-Za-z0-9_-])(-*(?:old)?pw)(d)(?=[^A-Za-z0-9_-]|$)", _I,
     b"\\1\\2\x01\\3"),
    # Apache's modules, [authz_core:error], in front of its messages
    (rb"(^|[^A-Za-z0-9_-])(au)(th[nz]?_(?:basic|core|digest|file|groupfile|"
     rb"host|user))(?=:)", 0, b"\\1\\2\x01\\3"),
    (rb"(^|" + _N + rb")(" + _PW + rb")(" + _B + rb"+(?:" + _WORDS +
     rb"))(?=" + _N + rb"|$)", _I, b"\\1\\2\x02\\3"),
    (rb"([A-Za-z0-9_])(::~?[A-Za-z0-9_]+[(])", 0, b"\\1\x02\\2"),
    (rb"(" + _SECRET + rb"\\*[\"']?" + _B + rb"*[=:]" + _B +
     rb"*)[^ \t].*", _I, rb"\1<masked>"),
    (rb"((?:^|" + _N + rb")(?:-" + _W + rb"{0,80}" + _SECRET + rb"|bearer|" + _PW +
     rb")" + _B + rb"+)" + _ARG, _I, rb"\1<masked>"),
)]
_MAYBE = re.compile(rb"://|sk-|hf_|gh[a-z]_|github_pat_|glpat-|xox|akia|eyj|"
                    rb"pass|secret|token|credential|cookie|auth|bearer|pw|key",
                    _I)
# Forms that only this file knows; what Report a Problem packs has been here.
_PART = rb"(?:pass|secret|token|credential|apikey|api_key|private_?key)"
_MORE = [(re.compile(p, f), r) for p, f, r in (
    (rb"(^|[^A-Za-z0-9])(?:ASIA[A-Z0-9]{12,}|AIza[A-Za-z0-9_-]{20,}|"
     rb"(?:xapp-|[sr]k_(?:live|test)_|npm_|pypi-)[A-Za-z0-9_-]{8,}|"
     rb"AAAA[A-Z][A-Za-z0-9+/]{16,}=*|SHA256:[A-Za-z0-9+/]{43}|"
     rb"\$(?:apr1|[0-9][a-z]?|y)\$[A-Za-z0-9./$=,]{8,})", 0, rb"\1<masked>"),
    (rb"(hooks\.slack\.com/)[^ \t\"'<>]+", _I, rb"\1<masked>"),
    (rb"((?:^|[ \t])(?:-u|--user|--proxy-user)(?:[ \t]*|=)[\"']?[^ \t:\"'/]+:)"
     rb"[^ \t]+", 0, rb"\1<masked>"),
    (rb"(\bsshpass[ \t]+-p[ \t]*)" + _ARG, _I, rb"\1<masked>"),
    (rb"(\b(?:mysql|mariadb)\w*[ \t](?:[^\n]*[ \t])?-p)[^ \t]+", _I,
     rb"\1<masked>"),
    (rb"(<[\w:.-]{0,80}" + _PART + rb"[\w:.-]{0,80}(?:[ \t][^<>]*)?>)"
     rb"[^<]+(?=</|$)", _I, rb"\1<masked>"),
    # "name": "password", "value": "x"; key="password" value="x"
    (rb"([\"'][\w.-]{0,80}" + _PART + rb"[\w.-]{0,80}[\"'][ \t]*,?[ \t]*"
     rb"(?:[\"']?value[\"']?[ \t]*[=:][ \t]*)?)(?![\"']value\b)(?:\"[^\"]+\"?|'[^']+'?)", _I,
     rb"\1<masked>"),
    (rb"(\b" + _PW + rb"[ \t]+(?:is|was)[ \t]+)(?!(?:" + _WORDS +
     rb")\b)[^ \t]+", _I, rb"\1<masked>"),
    (rb"((?:\b(?:creds?|otp|pin|kennwort)|l\xc3\xb6senord)[\"']?[ \t]*[=:]"
     rb"[ \t]*)[^ \t].*", _I, rb"\1<masked>"),
)]
_BASIC = re.compile(rb"(\bbasic[ \t]+)([A-Za-z0-9+/]{4,}={0,2})", _I)
# The value is on the next line
_OPEN = re.compile(rb"(?:" + _SECRET + rb"[\"']?[ \t]*[=:][ \t]*"
                   rb"(?:bearer|basic|[|>][+-]?|[\\\"'])?|<[\w:.-]{0,80}" +
                   _PART + rb"[\w:.-]{0,80}>)[ \t\r]*$", _I)
_ALONE = re.compile(rb"^[ \t]*[^ \t<][^ \t]*[ \t\r]*$")
_COLOUR = re.compile(rb"\x1b\[[0-9;?]*[A-Za-z]")
_BEGIN = re.compile(rb"----[- ]BEGIN .*PRIVATE KEY")
_WHOLE = re.compile(rb"----[- ]BEGIN .*----[- ]END .*PRIVATE KEY")
_END = re.compile(rb"----[- ]END .*PRIVATE KEY")
_BASE64 = re.compile(rb"^[ \t]*[A-Za-z0-9+/=]{2,}[ \t\r]*$")
GONE = b"<masked>"


def maskSecrets(data):
    """The bytes without passwords, keys and tokens."""
    out, held, inkey, after = [], [], False, False
    data = _COLOUR.sub(b"", data)
    for line in data.splitlines(True) if b"\r" not in data else \
            re.findall(rb"[^\n]*\n|[^\n]+$", data):
        body = line[:-1] if line.endswith(b"\n") else line
        end = line[len(body):]
        value = after and not inkey and _ALONE.match(body)
        after = len(body) < 4096 and _OPEN.search(body)
        if value and not _BEGIN.search(body):
            out += held + [GONE + end]
            held = []
        elif len(body) > 65536:
            out += [GONE + b"\n"] * len(held) if b"PRIVATE KEY" in body \
                else held
            held = []
            out.append(b"(a line of %d characters, left out)" % len(body) + end)
        elif inkey:
            out.append(GONE + end)
            inkey = not _END.search(body)
        elif _BEGIN.search(body):
            out += held + [GONE + end]
            held = []
            inkey = not _WHOLE.search(body)
        elif _END.search(body):       # its first line was cut off
            out += [GONE + b"\n"] * len(held) + [GONE + end]
            held = []
        elif len(body) < 200 and _BASE64.match(body):
            held.append(_maskLine(body) + end)
        else:
            out += held
            held = []
            out.append(_maskLine(body) + end)
    return b"".join(out + held)


def _maskLine(body):
    if _MAYBE.search(body):
        for pattern, to in _RULES:
            body = pattern.sub(to, body)
        body = body.replace(b"\x01", b"").replace(b"\x02", b"")
    for pattern, to in _MORE:
        body = pattern.sub(to, body)
    return _BASIC.sub(_basic, body)


def _basic(m):
    """Basic am9lOmFiYw== is joe:abc; "basic functions" is no password."""
    try:
        login = base64.b64decode(m.group(2) + b"=" * (-len(m.group(2)) % 4))
    except ValueError:
        return m.group(0)
    return m.group(1) + GONE if b":" in login else m.group(0)


# ------------------------------------------------------------------ names
# Words that are too common, or too useful, to be taken for a private name.
COMMON = set("""root ecce user users home local localhost localdomain system
data tmp temp var usr opt etc bin sbin lib lib64 libexec run runs jobs job work
scratch nobackup proj project projects pfs nfs mnt media srv shared share
inputs outputs parameters props tables ecce-runs htdocs dataserver logs log
config siteconfig remoteserver documents desktop downloads library python
python3 daemon nobody wheel adm sudo staff admin administrator owner unknown
loaded submitted ready reviewed terminated unsuccessful conf tools directory
folder path security desktop state calc remote process command port address
services diagnose modal organizer gateway builder calced launcher viewer basistool pertable out in
machregister machbrowser none null true false yes the and for not with from error warning info debug
input output submit version generic ssh group public guest default host name
dummy workstation session state failed complete running killed created
mosquitto httpd apache www-data www src build windows program files programs
appdata roaming calculation calculations nwchem orca gaussian lammps gromacs
apache2 sed awk bash software waiting leases lock cache install before
credentials auth authz authn bug bugs info support completed finished stopped
connection denied refused permission timeout broker server segmentation fault
signal memory g16 g09 bsd gmx gmx_mpi pseudo application google microsoft
xtb crest vina mopac cp2k mlp quantumespresso espresso""".split())
KEEP_ROOTS = ["/usr", "/opt/ecce", "/etc", "/lib", "/lib64", "/bin", "/sbin",
              "/proc", "/sys", "/dev", "/run/systemd", "/var/log", "/var/lib",
              "/System", "/Library", "/Applications", "/snap", "/nix/store"]
KEEP_FILE = re.compile(r"(?i)(ecce[\w.-]*|submit__.*|slurm.*|[\w-]*\.log|"
                       r"\w+-\d{4}-\d\d-\d\d-\d+\.ips|mosquitto[\w.-]*|parseout|\.\w+)$")
NOT_TLD = "so py sh md pl cc ps in la am ac js mo pm st id is it".split()
NAME = r"[\w.+@%-]"


def _run(*command):
    try:
        return subprocess.run(command, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT,
                              stdin=subprocess.DEVNULL, timeout=30
                              ).stdout.decode("utf-8", "replace")
    except (OSError, subprocess.SubprocessError) as err:
        return "(%s: %s)\n" % (command[0], type(err).__name__)


def _lines(path):
    try:
        with open(path, encoding="utf-8", errors="replace") as handle:
            return [l.strip() for l in handle
                    if l.strip() and not l.lstrip().startswith("#")]
    except OSError:
        return []


def homes():
    found = [os.environ.get(n) for n in
             ("ECCE_REALUSERHOME", "HOME", "USERPROFILE")]
    found.append(os.path.expanduser("~"))
    found += [os.path.realpath(h) for h in found if h]
    return sorted({h.rstrip("/\\") for h in found if h and len(h) > 3},
                  key=len, reverse=True)


class Names:
    """Replaces the names this computer knows and what has the form of one."""

    def __init__(self):
        self.known = {}                 # lower-case word -> what it becomes
        self.phrases = {}               # the same for names with spaces
        self.homes = homes()
        root = os.environ.get("ECCE_HOME", "")
        self.keep = [k for k in KEEP_ROOTS] + [os.path.join(h, ".ECCE")
                                               for h in self.homes]
        if root:
            self.keep += [root, os.path.realpath(root)]
        self._users()
        self._hosts()
        self._calculations()

    def add(self, word, to):
        word = unicodedata.normalize("NFC", (word or "").strip().lower())
        if len(word) < (3 if to == "<name>" else 2) or word in COMMON or word.isdigit() or \
                word.startswith("<") or word.startswith("ecce"):
            return
        if re.fullmatch(r"[\w.+-]+", word):
            self.known.setdefault(word, to)
            if not word.isalnum() or word.encode("utf-8", "replace") == \
                    word.encode("ascii", "replace"):
                return
            self.phrases.setdefault(urllib.parse.quote(
                word, errors="replace").lower(), to)
        elif len(word) > 3:
            self.phrases.setdefault(word, to)

    def _users(self):
        for n in ("USER", "LOGNAME", "USERNAME", "ECCE_REALUSER",
                  "ECCE_SERVER_LOGIN"):
            self.add(os.environ.get(n), "<user>")
        try:
            self.add(getpass.getuser(), "<user>")
            import pwd
            full = pwd.getpwuid(os.getuid()).pw_gecos.split(",")[0]
            self.add(full, "<user>")
            for part in full.split():
                self.add(part, "<user>")
        except (ImportError, KeyError, OSError):
            pass
        for h in self.homes:
            self.add(re.split(r"[/\\]", h)[-1], "<user>")
        self.add(os.environ.get("USERDOMAIN"), "<domain>")

    def _host(self, name):
        name = (name or "").strip().lower()
        if re.match(r"127\.|0\.0\.0\.0|::", name):
            return          # which address a service listens on must show
        self.add(name, "<computer>")
        self.add(name.split(".")[0], "<computer>")

    def _hosts(self):
        for n in ("COMPUTERNAME", "HOSTNAME", "ECCE_REMOTE_SERVER"):
            self._host(re.sub(r"^\w+://|:\d+.*$", "", os.environ.get(n, "")))
        self._host(socket.gethostname())
        self._host(platform.node())
        root = os.environ.get("ECCE_HOME", "/opt/ecce")
        folders = [os.path.join(h, ".ECCE") for h in self.homes]
        for f in [os.path.join(root, "siteconfig", "Machines")] + \
                [os.path.join(d, "MyMachines") for d in folders]:
            for line in _lines(f):
                for word in line.split("\t")[:2]:
                    self._host(word)
        for d in folders:
            try:
                for f in os.listdir(d):
                    if f.startswith("CONFIG."):
                        self._host(f[7:])
            except OSError:
                pass
        for h in self.homes:
            for line in _lines(os.path.join(h, ".ssh", "config")):
                key, _, value = line.replace("=", " ").partition(" ")
                if key.lower() in ("host", "hostname"):
                    for word in value.split():
                        self._host(word.strip("*?!"))
                elif key.lower() == "user":
                    self.add(value, "<user>")
        for d in [os.path.join(root, "siteconfig", "RemoteServer")] + \
                [os.path.join(x, "RemoteServer") for x in folders]:
            for base, _, files in os.walk(d):
                for f in files:
                    if f.endswith((".pem", ".key")):
                        continue
                    text = "\n".join(_lines(os.path.join(base, f)))
                    for word in re.findall(
                            r"(?i)(?:://|host\w*\W+|server\w*\W+)([\w.-]+)",
                            text):
                        self._host(word)

    def _calculations(self):
        """Folder names of the calculations and projects stored here."""
        count = 0
        for h in self.homes:
            top = os.path.join(h, ".ECCE", "dataserver", "htdocs", "Ecce",
                               "users")
            for base, folders, _ in os.walk(top):
                folders[:] = [f for f in folders if not f.startswith(".")]
                for f in folders:
                    self.add(f, "<name>")
                count += len(folders)
                if count > 200000:
                    break

    # A path is anything from / or X:\ on; inside quotes blanks belong to it.
    PATH = re.compile(
        r"(?P<url>\bfile:)?(?P<q>[\"'])(?P<quoted>(?:/|~/|[A-Za-z]:[\\/])"
        r"[^\"'\n]*)(?P=q)|"
        # not inside a word, URL or <path>, but after host: -L and <dir>
        r"(?:(?<![\w.<>/~:-])|(?<=[^:/]:)(?=~?/(?!/))|(?<=-[LI])(?=/)|"
        r"(?<=>)(?<!<path>)(?<!<name>)(?<!<user>)(?<!<masked>)(?<!<computer>)"
        r"(?<!<address>))"
        r"(?P<bare>(?:(?:~[\w.-]*)?/|[A-Za-z]:[\\/]|\\\\)"
        # a blank belongs to it when a separator follows within three words
        r"(?:\\ | (?=[^\s\\/:\"'`<>|=,;()\[\]{}-][^\s\\/:\"'`<>|=]{0,60}"
        r"(?: [^\s\\/:\"'`<>|=-][^\s\\/:\"'`<>|=]{0,60}){0,2}[\\/](?=\S))|[^\s\"'`<>|;,()\[\]{}:=\\]|\\(?=\S))+)|"
        r"(?<=file:)(?P<file>//[^\s\"'<>]+)")

    def _keeps(self, path):
        if "/../" in path or "\\..\\" in path:
            return ""
        for top in self.keep + [os.environ.get("SystemRoot") or "C:\\Windows",
                                "C:\\Program Files", "C:\\Program Files (x86)"]:
            if path.lower() == top.lower() or \
                    path.lower().startswith((top + "/").lower()) or \
                    path.lower().startswith((top + "\\").lower()):
                if re.search(r"(?i)[/\\](home|users)[/\\]", path[len(top):]) \
                        and top in KEEP_ROOTS:
                    return ""
                return top
        return ""

    def _path(self, path, learn=False):
        if path in ("/", "~/"):
            return path
        for h in self.homes:
            if path.startswith("~/"):
                path = h + path[1:]
        top = self._keeps(path)
        inside = path.replace("\\", "/")
        data = re.search(r"/Ecce/users/|/ecce_[^/]*/jobs/", inside)
        if top and not data:
            for h in self.homes:
                if path.startswith(h):
                    return "~" + path[len(h):]
            return path
        # The sources in a stack trace: their names are the classes in it
        if learn and not re.search(r"(?i)\.(c|cc|cpp|cxx|h|hpp|m|mm|so[.\d]*|"
                                   r"dylib|dll|exe)$", path):
            for part in re.split(r"[/\\]+", path):
                part = re.sub(r"__\w{6}$", "", part).replace("%20", " ")
                if len(part) > 2 and not KEEP_FILE.match(part):
                    self.add(part, "<name>")
                    if " " in part:     # where the name ends is a guess
                        self.add(part.split(" ")[0], "<name>")
                    if re.search(r"\.\w{1,8}$", part):
                        self.add(part.rsplit(".", 1)[0], "<name>")
            if top == "" and os.path.isdir(path):
                self._runFolder(path)
        last = re.split(r"[/\\]", path)[-1]
        ending = "/" + last if KEEP_FILE.match(last) else ""
        return "<path>" + ending

    def _runFolder(self, path):
        try:
            files = os.listdir(path)
        except OSError:
            return
        if any(f.startswith(("submit__", "eccejob")) for f in files):
            for f in files:
                if not KEEP_FILE.match(f):
                    self.add(f, "<name>")
                    self.add(f.rsplit(".", 1)[0], "<name>")

    def _paths(self, text, learn=False):
        def one(m):
            if m.group("quoted"):
                return (m.group("url") or "") + m.group("q") + \
                    self._path(m.group("quoted"), learn) + m.group("q")
            return self._path(m.group("bare") or m.group("file"), learn)
        return self.PATH.sub(one, text)

    @staticmethod
    def _address(m):
        a = m.group(0)
        if a.startswith("127.") or a == "0.0.0.0":
            return a
        return "<address>" if all(int(p) < 256 for p in a.split(".")) else a

    @staticmethod
    def _address6(m):
        a = m.group(0)
        if a in ("::", "::1") or not ("::" in a or a.count(":") in (5, 7)):
            return a
        return "<address>"

    @staticmethod
    def _domain(m):
        a = m.group(0)
        if a.rsplit(".", 1)[1].lower() in NOT_TLD:
            return a
        return "<computer>"

    def _form(self, text):
        """What can be known for a name or an address by its form alone."""
        sub = re.sub
        # Projects of a computing centre: hpc2n2026-001, naiss2026-4-1057
        text = sub(r"(?<![A-Za-z0-9])[A-Za-z][A-Za-z0-9]{1,30}20\d\d(?:-\d+)+"
                   r"(?![A-Za-z0-9])", "<name>", text)
        text = sub(r"(?i)\b((?:account|project)[ \t]+)(?=[\w-]*[a-z])"
                   r"(?=[\w-]*\d)[\w.-]+", r"\1<name>", text)
        text = sub(r"\b(?:sbatch|srun|salloc|sacct|squeue|qsub)[ \t][^\n]*",
                   lambda m: sub(r"([ \t]-[AJNMPUWqpuw][ \t]*)[^\s<-]\S*",
                                 r"\1<name>", m.group(0)), text)
        text = sub(r"(?im)^([ \t]*title[ \t]+)\S.*", r"\1<name>", text)
        text = sub(r"(?m)^[\w.-]+(:[^:\s]*:\d+:\d+:)[^:\n]*(?=:)",
                   r"<user>\1<user>", text)
        text = sub(r"(?m)^((?:[A-Z][a-z]{2} [ \d]\d \d\d:\d\d:\d\d|\d{4}-\d\d-"
                   r"\d\dT[\d:.,+-]+Z?) )[\w.-]+(?= [\w.()/@-]+(?:\[\d+\])?:)",
                   r"\1<computer>", text)
        text = sub(r"(?i)\b((?:to host|resolve hostname)[ \t]+)[\w.-]+",
                   r"\1<computer>", text)
        text = sub(r"\b(DISPLAY=)(?!localhost)[\w.-]+(?=:\d)",
                   r"\1<computer>", text)
        text = sub(r"\bip(?:-\d{1,3}){4}\b", "<address>", text)
        text = sub(r"(?m)^([-dlcsbp][-rwxsStT]{9}[.+@]?\s+\d+\s+)(\S+)(\s+)"
                   r"(\S+)", lambda m: m.group(1) + " ".join(
                       w if w == "root" else "<user>"
                       for w in (m.group(2), m.group(4))), text)
        text = sub(r"\b((?:uid|gid|groups)=)[^\n]*",
                   lambda m: m.group(1) + sub(r"\([^)]*\)", "(<name>)",
                                              m.group(0)[len(m.group(1)):]),
                   text)
        text = sub(r"(?i)\b([a-z][a-z0-9+.-]{0,30}://)(?!localhost\b|127\.0\.0\.1\b|"
                   r"<)[^\s/\"'<>]+(?:/[^\s\"'<>]*)?", r"\1<computer>", text)
        text = sub(r"(?i)(/Ecce/users/)[^\s\"'<>]+", r"\1<name>", text)
        text = sub(r"(?<![\w.+%-])[\w.+%-]+@(?:<\w+>|[\w-]+(?:\.[\w-]+)*)",
                   "<user>@<computer>", text)
        text = sub(r"(?<![\w.+-])[\w.+-]+__[A-Za-z0-9]{6}\b",
                   lambda m: m.group(0) if m.group(0).startswith("submit__")
                   else "<name>", text)
        text = sub(r"(?im)(--?(?:account|partition|job-name|mail-user|user|"
                   r"reservation|workdir|chdir|project)(?:=|[ \t]+))"
                   r"(?:\"[^\"\n]*\"|\S+)", r"\1<name>", text)
        text = sub(r"(?m)^(#(?:SBATCH|PBS|BSUB|\$)[ \t]+-[AJNMPUWq][ \t]*)\S+",
                   r"\1<name>", text)
        text = sub(r"(?i)\b((?:user(?:[ _-]?name)?|login|account|owner|"
                   r"project|calculation|calc|job[ _-]?name|title|molecule|"
                   r"host(?:[ _-]?name)?|machine|server|realm)"
                   r"[\"']?[ \t]*(?:=|:(?!:))[ \t]*)"
                   r"(?:\"[^\"\n]*\"|'[^'\n]*'|(?!<|localhost\b|127\.|"
                   r"(?:not|is|no|none|running|stopped|failed|unknown|error|"
                   r"cannot|could)\b)[^\s,;]+)",
                   r"\1<name>", text)
        text = sub(r"(?i)\b((?:user|calculation|project|login)[ \t]+)"
                   r"(?:\"[^\"\n]*\"|'[^'\n]*')", r"\1<name>", text)
        text = sub(r"(?i)\b((?:for|invalid|as) user[ \t]+)(?!<)\S+",
                   r"\1<user>", text)
        text = sub(r"(?i)\b(?:[0-9a-f]{2}[:-]){5}[0-9a-f]{2}\b", "<address>",
                   text)
        text = sub(r"(?<![\w:.])(?:[0-9A-Fa-f]{0,4}:){2,7}[0-9A-Fa-f]{0,4}"
                   r"(?![\w:])", self._address6, text)
        text = sub(r"(?<![\w.])\d{1,3}(?:\.\d{1,3}){3}(?![\w]|\.\d)",
                   self._address, text)
        return sub(r"(?<![\w.<-])(?:[A-Za-z0-9][\w-]*\.)+(?:[a-z]{2}|com|org|"
                   r"net|edu|gov|info|cloud|local|lan|internal|home|intra)"
                   r"(?![\w-]|\.\w)", self._domain, text)

    def _words(self, text):
        low = text.lower()
        for phrase in sorted(self.phrases, key=len, reverse=True):
            for form in (phrase, phrase.replace(" ", "%20"),
                         phrase.replace(" ", "_")):
                if form not in low:     # thousands of names, few in here
                    continue
                text = re.sub(r"(?i)(?<!\w)" + re.escape(form) + r"(?!\w)",
                              lambda m: self.phrases[phrase], text)

        def one(word):
            # The longest known run of its parts: ecce_name-2, name.out
            parts = re.split(r"([._+-]+)", word)
            if len(parts) > 60:
                return self.known.get(word.lower(), word)
            out, at = [], 0
            while at < len(parts):
                for end in range(len(parts), at, -1):
                    to = self.known.get("".join(parts[at:end]).lower())
                    if to:
                        out.append(to)
                        at = end
                        break
                else:
                    out.append(parts[at])
                    at += 1
            return "".join(out)
        # <user>, <path> and the like stay as they are
        return re.sub(r"<\w+>|[\w][\w.+-]*",
                      lambda m: m.group(0) if m.group(0)[0] == "<"
                      else one(m.group(0)), text)

    def learn(self, text):
        self._paths(text, True)
        # zoe.smith@... gives away what "Zoe Smith" is elsewhere
        for user in re.findall(r"(?<![\w.+-])([\w.+-]+)@[\w-]+\.\w", text):
            for part in [user] + re.split(r"[._+-]", user):
                if len(part) > 2:
                    self.add(part, "<user>")

    def mask(self, text):
        return self._words(self._form(self._paths(text)))


def clean(paths):
    """Replaces every file by its masked version; a folder's files get masked
    names too. All files are read first: a name one of them gives away as part
    of a path is a bare word in another."""
    names, files = Names(), []
    for path in paths:
        if os.path.isdir(path):
            for base, _, found in os.walk(path):
                files += [os.path.join(base, f) for f in sorted(found)]
        else:
            files.append(path)
    for f in files:
        if os.path.islink(f) or not os.path.isfile(f):
            os.remove(f)        # a link leads out of the report, a pipe waits
            continue
        data = maskSecrets(_read(f))
        text = data.decode("utf-8", "replace").replace("\r\n", "\n")
        text = unicodedata.normalize("NFC", text)
        names.learn(text)
        _replace(f, text)
    for f in filter(os.path.exists, files):
        with open(f, encoding="utf-8", newline="") as handle:
            text = names.mask(handle.read())
        _replace(f, text)
    for path in paths:
        if os.path.isdir(path):
            _rename(path, names)


def _read(path, most=16 << 20):
    """The end of a file as UTF-8. Text of Windows has a zero after each
    letter, which would hide every word from the rules."""
    with open(path, "rb") as handle:
        size = handle.seek(0, 2)
        handle.seek(max(0, size - most))
        data = handle.read()
    if size > most:
        data = b"(only the end of %d bytes)\n" % size + \
            data.partition(b"\n")[2]
    if data[:2] in (b"\xff\xfe", b"\xfe\xff"):
        return data.decode("utf-16", "replace").encode("utf-8", "replace")
    return data.replace(b"\0", b"")


def _replace(path, text):
    # A new file: a program that still writes to the old one no longer
    # reaches the report, and a read-only one can be replaced.
    new = path + ".masked"
    try:
        with open(new, "w", encoding="utf-8", newline="") as handle:
            handle.write(text)
        os.replace(new, path)
    except OSError:
        if os.path.exists(new):
            os.remove(new)
        raise


def _rename(top, names):
    for base, folders, files in os.walk(top, topdown=False):
        for f in files + folders:
            to = names._words(names._form(f)).replace("<", "").replace(">", "")
            if to == f:
                continue
            stem, n = to, 1
            while os.path.exists(os.path.join(base, to)):
                n += 1
                to = "%d-%s" % (n, stem)
            os.rename(os.path.join(base, f), os.path.join(base, to))


# ---------------------------------------------------------------- Windows
def _registry(path, name):
    import winreg
    try:
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, path) as key:
            return str(winreg.QueryValueEx(key, name)[0])
    except OSError:
        return ""


def _tail(path, lines=200):
    try:
        with open(path, "rb") as handle:
            size = handle.seek(0, 2)
            handle.seek(max(0, size - 262144))
            data = handle.read()
    except OSError as err:
        return "(cannot be read: %s)" % err.strerror
    if size > 262144:       # never from the middle of a line
        data = data.partition(b"\n")[2]
    return "\n".join(data.decode("utf-8", "replace").splitlines()[-lines:])


def windowsReport():
    root = os.environ.get("ECCE_HOME") or \
        os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    out = ["ECCE diagnostics", time.strftime("Collected %Y-%m-%dT%H:%M:%S")]

    def say(title, text):
        out.append("\n===== %s =====\n%s" % (title, text.strip()))
    say("System", "%s\n%s\nPython %s" % (
        platform.platform(), platform.machine(), sys.version.split()[0]))
    version = [l for f in ("data/client/config/Version", "VERSION")
               for l in _lines(os.path.join(root, *f.split("/")))]
    say("ECCE", "\n".join(version[:5]) or "version file missing")
    programs = [f for f in ("organizer.exe", "gateway.exe", "mosquitto.exe")
                if not os.path.exists(os.path.join(root, "bin", f)) and
                not shutil.which(f)]
    out.append("programs not found: %s" % (", ".join(programs) or "none"))
    policy = _registry(r"SYSTEM\CurrentControlSet\Control\CI\Policy",
                       "VerifiedAndReputablePolicyState")
    # On, it stops unsigned programs from starting (#933)
    say("Smart App Control", {"0": "off", "1": "on", "2": "evaluation"}.get(
        policy, "not present"))
    display = r"SYSTEM\CurrentControlSet\Control\Class" \
        r"\{4d36e968-e325-11ce-bfc1-08002be10318}\%04d"
    say("Graphics", "\n".join(
        "%s, driver %s" % (_registry(display % i, "DriverDesc"),
                           _registry(display % i, "DriverVersion"))
        for i in range(4) if _registry(display % i, "DriverDesc")) or
        "no adapter found")
    # Only settings whose value says how ECCE runs, never the environment
    say("ECCE settings", "\n".join(
        "%s=%s" % (n, os.environ[n]) for n in (
            "ECCE_SOFTWARE_GL", "ECCE_BROKER", "ECCE_GATEWAY_WINDOW",
            "LIBGL_ALWAYS_SOFTWARE") if n in os.environ) or "none")
    say("Services", "\n".join(
        l for l in _run("tasklist", "/fo", "csv", "/nh").splitlines()
        if re.match(r'(?i)"(ecce|organizer|gateway|mosquitto|httpd)', l)) or
        "no ECCE program, data server or Mosquitto is running")
    events = re.split(r"(?m)^(?=Event\[)", _run(
        "wevtutil", "qe", "Application", "/q:*[System[(EventID=1000)]]",
        "/c:200", "/rd:true", "/f:text"))
    say("Crashes", "\n".join([e for e in events if "ecce" in e.lower()][:10])
        or "none of ECCE's programs among the last 200 application errors")
    seen = set()
    for h in homes():
        for base, folders, files in os.walk(os.path.join(h, ".ECCE")):
            folders[:] = [f for f in folders if f not in ("htdocs",)]
            for f in sorted(files):
                low, path = f.lower(), os.path.join(base, f)
                if (low.endswith(".log") or low == "error_log") and \
                        not re.search("auth|login|passw|access", low) and \
                        os.path.realpath(path) not in seen:
                    seen.add(os.path.realpath(path))
                    say("End of " + f, _tail(path))
    return "\n".join(out) + "\n"


def main(arguments):
    if hasattr(sys.stdout, "reconfigure"):      # a folder's name may not fit
        sys.stdout.reconfigure(errors="replace")
    if arguments[:1] == ["--secrets"]:
        sys.stdout.buffer.write(maskSecrets(sys.stdin.buffer.read()))
        return 0
    if arguments[:1] == ["--clean"]:
        try:
            clean(arguments[1:])
        except Exception as err:        # whatever it is: no unmasked report
            print("ecce_report: cannot mask (%s)" % type(err).__name__,
                  file=sys.stderr)
            return 1
        return 0
    if os.name != "nt" or arguments[:1] in (["-h"], ["--help"]):
        print("Usage: ecce-diagnose [-o directory]\n\nWrites one text file "
              "for a problem report. It sends nothing.")
        return 0 if arguments[:1] in (["-h"], ["--help"]) else 2
    folder = arguments[1] if arguments[:1] == ["-o"] and arguments[1:] \
        else os.path.join(os.path.expanduser("~"), "Desktop")
    if not os.path.isdir(folder) and arguments[:1] != ["-o"]:
        folder = os.path.expanduser("~")
    os.makedirs(folder, exist_ok=True)
    path = os.path.join(folder, time.strftime(
        "ecce-diagnostics-%Y%m%d-%H%M%S.txt"))
    names = Names()
    text = maskSecrets(windowsReport().encode("utf-8", "replace")
                       ).decode("utf-8", "replace")
    names.learn(text)
    _replace(path, names.mask(text))
    print("Wrote %s\nNothing was sent. Read the file before you attach it to "
          "a public page:\npasswords, names and addresses are masked, but no "
          "program finds them all." % path)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
