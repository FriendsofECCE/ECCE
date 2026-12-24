#!/usr/bin/env python3
"""The stored calculation of a class example, from results that are already there.

    tools/examples/make_launched_example.py --build BUILD EXAMPLE [--keep]

EXAMPLE is a folder with launch.json (packs/LAMMPS/examples/hydrogen-burning is
one). The calculation is created with the example's settings in an ECCE home of
its own and launched as any other; a stand-in for the program copies the stored
results into the run folder, and the job monitor parses them. The simulation
is not run. The finished calculation goes to <set>/<example>/stored/ in the
pack's examples (without "pack": in data/client/examples), and the pack's
pack.txt and file list are brought up to date.

launch.json: pack, set, example, calculation; code, resource, deck, deck_name,
structure (xyz), theory, runtype, settings (lines as in SetupParams), annotation;
results (files the program would write), output (the one ECCE reads first),
properties (which must be there in the end); optional: procs, program (the name
it is registered by, if not the code), bundled (a program ECCE brings itself).
"""
import argparse
import getpass
import json
import os
import pwd
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
for _p in ("tests/apps", "tests/launch", "tools/packs", "tools/examples"):
    sys.path.insert(0, str(REPO / _p))

# Who ran it and where: replaced in the calculation's own sidecar.
HOSTS = ("job_clienthost", "launch_machine")
PEOPLE = ("owner", "launch_user")
EMPTY = ("launch_account", "launch_rundir", "launch_scratchdir", "job_clientid", "job_jobid")


def readSpec(folder):
    spec = json.loads((folder / "launch.json").read_text())
    for name in [spec["deck"], spec["structure"]] + spec["results"]:
        if not (folder / name).is_file():
            raise SystemExit("%s: no %s" % (folder, name))
    if spec["output"] not in [Path(n).name for n in spec["results"]]:
        raise SystemExit("%s: the output is not among the results" % folder)
    for line in spec["settings"]:
        if line.count("|") != 5:
            raise SystemExit("not a setting: " + line)
    return spec


def standIn(path, files):
    """The program: puts its results where it is run. The pause lets the monitor
    see them while the job is still there."""
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("#!/bin/sh\ncp %s . || exit 1\nsleep 3\n" % " ".join(shlex.quote(str(f)) for f in files))
    path.chmod(0o755)
    return path


def secrets():
    """Words of this computer that must not be stored."""
    user, host = getpass.getuser(), os.uname().nodename
    names = {user, host, host.split(".")[0]} | set(pwd.getpwuid(os.getuid()).pw_gecos.split(",")[0].split())
    return {n for n in names if len(n) > 2 and n != "localhost"}


def words(names):
    return re.compile(r"(?<![A-Za-z0-9])(%s)(?![A-Za-z0-9])" % "|".join(map(re.escape, sorted(names))))


def neutral(calc, state, names):
    """Take paths, host and user out of the sidecars and the run log."""
    import preparse
    user = getpass.getuser()
    for path in sorted(calc.rglob("*")):
        log = path.name.endswith(".ecce_run_log")
        if path.name != ".ecce-meta" and not log:
            continue
        rundir, ecce = ("&lt;rundir&gt;", "&lt;ecce&gt;") if log else ("<rundir>", "<ecce>")
        lines = []
        for line in path.read_text(errors="surrogateescape").split("\n"):
            f = line.split("\t")
            key = f[1].rsplit(":", 1)[-1] if len(f) > 2 and not log else ""
            if key in HOSTS + PEOPLE + EMPTY:
                f[3 if len(f) > 3 else 2] = "localhost" if key in HOSTS else "ecce" if key in PEOPLE else ""
                line = "\t".join(f)
            line = re.sub(re.escape(str(state)) + r"/(run|localdata|tmp)\b[^\s\"'<>&]*", rundir, line)
            line = re.sub(re.escape(str(state)) + r"[^\s\"'<>&]*|" + re.escape(str(REPO)) + r"\b", ecce, line)
            lines.append(line)
        path.write_text("\n".join(lines), errors="surrogateescape")
    #  The job script writes where the program is into the output.
    for path in (calc / "Outputs").glob("*"):
        data = path.read_bytes() if path.is_file() else b""
        clean = re.sub(rb"(?m)^(Using \S+ path: )/.*$", rb"\1<ecce>", data)
        if clean != data:
            path.write_bytes(clean)
    preparse.neutralPaths(str(calc))
    for path in calc.rglob("*"):
        if path.name == ".ecce-meta" or path.name.endswith(".ecce_run_log"):
            text = path.read_text(errors="surrogateescape")
            path.write_text(words(names).sub(lambda m: "ecce" if m.group() == user else "localhost", text),
                            errors="surrogateescape")


def leaks(folder, names):
    """Files with a word or path of this computer, results.h5 too."""
    bad = re.compile(b"/home/|/Users/|" + re.escape(str(REPO)).encode() + b"|" + words(names).pattern.encode())
    found = set()
    for p in folder.rglob("*"):
        data = p.read_bytes() if p.is_file() else b""
        m = bad.search(data)
        if m:
            near = data[max(0, m.start() - 80):m.end() + 100].decode(errors="replace")
            found.add("%s: %s, in: %r" % (p.relative_to(folder), m.group().decode(errors="replace"), near))
    return sorted(found)


def target(spec):
    base = REPO / "packs" / spec["pack"] / "examples" if spec.get("pack") else REPO / "data/client/examples"
    return base / spec["set"] / spec["example"]


def place(calc, output, dst, name):
    """DST with the output and stored/, in the form of the shipped examples."""
    import preparse
    shutil.rmtree(str(dst), ignore_errors=True)
    shutil.copytree(str(calc), str(dst / "stored" / name), ignore=shutil.ignore_patterns("*.lock"))
    out = dst / (name + output.suffix)
    shutil.copyfile(str(output), str(out))
    (dst / "stored/stamp").write_text(preparse.stamp(str(out)) + "\n")


def nameInPack(spec, root=REPO):
    """`examples <set>` in pack.txt, and the file list of the pack's test."""
    import build_pack
    text = root / "packs" / spec["pack"] / "pack.txt"
    lines = text.read_text().splitlines()
    at = next((i for i, l in enumerate(lines) if l.split()[:1] == ["examples"]), None)
    if at is None:
        lines.append("examples " + spec["set"])
    elif spec["set"] not in lines[at].split():
        lines[at] += " " + spec["set"]
    text.write_text("\n".join(lines) + "\n")
    files = build_pack.collect(build_pack.read_spec(text))[0]
    listed = root / "tests/packs/expected" / (spec["pack"] + ".files")
    if listed.exists():
        listed.write_text("\n".join(sorted(list(files) + ["manifest.json"])) + "\n")
    return files


def launch(build, folder, spec, keep, prepare=None):
    """Create, launch, follow to the end; the cleaned copy goes to its place."""
    import harness
    import build_pack
    harness.prerequisites(build, ())
    results = [folder / n for n in spec["results"]]
    output = next(p for p in results if p.name == spec["output"])
    program = spec.get("program", spec["code"])
    tag = "example-" + spec["calculation"]
    fake = Path(tempfile.mkdtemp(prefix="stand-in-", dir=str(build)))
    s = None
    try:
        exe = standIn(fake / program, results)
        #  Files the job script wants on the machine before it starts: nothing
        #  is calculated here, so empty ones do.
        for variable, names in spec.get("placeholders", {}).items():
            (fake / variable).mkdir()
            for name in names:
                (fake / variable / name).touch()
            os.environ[variable] = str(fake / variable)
        s = harness.Session(str(build), tag, {program: str(exe)}, local=True, keep=keep)
        state = Path(s.state)
        if spec.get("bundled"):
            harness.link(str(exe), os.path.join(s.home, "bin", spec["bundled"]))
        # Beside the program in an install; its analysis is part of the results.
        tool = build / "mdanalysis"
        if tool.exists():
            harness.link(str(tool), os.path.join(s.home, "bin", tool.name))
        if spec.get("pack"):
            build_pack.unpacked(state / "packs", [spec["pack"]] if spec["pack"] not in build_pack.preinstalled() else [])
            os.environ["ECCE_PACK_DIRS"] = str(state / "packs")
        if prepare:
            prepare(s)
        run, gui = state / "run", state / "settings"
        run.mkdir(exist_ok=True)
        gui.write_text("\n".join(spec["settings"]) + "\n")
        if not s.services(True):
            raise SystemExit("services did not come up")
        url, text = s.create(spec["calculation"], spec["resource"], str(folder / spec["deck"]), spec["deck_name"], str(run),
                             extra=("procs=%d" % spec.get("procs", 1), "code=" + spec["code"], "xyz=" + str(folder / spec["structure"]),
                                    "theory=" + spec["theory"], "runtype=" + spec["runtype"], "gui=" + str(gui),
                                    "annotation=" + spec["annotation"]))
        if url is None:
            raise SystemExit("not created:\n" + text)
        rc, text = s.launch(url)
        last = s.waitState(url, seconds=600) if rc == 0 else "not launched"
        if last != "completed":
            raise SystemExit("%s\n%s\n%s" % (last, text[-2000:], s.driver("reason", url)[1][-3000:]))
        time.sleep(2)
        calc = Path(url.rstrip("/").replace("file://", "", 1))
        #  A job script may add its own lines after the program's (LAMMPS: frames).
        if not (calc / "Outputs" / output.name).read_bytes().startswith(output.read_bytes()):
            raise SystemExit("the stored output is not the example's: did another program run?")
        have = s.props("file://" + str(calc))
        missing = [p for p in spec["properties"] if p not in have]
        if missing:
            raise SystemExit("not parsed: %s (stored: %s)" % (" ".join(missing), " ".join(have)))
        copy = state / "copy"
        shutil.rmtree(str(copy), ignore_errors=True)
        shutil.copytree(str(calc), str(copy))
        names = secrets()
        neutral(copy, state, names)
        found = leaks(copy, names)
        if found:
            raise SystemExit("not stored, it names this computer:\n" + "\n".join(found))
        place(copy, output, target(spec), spec["calculation"])
        return have
    finally:
        if s:
            s.stop()
        shutil.rmtree(str(fake), ignore_errors=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("example", type=Path)
    ap.add_argument("--build", required=True, type=Path)
    ap.add_argument("--keep", action="store_true", help="leave the private ECCE home there")
    args = ap.parse_args()
    folder = args.example.resolve()
    spec = readSpec(folder)
    if not (target(spec).parent / "set.txt").is_file():
        raise SystemExit("write %s first" % (target(spec).parent / "set.txt"))
    have = launch(args.build.resolve(), folder, spec, args.keep)
    if spec.get("pack"):
        nameInPack(spec)
    files = [p for p in target(spec).rglob("*") if p.is_file()]
    print("properties: %s\n%d files, %d bytes in %s" % (" ".join(have), len(files), sum(p.stat().st_size for p in files), target(spec)))
    print(subprocess.check_output(["git", "-C", str(REPO), "status", "--short"], universal_newlines=True))
    return 0


if __name__ == "__main__":
    sys.exit(main())
