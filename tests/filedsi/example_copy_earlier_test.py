#!/usr/bin/env python3
"""Copies an earlier release made of its examples are in
data/client/examples/earlier-copies.txt, so a top-up knows them as
untouched although the shipped examples changed since.

    tests/filedsi/example_copy_earlier_test.py EXAMPLECOPYTEST [TAG]

The stored calculations of TAG (default v9.7.4) are taken from git and
copied with StoredCalcCopy, the way that release copied them; each copy's
fingerprint must be in the list.  Exit 77 (skip) without git or the tag.
"""
import os
import shutil
import subprocess
import sys
import tarfile
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def main():
    if len(sys.argv) < 2:
        return 2
    tag = sys.argv[2] if len(sys.argv) > 2 else "v9.7.4"
    work = tempfile.mkdtemp(prefix="ecce-earlier-")
    try:
        try:
            tar = os.path.join(work, "old.tar")
            with open(tar, "wb") as h:
                subprocess.run(["git", "-C", ROOT, "archive", tag, "data/client/examples"],
                               stdout=h, stderr=subprocess.DEVNULL, check=True)
        except (OSError, subprocess.CalledProcessError):
            print("SKIP: no git or no tag %s" % tag)
            return 77
        with tarfile.open(tar) as t:
            t.extractall(os.path.join(work, "old"))
        olds = os.path.join(work, "calcs")
        os.makedirs(olds)
        n = 0
        for top, dirs, _ in os.walk(os.path.join(work, "old")):
            if os.path.basename(top) != "stored":
                continue
            for calc in dirs:
                if not os.path.exists(os.path.join(olds, calc)):
                    shutil.copytree(os.path.join(top, calc), os.path.join(olds, calc))
                    n += 1
            dirs[:] = []
        print("%d stored calculations of %s" % (n, tag))
        env = dict(os.environ, EXAMPLE_COPY_EARLIER=olds, ECCE_HOME=ROOT)
        return subprocess.run([sys.argv[1], os.path.join(ROOT, "data", "client", "examples"),
                               os.path.join(work, "run")], env=env).returncode
    finally:
        shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
