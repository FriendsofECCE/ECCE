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
INFILE = q.CODES["gromacs"][1]
failures = []


def check(ok, what):
    print("  %s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)


def mdrun(text):
    return [l for l in text.splitlines() if " mdrun " in l]


def pmeMode(script, mdp):
    """The -pme mode the script's own lines pick for this .mdp."""
    import subprocess
    import tempfile
    lines = [l for l in script.splitlines() if "gpuPme" in l and "mdrun" not in l]
    with tempfile.NamedTemporaryFile("w", suffix=".mdp", delete=False) as f:
        f.write(mdp)
    try:
        sh = "\n".join(lines).replace(INFILE, f.name) + '\necho "$gpuPme"\n'
        out = subprocess.run(["sh", "-c", sh], capture_output=True, text=True)
        return out.stdout.strip()
    finally:
        os.unlink(f.name)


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
        check(len(runs) == 1 and "-ntmpi 1 -ntomp 48 -nb gpu -pme $gpuPme -bonded $gpuPme" in runs[0],
              "mdrun: one rank, 48 threads, nb on the GPU, pme/bonded by integrator")
        #  #1464: GPU PME/bonded only with integrator=md; steep gets auto.
        for mdp, want in (("integrator = md\n", "gpu"), ("", "gpu"),
                          ("Integrator\t= steep ; minimise\n", "auto"),
                          ("integrator = l-bfgs\n", "auto")):
            check(pmeMode(gpu, mdp) == want, "integrator %r: -pme %s" % (mdp.strip(), want))
        #  #1464: one task holding every core, not 48 tasks with one rank.
        check("#SBATCH --ntasks=1\n" in gpu and "#SBATCH --cpus-per-task=48\n" in gpu
              and "--ntasks=48" not in gpu, "one task with --cpus-per-task=48")
        check("-update gpu" not in gpu, "no -update gpu")
        check(GPU in gpu and CPU not in gpu, "GPU program replaces the CPU one")
        check("module load GROMACS/2024.3-CUDA-12.4.0\n" in gpu and
              "GROMACS/2024.1" not in gpu, "GPU modules replace the CPU ones")
        check(re.search(r"^#SBATCH --gpus.*\n(?:#.*\n)*", gpu, re.M) is not None and
              gpu.index("--gpus") < gpu.index("cd /qtest/run"), "request line is in the header")

        two = g.script("slurm", "gromacs", p, extra=MD + ("-G 2",))
        check("#SBATCH --gpus=1\n" in two and "1 is requested" in two,
              "two GPUs asked: --gpus=1 and a note in the script")
        wide = g.script("slurm", "gromacs", dict(p, nodes=2), extra=MD + ("-G 1",))
        check("#SBATCH --nodes=1\n" in wide and "a GPU run uses one node" in wide,
              "two nodes asked: one node and a note")

        gres = g.script("slurm", "gromacs", p,
                        extra=MD + ("-G 2", "-g a100", "-U --gres=gpu:{type}:{n}"))
        check("#SBATCH --gres=gpu:a100:1\n" in gres and "--gpus=" not in gres,
              "queue's own form --gres=gpu:{type}:{n}")

        pbs = g.script("pbs", "gromacs", p, extra=MD + ("-G 1", "-U -l ngpus={n}"))
        check("#PBS -l ngpus=1\n" in pbs, "PBS form gets #PBS")

        shell = g.script("shell", "gromacs", q.PROFILES["bare"], extra=MD + ("-G 1",))
        check("#SBATCH" not in shell and any("-nb gpu" in l for l in mdrun(shell)),
              "no queue manager: no request line, mdrun still on the GPU")

        g.config("GROMACS: %s\nGROMACSGpu: /opt/gmx/cuda/bin/gmx_mpi\n" % CPU)
        mpi = [l for l in mdrun(g.script("slurm", "gromacs", p, extra=MD + ("-G 1",)))
               if "mpirun" in l]
        check(len(mpi) == 1 and "mpirun -np 1 --bind-to none " in mpi[0],
              "MPI mdrun: one rank, not bound to one core")

        g.config("GROMACS: %s\nGROMACSModules: GROMACS/2024.1\n" % CPU)
        nogpu = g.script("slurm", "gromacs", p, extra=MD + ("-G 1", "-g l40s"))
        check(CPU in nogpu and "module load GROMACS/2024.1\n" in nogpu,
              "no GPU build registered: the CPU program and modules")

        g.config("GROMACS: %s\nSlurm {\n#SBATCH --partition=$queue\n"
                 "#SBATCH --gres=gpu:$gpuType:$gpus\n}\n" % CPU)
        own = g.script("slurm", "gromacs", p, extra=MD + ("-G 1", "-g v100"))
        check("#SBATCH --gres=gpu:v100:1\n" in own and "--gpus=" not in own,
              "a header using $gpus gets no second line")
        anyType = g.script("slurm", "gromacs", p, extra=MD + ("-G 1",))
        check("#SBATCH --gres=gpu:1\n" in anyType,
              "$gpuType:$gpus with type Any still asks for the GPU")
        own0 = g.script("slurm", "gromacs", p, extra=MD)
        check("--gres" not in own0, "the $gpus line is dropped without GPUs")
    finally:
        g.close()
    print("FAIL" if failures else "PASS")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
