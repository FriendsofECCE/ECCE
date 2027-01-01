#!/usr/bin/env python3
"""Fingerprints of the example copies earlier releases made.

    tools/examples/earlier_copies.py         write data/client/examples/earlier-copies.txt
    tools/examples/earlier_copies.py --dir STORED/CALC IDENTITY
                                             print one stored calculation's line

A top-up replaces a user's copy of an example only while it is untouched.
A copy made since this file exists records its own fingerprint; an older
one is compared with the fingerprints of every stored calculation the
release tags v9.4.0 and later shipped (stored copies began in 9.4.0).

The fingerprint is StoredCalcCopy::fingerprint's over the copy, taken here
from the shipped tree: the example's identity ("<set>/<example folders>/
<calc>", its place below data/client/examples), the top properties of the
sidecar except ECCE's own bookkeeping and empty ones, per file its path
and zlib CRC-32:size (a file X.gz as X, unpacked), and the user's
properties of every file and folder below, annotations included.  A tree
with a hidden file has none (its copy is kept).  Line format:
"<calc> <identity, files and properties> <annotation>"; keep the rules in
step with StoredCalcCopy.C (tests: example_copy checks one copy against
--dir).
"""
import gzip
import os
import re
import subprocess
import sys
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
ECCE = "http://www.emsl.pnl.gov/ecce:"
TASKINDEX = "http://purl.org/dc/terms/:taskIndex"
# kSkip and the own list of notTheUsers in StoredCalcCopy.C
SKIP = {"owner", "creationdate", "createdWith", "currentVersion", "startdate",
        "completiondate", "job_path", "job_jobid", "job_clienthost",
        "job_clientid", "launch_user", "launch_machine", "launch_remoteShell",
        "launch_rundir", "launch_account", "launch_profile", "launch_allocleft",
        "launch_gpus", "launch_gputype", "version"}
OWN = {"exampleStamp", "exampleFingerprint", "exampleKept", "exampleUnfinished",
       "annotation", "reviewed", "reviewedDate", "submitdate", "progress",
       "hasProperties", "recipe.key", "recipe.thermo", "thumbnail",
       "thumbnailDocument"}


def fnv(text):
    h = 1469598103934665603
    for c in text.encode("utf-8", "surrogateescape"):
        h = ((h ^ c) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return "%x" % h


def unesc(s):
    out, i = [], 0
    while i < len(s):
        if s[i] == "\\" and i + 1 < len(s):
            i += 1
            out.append({"n": "\n", "r": "\r", "t": "\t"}.get(s[i], s[i]))
        else:
            out.append(s[i])
        i += 1
    return "".join(out)


def notTheUsers(name):
    if name == TASKINDEX or ":" not in name or name.startswith("DAV:"):
        return True
    if not name.startswith(ECCE):
        return name.endswith(":hasConfigurations") and len(name) > 18
    tail = name[len(ECCE):]
    return tail in SKIP or tail in OWN


def sidecar(entries, read, rel):
    """{resource: [(name, value)]} of the .ecce-meta in rel."""
    recs = {}
    for name, isdir, h in entries(rel):
        if name == ".ecce-meta" and not isdir:
            for raw in read(h).decode("utf-8", "surrogateescape").split("\n"):
                f = raw.split("\t", 3)
                if len(f) == 4:
                    recs.setdefault(unesc(f[0]), []).append((unesc(f[1]), unesc(f[3])))
    return recs


def usersProps(pairs):
    return sorted(set("%s\t%s" % (n, v) for n, v in pairs
                      if v and (not notTheUsers(n) or n == ECCE + "annotation")))


def fingerprint(entries, read, identity):
    """entries(rel) -> [(name, isDir, handle)]; read(handle) -> bytes.
    None if the tree holds a hidden file."""
    lines, text = ["i\t" + identity], ""
    for name, value in sidecar(entries, read, "").get(".", []):
        if name == ECCE + "annotation":
            text = value
        if value and not notTheUsers(name):
            lines.append("m\t%s\t%s" % (name, value))

    def walk(rel):
        recs = sidecar(entries, read, rel)
        for name, isdir, h in entries(rel):
            if name.startswith(".ecce-meta"):
                continue
            if name.startswith("."):
                return False
            if isdir:
                sub = rel + name + "/"
                for p in usersProps(sidecar(entries, read, sub).get(".", [])):
                    lines.append("p\t%s\t%s" % (sub, p))
                if not walk(sub):
                    return False
                continue
            data = read(h)
            if name.endswith(".gz"):
                name = name[:-3]
                data = gzip.decompress(data)
            # the rendered picture (StoredCalcCopy.C thumbnail())
            if name == "Thumbnail.jpeg" and rel in ("", "Parameters/"):
                continue
            lines.append("f\t%s%s\t%x:%d" % (rel, name,
                                               zlib.crc32(data) & 0xFFFFFFFF, len(data)))
            for p in usersProps(recs.get(name, [])):
                lines.append("p\t%s%s\t%s" % (rel, name, p))
        return True
    if not walk(""):
        return None
    lines.sort()
    return fnv("".join(l + "\n" for l in lines)) + " " + fnv(text)


def dirLine(path, identity):
    path = os.path.normpath(path)

    def entries(rel):
        d = os.path.join(path, rel)
        return [(n, os.path.isdir(os.path.join(d, n)), os.path.join(d, n))
                for n in sorted(os.listdir(d))]

    def read(p):
        with open(p, "rb") as h:
            return h.read()
    fp = fingerprint(entries, read, identity)
    return None if fp is None else os.path.basename(path) + " " + fp


class Git:
    def __init__(self):
        self.cat = subprocess.Popen(["git", "-C", ROOT, "cat-file", "--batch"],
                                    stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        self.trees = {}

    def read(self, sha):
        self.cat.stdin.write((sha + "\n").encode())
        self.cat.stdin.flush()
        head = self.cat.stdout.readline().split()
        data = self.cat.stdout.read(int(head[2]))
        self.cat.stdout.read(1)
        return data

    def tree(self, sha):
        if sha not in self.trees:
            data, out, i = self.read(sha), [], 0
            while i < len(data):
                sp = data.index(b" ", i)
                nul = data.index(b"\0", sp)
                mode = data[i:sp]
                out.append((data[sp + 1:nul].decode(), mode == b"40000",
                            data[nul + 1:nul + 21].hex()))
                i = nul + 21
            self.trees[sha] = sorted(out)
        return self.trees[sha]


def tags():
    out = subprocess.run(["git", "-C", ROOT, "tag", "--list", "v*"],
                         stdout=subprocess.PIPE, check=True).stdout.decode().split()
    keep = []
    for t in out:
        m = re.match(r"v(\d+)\.(\d+)\.", t)
        if m and (int(m.group(1)), int(m.group(2))) >= (9, 4):
            keep.append(t)
    return keep


def main():
    if len(sys.argv) == 4 and sys.argv[1] == "--dir":
        line = dirLine(sys.argv[2], sys.argv[3])
        print(line or "(a hidden file)")
        return 0 if line else 1
    git = Git()
    seen, lines = set(), set()
    for tag in tags():
        top = subprocess.run(["git", "-C", ROOT, "rev-parse",
                              tag + "^{tree}"], stdout=subprocess.PIPE,
                             check=True).stdout.decode().strip()
        stack = [(top, "")]
        for part in ("data", "client", "examples"):
            found = [s for n, d, s in git.tree(stack[0][0]) if n == part and d]
            stack = [(found[0], "")] if found else []
            if not stack:
                break
        while stack:
            sha, path = stack.pop()
            for n, d, s in git.tree(sha):
                if not d:
                    continue
                if n == "stored":
                    for calc, cd, cs in git.tree(s):
                        identity = path + "/" + calc
                        if cd and (cs, identity) not in seen:
                            seen.add((cs, identity))

                            def entries(rel, cs=cs):
                                t = cs
                                for p in [p for p in rel.split("/") if p]:
                                    t = [x for x in git.tree(t) if x[0] == p][0][2]
                                return git.tree(t)
                            fp = fingerprint(entries, git.read, identity)
                            if fp is not None:
                                lines.add(calc + " " + fp)
                else:
                    stack.append((s, path + "/" + n if path else n))
    out = os.path.join(ROOT, "data", "client", "examples", "earlier-copies.txt")
    with open(out, "w") as h:
        h.write("# <calc> <fingerprint>: example copies of ECCE 9.4.0 to the last tag;"
                " tools/examples/earlier_copies.py\n")
        for l in sorted(lines):
            h.write(l + "\n")
    print("%d stored calculations, %d lines in %s" % (len(seen), len(lines), out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
