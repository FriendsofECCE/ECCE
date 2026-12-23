#!/usr/bin/env python3
"""The stored frames of a GROMACS example, from a finished run.

    tools/examples/make_gromacs_frames.py RUN.tpr RUN.xtc EXAMPLE/1-dynamics
                                          --every PS [--begin PS] [--end PS] [--log RUN.log]

Writes ecce-parse-traj.txt as the job script of a GROMACS run does (whole
molecules, each frame with its time and box), but with the frames asked for:
a class example has to show how the molecules move, and that takes frames
close in time, not frames spread over the whole run. --log also stores the
log as prod.log, without the folders, programs' paths and computer of the run.
Needs gmx. Prints how far the molecules move.
"""
import argparse
import math
import re
import subprocess
import tempfile
from pathlib import Path


def frames(pdb):
    """[(time, box line, [(element, x, y, z, residue)])] of a trjconv PDB, Angstrom."""
    found, time, box, atoms = [], None, None, []
    with open(pdb) as lines:
        for line in lines:
            if line.startswith("TITLE"):
                time = float(re.search(r" t= *(\S+)", line).group(1))
            elif line.startswith("CRYST1"):
                box = [float(line[a:b]) for a, b in ((6, 15), (15, 24), (24, 33), (33, 40), (40, 47), (47, 54))]
            elif line.startswith(("ATOM", "HETATM")):
                # The fourth site of a water model has no element: M, as in the job script.
                element = line[76:78].strip() or line[12:16].strip()[0]
                atoms.append((element, float(line[30:38]), float(line[38:46]), float(line[46:54]), line[22:27]))
            elif line.startswith("ENDMDL"):
                found.append((time, box, atoms))
                atoms = []
    return found


def movement(found):
    """Rms displacement of the molecules' centres (mean of the atoms), in nm:
    from a frame to the next, and from the first to the last."""
    def centres(atoms):
        sums, last = [], None
        for _element, x, y, z, residue in atoms:
            if residue != last:
                sums.append([0, 0, 0, 0])
                last = residue
            for i, value in enumerate((x, y, z, 1)):
                sums[-1][i] += value
        return [[s[i] / s[3] for i in range(3)] for s in sums]

    before = centres(found[0][2])
    path = [[0, 0, 0] for _ in before]
    steps = []
    for _time, box, atoms in found[1:]:
        now, total = centres(atoms), 0
        for i, (a, b) in enumerate(zip(before, now)):
            for k in range(3):
                d = b[k] - a[k]
                d -= box[k] * round(d / box[k])
                path[i][k] += d
                total += d * d
        steps.append(total / len(now))
        before = now
    whole = sum(d * d for p in path for d in p) / len(path)
    return math.sqrt(sum(steps) / len(steps)) / 10, math.sqrt(whole) / 10


def neutralLog(text):
    """The log without where it ran."""
    text = re.sub(r"(?m)^(Working dir|Data prefix):.*$", r"\1:  <rundir>", text)
    text = re.sub(r"(?m)^(Executable:\s+)\S*/", r"\1", text)
    text = re.sub(r"(?m)^(Process ID:\s+).*$", r"\g<1>0", text)
    text = re.sub(r"Running on 1 node with", "Running with", text)
    text = re.sub(r"(?m)^(Hardware detected on host )[^ :]+", r"\1<host>", text)
    text = re.sub(r"(?<![\w.])/(home|pfs|proj|hpc2n|cvmfs|scratch|tmp|usr|opt)/[^\s:;,\"')]*", "<path>", text)
    return text


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("tpr")
    parser.add_argument("xtc")
    parser.add_argument("example", type=Path)
    parser.add_argument("--every", type=float, required=True)
    parser.add_argument("--begin", type=float, default=0)
    parser.add_argument("--end", type=float, default=0)
    parser.add_argument("--log", type=Path)
    args = parser.parse_args()
    command = ["gmx", "trjconv", "-s", args.tpr, "-f", args.xtc, "-pbc", "mol", "-ur", "compact",
               "-b", str(args.begin), "-dt", str(args.every)]
    if args.end:
        command += ["-e", str(args.end)]
    with tempfile.TemporaryDirectory(dir=args.example) as work:
        pdb = work + "/frames.pdb"
        subprocess.run(command + ["-o", pdb], input="0\n", text=True, check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        found = frames(pdb)
    with open(args.example / "ecce-parse-traj.txt", "w") as out:
        for n, (time, box, atoms) in enumerate(found, 1):
            out.write("ECCE-TRAJ frame %d atoms %d time %.10g\n" % (n, len(atoms), time))
            out.write("ECCE-TRAJ box %.3f %.3f %.3f %.2f %.2f %.2f\n" % tuple(box))
            # The trajectory has 0.001 nm: two decimals in Angstrom.
            out.writelines("%s %.2f %.2f %.2f\n" % atom[:4] for atom in atoms)
            out.write("ECCE-TRAJ end\n")
    if args.log:
        (args.example / "prod.log").write_text(neutralLog(args.log.read_text(errors="replace")))
    step, whole = movement(found)
    print("%d frames, %g to %g ps; molecules move %.2f nm between frames, %.2f nm in all (rms)"
          % (len(found), found[0][0], found[-1][0], step, whole))


if __name__ == "__main__":
    main()
