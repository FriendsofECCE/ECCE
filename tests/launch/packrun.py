"""Shared steps of the launch tests that run a code pack's real program: the
pack installed from the tree, an input written by the pack's ai.<code> (as the
Calculation Editor does), a calculation created and run on `localhost`
through Launch, and the stored properties read back."""

import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))

from harness import say  # noqa: E402

failures = []


def check(ok, what):
    say("  %s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
    return ok


def packDirs(state, pack):
    """ECCE_PACK_DIRS with the pack in it: the CTest fixture's, else our own."""
    have = os.environ.get("ECCE_PACK_DIRS", "")
    if any(os.path.isdir(os.path.join(d, pack)) for d in have.split(os.pathsep) if d):
        return have
    out = os.path.join(state, "packzip")
    dest = os.path.join(state, "packs")
    shutil.rmtree(out, ignore_errors=True)
    shutil.rmtree(dest, ignore_errors=True)
    subprocess.run([sys.executable, os.path.join(REPO, "tools", "packs", "build_pack.py"),
                    os.path.join(REPO, "packs", pack, "pack.txt"), out], check=True, stdout=subprocess.DEVNULL)
    env = {k: v for k, v in os.environ.items() if not k.startswith("ECCE_PACK")}
    env.update(ECCE_PACK_DIRS=dest, ECCE_HOME=REPO, ECCE_PACK_NO_NETWORK="1",
               ECCE_REALUSERHOME=os.path.join(state, "packhome"))
    os.makedirs(dest)
    for z in sorted(os.listdir(out)):
        if z.endswith(".zip"):
            subprocess.run([sys.executable, os.path.join(REPO, "scripts", "ecce-pack"), "install",
                            os.path.join(out, z)], env=env, check=True, stdout=subprocess.DEVNULL)
    return dest


def makeDeck(work, pack, code, name, params, atoms, lattice=None, basis=True):
    """The pack's ai.<code> writes the input from .param and .frag (and .basis)."""
    folder = os.path.join(work, name)
    os.makedirs(folder)
    with open(os.path.join(folder, "c.param"), "w") as f:
        f.write("title: %s\n" % name + "".join("%s: %s\n" % kv for kv in params.items()))
    cell = ("lattice_vectors:\n" + "".join(" ".join(row) + "\n" for row in lattice)) if lattice else ""
    with open(os.path.join(folder, "c.frag"), "w") as f:
        f.write("title: %s\n%snum_atoms: %d\natom_info: symbol cart\natom_list:\n%s"
                % (name, cell, atoms.count("\n"), atoms))
    flags = ["-p", "-f"]
    if basis:
        open(os.path.join(folder, "c.basis"), "w").close()
        flags.append("-b")
    deck = os.path.join(folder, "c.in")
    shutil.copy(os.path.join(REPO, "packs", pack, "parsers", code + ".tpl"), deck)
    done = subprocess.run([sys.executable, os.path.join(REPO, "packs", pack, "parsers", "ai." + code)]
                          + flags + ["-n", "c", "-t", "c.in"], cwd=folder, universal_newlines=True,
                          env=dict(os.environ, PYTHONPATH=os.path.join(REPO, "scripts", "parsers")),
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    check(done.returncode == 0, "%s: ai.%s wrote the input" % (name, code)) or say(done.stdout)
    xyz = os.path.join(folder, name + ".xyz")
    with open(xyz, "w") as f:
        comment = name
        if lattice:
            comment = 'Lattice="%s" Properties=species:S:1:pos:R:3' % " ".join(v for row in lattice for v in row)
        f.write("%d\n%s\n%s" % (atoms.count("\n"), comment, atoms))
    return deck, xyz


def calcDir(url):
    path = url.rstrip("/")
    return path[len("file://"):] if path.startswith("file://") else path


def numbers(calc, key):
    with open(os.path.join(calc, "Props", key), errors="replace") as handle:
        body = handle.read().split(">", 1)[-1]
    return [float(v) for v in re.findall(r"[-+]?\d+\.\d+(?:[eE][-+]?\d+)?", body)]


def run(s, name, resourceType, code, deck, deckName, outName, xyz, rundir, seconds=900):
    """Create, launch and wait for "completed"; (calc folder, url, output text) or None."""
    url, out = s.create(name, resourceType, deck, deckName, rundir,
                        extra=("procs=1", "code=" + code, "xyz=" + xyz))
    if not check(url is not None, "%s created" % name):
        say(out)
        return None
    rc, out = s.launch(url)
    say("\n".join("  | " + l for l in out.strip().splitlines()[-6:]))
    if not check(rc == 0, "%s: Launch ran to the end" % name):
        return None
    state = s.waitState(url, seconds=seconds)
    if not check(state == "completed", "%s reached completed (last: %s)" % (name, state)):
        rc, why = s.driver("reason", url)
        say(why)
        for d, _, files in os.walk(rundir):
            for f in files:
                if f.endswith(("out", ".log", ".err")) or f.startswith("submit"):
                    say("---- %s\n%s" % (os.path.join(d, f),
                                         open(os.path.join(d, f), errors="replace").read()[-3000:]))
        return None
    calc = calcDir(url)
    output = os.path.join(calc, "Outputs", outName)
    if not check(os.path.exists(output), "%s: the output was stored as Outputs/%s" % (name, outName)):
        return None
    with open(output, errors="replace") as f:
        return calc, url, f.read()


def finish(s):
    left = s.stop()
    if left:
        say("  processes left: %s" % left)
    if failures:
        say("FAILED: %d check(s): %s" % (len(failures), "; ".join(failures)))
        return 1
    say("PASS")
    return 0
