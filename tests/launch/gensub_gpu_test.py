#!/usr/bin/env python3
"""GROMACS on GPUs through the job script (#526).

With -G (GPU count) gensub adds the queue's GPU request line (Slurm's
--gpus={type}:{n} by default, -U for another form), runs mdrun as one rank
with -nb/-pme/-bonded gpu, and uses GROMACSGpu / GROMACSGpuModules when the
machine has them. Without GPUs (no -G, or -G 0) the script is unchanged.
No code, no services: a temp tree.

    tests/launch/gensub_gpu_test.py
"""

import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, "tests", "queues"))
import run_tests as q   # noqa: E402

CPU = "/opt/gmx/cpu/bin/gmx"
GPU = "/opt/gmx/2024.3-CUDA-12.4.0/bin/gmx"
MD = ("-S sys", "-C calc")
failures = []


def check(ok, what):
    print("  %s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)


def mdrun(text):
    return [l for l in text.splitlines() if " mdrun " in l]


def main():
    g = q.Gensub()
    try:
        g.config("GROMACS: %s\nGROMACSModules: GROMACS/2024.1\n"
                 "GROMACSGpu: %s\nGROMACSGpuModules: GROMACS/2024.3-CUDA-12.4.0\n"
                 % (CPU, GPU))
        p = dict(q.PROFILES["basic"], procs=48)

        plain = g.normalise(g.script("slurm", "gromacs", p, extra=MD))
        zero = g.normalise(g.script("slurm", "gromacs", p, extra=MD + ("-G 0", "-g h100")))
        check(plain == zero, "-G 0 gives the script without GPUs")
        check("--gpus" not in plain and "-nb gpu" not in plain, "no GPU lines without GPUs")
        check(CPU in plain and "module load GROMACS/2024.1\n" in plain, "CPU program and modules")
        check(any("-ntmpi 1 -ntomp 48 >>" in l for l in mdrun(plain)), "CPU mdrun line unchanged")

        gpu = g.script("slurm", "gromacs", p, extra=MD + ("-G 1", "-g h100"))
        check(gpu.count("#SBATCH --gpus=h100:1\n") == 1, "#SBATCH --gpus=h100:1")
        runs = mdrun(gpu)
        check(len(runs) == 1 and "-ntmpi 1 -ntomp 48 -nb gpu -pme gpu -bonded gpu" in runs[0],
              "mdrun: one rank, 48 threads, nb/pme/bonded on the GPU")
        check("-update gpu" not in gpu, "no -update gpu")
        check(GPU in gpu and CPU not in gpu, "GPU program replaces the CPU one")
        check("module load GROMACS/2024.3-CUDA-12.4.0\n" in gpu and
              "GROMACS/2024.1" not in gpu, "GPU modules replace the CPU ones")
        check(re.search(r"^#SBATCH --gpus.*\n(?:#.*\n)*", gpu, re.M) is not None and
              gpu.index("--gpus") < gpu.index("cd /qtest/run"), "request line is in the header")

        two = g.script("slurm", "gromacs", p, extra=MD + ("-G 2",))
        check("#SBATCH --gpus=2\n" in two, "no type: --gpus=2")

        gres = g.script("slurm", "gromacs", p,
                        extra=MD + ("-G 2", "-g a100", "-U --gres=gpu:{type}:{n}"))
        check("#SBATCH --gres=gpu:a100:2\n" in gres and "--gpus=" not in gres,
              "queue's own form --gres=gpu:{type}:{n}")

        pbs = g.script("pbs", "gromacs", p, extra=MD + ("-G 1", "-U -l ngpus={n}"))
        check("#PBS -l ngpus=1\n" in pbs, "PBS form gets #PBS")

        shell = g.script("shell", "gromacs", q.PROFILES["bare"], extra=MD + ("-G 1",))
        check("#SBATCH" not in shell and any("-nb gpu" in l for l in mdrun(shell)),
              "no queue manager: no request line, mdrun still on the GPU")

        g.config("GROMACS: %s\nGROMACSModules: GROMACS/2024.1\n" % CPU)
        nogpu = g.script("slurm", "gromacs", p, extra=MD + ("-G 1", "-g l40s"))
        check(CPU in nogpu and "module load GROMACS/2024.1\n" in nogpu,
              "no GPU build registered: the CPU program and modules")

        g.config("GROMACS: %s\nSlurm {\n#SBATCH --partition=$queue\n"
                 "#SBATCH --gres=gpu:$gpuType:$gpus\n}\n" % CPU)
        own = g.script("slurm", "gromacs", p, extra=MD + ("-G 1", "-g v100"))
        check("#SBATCH --gres=gpu:v100:1\n" in own and "--gpus=" not in own,
              "a header using $gpus gets no second line")
        own0 = g.script("slurm", "gromacs", p, extra=MD)
        check("--gres" not in own0, "the $gpus line is dropped without GPUs")
    finally:
        g.close()
    print("FAIL" if failures else "PASS")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
