#!/usr/bin/env python3
"""ECCE-ML inside ecce-mlp-driver (engine=ecce-ml).

    driver_test.py DRIVER ECCE_ML DATA            small model of our own (ctest)
    driver_test.py DRIVER ECCE_ML DATA PYTHON     the published model as well,
        against mace-torch in that Python (set TORCH_FORCE_NO_WEIGHTS_ONLY_LOAD=1)
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

driver, program, data = (os.path.abspath(p) for p in sys.argv[1:4])
python = sys.argv[4] if len(sys.argv) > 4 else None
runner = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../../scripts/ecce-mlp")

WATER = """3
Properties=species:S:1:pos:R:3
O 0.0 0.0 0.0
H 0.98 0.05 0.0
H -0.20 0.97 0.02
"""
SILICON = """2
Lattice="0.0 2.75 2.75 2.75 0.0 2.75 2.75 2.75 0.0" Properties=species:S:1:pos:R:3 pbc="T T T"
Si 0.0 0.0 0.0
Si 1.42 1.35 1.40
"""
failed = 0


def check(what, good):
    global failed
    print("%-4s %s" % ("ok" if good else "FAIL", what))
    failed += not good


def run(extra, options, structure, env=None):
    with tempfile.TemporaryDirectory() as d:
        with open(os.path.join(d, "a.mlpin"), "w") as f:
            f.write("mlp " + options + "\n" + structure)
        return subprocess.run([driver, "a.mlpin"] + extra, cwd=d, env=dict(os.environ, **(env or {})),
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              timeout=280).stdout.decode().replace("\r\n", "\n")


def numbers(text, start, end):
    m = re.findall(start + r"(.*?)" + end, text, re.S)
    return [float(v) for v in re.findall(r"-?\d+\.\d+", m[-1])] if m else []


def largest(a, b):
    return max(abs(x - y) for x, y in zip(a, b)) if a and len(a) == len(b) else 1e9


with tempfile.TemporaryDirectory() as d:
    # A folder name with a letter outside ASCII, as home folders have.
    folder = os.path.join(d, "modellår")
    os.mkdir(folder)
    own = os.path.join(folder, "own.model")
    shutil.copy(os.path.join(data, "density.model"), own)
    env = {"ECCE_ML_MODELS": folder, "OMP_NUM_THREADS": "2", "HOME": d, "XDG_CACHE_HOME": d, "LOCALAPPDATA": d}
    with open(os.path.join(data, "silicon.xyz")) as f:
        silicon = f.read()
    direct = subprocess.run([program, own, os.path.join(data, "silicon.xyz")],
                            stdout=subprocess.PIPE).stdout.decode()
    text = run([], "engine=ecce-ml runtype=Energy model=" + own + " dtype=float64", silicon, env)
    a = float(re.search(r"energy (\S+) eV", direct).group(1))
    b = numbers(text, "ECCE-MLP-FINAL\nenergy:", "\n")
    check("energy through the driver", b and abs(a - b[0]) < 1e-9)
    check("stress through the driver", "stress (kbar)" in text)
    check("own model named as such", "own.model (own model file, not a published model)" in text)
    check("references named", "arXiv:2401.00096" in text)
    for options in ("runtype=Geometry relax=cell steps=3", "runtype=MD mdsteps=5 every=1", "runtype=Vibration"):
        text = run([], options + " engine=ecce-ml model=" + own + " dtype=float64", silicon, env)
        check(options, "ecce-mlp terminated normally" in text)
    # D3(BJ) in the driver: what it adds is the same in every run type.
    base = "engine=ecce-ml model=" + own + " dtype=float64 "
    d3 = base + "dispersion=on functional=pbe "
    text = run([], d3 + "runtype=Energy", silicon, env)
    c = numbers(text, "ECCE-MLP-FINAL\nenergy:", "\n")
    check("D3 lowers the energy", c and -5 < c[0] - b[0] < -0.1)
    check("D3 named with its parameters", "Dispersion:   on, D3(BJ), parameters of PBE" in text and "132, 154104" in text)
    text = run([], d3 + "runtype=MD ensemble=NVE temperature=300 timestep=0.5 mdsteps=40 every=1", silicon, env)
    first = numbers(text, "ECCE-MLP-FRAME 1 2\nenergy:", "\n")
    check("the first step of the dynamics has it", first and abs(first[0] - c[0]) < 1e-8)
    total = [float(v) for v in re.findall(r"Etot (-?\d+\.\d+) eV", text)]
    check("the dynamics keeps its energy with D3", len(total) >= 40 and max(total) - min(total) < 1e-5)
    text = run([], base + "dispersion=on runtype=Energy", silicon, env)
    check("an own model needs its functional", "needs functional=pbe" in text and "terminated normally" not in text)
    text = run([], base + "dispersion=on functional=b3lyp runtype=Energy", silicon, env)
    check("a functional without parameters", "must be pbe or r2scan" in text and "terminated normally" not in text)
    # device=: the card's kernels on the processor stand in for a card.
    eight = os.path.join(folder, "eight.model")
    shutil.copy(os.path.join(data, "scalar.model"), eight)
    base32 = "engine=ecce-ml model=" + eight + " "
    host = dict(env, ECCE_ML_CARD_ON_PROCESSOR="1")
    place = "the processor in place of a graphics card"
    final = lambda t: numbers(t, "ECCE-MLP-FINAL\nenergy:", "\n")
    ended = lambda t: "ecce-mlp terminated normally" in t
    # Everything the last structure has: energy, positions, forces, stress.
    result = lambda t: numbers(t + "\nEND", "ECCE-MLP-FINAL\n", "(?:ecce-mlp terminated|END)")
    for more in ("", " dispersion=on functional=pbe"):
        for options in ("runtype=Energy", "runtype=Geometry relax=atoms fmax=1e-5 steps=200", "runtype=Geometry relax=cell fmax=1e-3 steps=8",
                        "runtype=MD ensemble=NVE temperature=300 timestep=0.5 mdsteps=30 every=10 seed=3"):
            if more:  # with D3 this made-up model lets the atoms fall together
                options = options.replace("steps=200", "steps=8")
            cpu = run([], base32 + options + more + " device=cpu", silicon, env)
            card = run([], base32 + options + more + " device=card", silicon, host)
            one, two = result(cpu), result(card)
            check("on the card as on the processor: " + options + more, ended(cpu) and ended(card) and "Computed on:  " + place in card and
                  "Computed on:  the processor\n" in cpu and len(one) > 6 and largest(one, two) < 2e-3 and largest(final(cpu), final(card)) < 1e-5)
            if "steps=200" in options:
                check("finished in double precision", "float32, the last steps in float64" in card and "finishes in double precision" in card and
                      "Optimisation converged" in card and "double precision" in card.split("ECCE-MLP-FINAL")[-1])
    check("one structure stays on the processor by itself", "Computed on:  the processor\n" in run([], base32 + "runtype=Energy device=auto", silicon, host))
    md = base32 + "runtype=MD ensemble=NVE temperature=300 timestep=0.5 mdsteps=30 every=10 seed=3 "
    cpu = run([], md + "device=cpu", silicon, env)
    text = run([], md + "device=auto", silicon, host)
    check("automatic compares both", ended(text) and len(re.findall(r"graphics card \d+\.\d+ s, processor \d+\.\d+ s\. The (?:graphics card|processor) computes\.", text)) == 1)
    text = run([], md + "device=card dtype=float64", silicon, host)
    check("double precision stays on the processor", ended(text) and text.count("Graphics card: ") == 1 and "single precision only" in text)
    # A card that is missing, too small, or fails in the middle.
    for name, extra, sentence in (("missing", dict(env, CUDA_VISIBLE_DEVICES=""), r"no driver for|No NVIDIA graphics card"),
                                  ("too little memory", dict(host, ECCE_GPU_HOST_MEMORY="20000"), "not enough free memory"),
                                  ("failure in the middle", dict(host, ECCE_GPU_HOST_FAILS="400"), "simulated failure")):
        text = run([], md + "device=card", silicon, extra)
        lines = [q for q in text.splitlines() if q.startswith("Graphics card: ")]
        check("card with " + name, ended(text) and len(lines) == 1 and re.search(sentence, lines[0]) and lines[0].endswith("The processor computes.") and
              largest(final(cpu), final(text)) < 1e-5)
        if name == "failure in the middle":
            check("both places are named", "on " + place in text and "on the processor, single" in text)
    text = run([], md + "device=auto", silicon, dict(env, CUDA_VISIBLE_DEVICES=""))
    check("automatic is silent without a card", ended(text) and "raphics card" not in text)
    text = run([], md + "device=gpu", silicon, env)
    check("another word is refused", "device must be auto, cpu or card" in text and not ended(text))
    # --check knows it too, before a launch.
    for options, code in (("dispersion=on", 1), ("dispersion=on functional=r2scan", 0), ("dispersion=perhaps", 1), ("dispersion=off", 0)):
        deck = os.path.join(d, "d3.mlpin")
        with open(deck, "w") as f:
            f.write("mlp " + base + "runtype=Energy " + options + "\n" + silicon)
        r = subprocess.run([driver, "--check", deck], env=dict(os.environ, **env), stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        check("--check with " + options, r.returncode == code and (code == 0 or b"dispersion" in r.stdout))
    for options in ("runtype=Geometry relax=cell steps=3", "runtype=Vibration"):
        with_d3, without = (numbers(run([], o + options, silicon, env), "ECCE-MLP-FINAL\nenergy:", "\n") for o in (d3, base))
        check("D3 in " + options, with_d3 and without and with_d3[0] < without[0] - 0.1)
    # What must stop, not end normally.
    lattice = 'Lattice="0 2.75 2.75 2.75 0 2.75 2.75 2.75 0"'
    crystal = "2\n%s\nSi 0 0 0\nSi %s\n"
    for what, structure, reason in (
            ("two atoms at one place", crystal % ("", "0 0 0.00001"), "atoms 1 (Si) and 2 (Si)"),
            ("an atom and its image", crystal % (lattice, "2.75 2.75 0"), "atoms 1 (Si) and 2 (Si)"),
            ("a cell in two directions", crystal % (lattice + ' pbc="T T F"', "1.4 1.4 1.4"), "2 directions only"),
            ("a cell without quotes", crystal % ("Lattice=[5 0 0 0 5 0 0 0 5]", "1.4 1.4 1.4"), "quotation marks"),
            ("pbc without a cell", crystal % ('pbc="T T T"', "1.4 1.4 1.4"), "no Lattice=")):
        text = run([], "engine=ecce-ml runtype=MD mdsteps=5 model=" + own, structure, env)
        check(what, "ERROR" in text and reason in text and "terminated normally" not in text)
    text = run([], "runtype=Geometry", crystal % ("", "0 0 1e-1"), {"ECCE_MLP_MOCK": "lj"})
    check("no result that is not finite", "nan" not in text.lower() and "inf" not in text.lower().replace("info", ""))
    text = run([], "engine=ecce-ml runtype=MD mdsteps=5 every=1 temperature=0 ensemble=NVT model=" + own, "1\n\nSi 0 0 0\n", env)
    check("one atom at 0 K", "nan" not in text and "ecce-mlp terminated normally" in text)
    text = run([], "runtype=MD mdsteps=20 every=1 ensemble=NVE", crystal % ("", "0 0 0.5"), {"ECCE_MLP_MOCK": "lj"})
    check("exploding dynamics", "WARNING: the temperature reached" in text or "ERROR" in text)
    with open(os.path.join(data, "density.model"), "rb") as f:
        model = f.read()
    # Another model, sound, under the name of a published one.
    shutil.copy(own, os.path.join(folder, "macempa0mediummodel"))
    text = run([], "engine=ecce-ml runtype=Energy model=medium-mpa-0", silicon, env)
    check("not the published model", "is not the published model medium-mpa-0, download it again" in text and "terminated normally" not in text)
    # The same before a launch.  The list of the files read says which are wrong;
    # with that word taken out the file passes, so it is not read again.
    def asked():
        deck = os.path.join(d, "check.mlpin")
        with open(deck, "w") as f:
            f.write("mlp engine=ecce-ml model=medium-mpa-0\n" + silicon)
        r = subprocess.run([driver, "--check", deck], env=dict(os.environ, **env), stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, timeout=60)
        return r.returncode, r.stdout.decode()
    # LOCALAPPDATA comes first, so the list is in d/ECCE on every system.
    seen = os.path.join(d, "ECCE", "checked-models.txt")
    with open(seen) as f:
        lines = f.read()
    check("remembered as wrong", lines.startswith("wrong ") and lines.count("\n") == 1)
    code, said = asked()
    check("--check says so before a launch", code == 1 and "is not the published model medium-mpa-0" in said)
    with open(seen) as f:
        check("the file is read once", f.read() == lines)
    with open(seen, "w") as f:
        f.write(lines[len("wrong "):])
    check("the list is what --check goes by", asked() == (0, ""))
    os.utime(os.path.join(folder, "macempa0mediummodel"), (1, 1))
    check("a changed file is read again", asked()[0] == 1)
    with open(own, "wb") as f:
        f.write(model[:len(model) // 2] + b"?" + model[len(model) // 2 + 1:])
    text = run([], "engine=ecce-ml runtype=Energy model=" + own, silicon, env)
    check("damaged model", "ERROR" in text and "ownload it again" in text and "terminated normally" not in text)
    none = {"ECCE_ML_MODELS": folder, "HOME": d, "XDG_CACHE_HOME": d, "LOCALAPPDATA": d}
    text = run([], "engine=ecce-ml runtype=Energy model=large", silicon, none)
    check("missing model named", "MACE_MPtrj_2022.9.model" in text and "releases/tag/mace_mp_0" in text and folder in text and "terminated normally" not in text)
    text = run([], "engine=ecce-ml runtype=Energy model=mace-mh-1", silicon, none)
    check("unknown model named", "does not know the model mace-mh-1" in text and "Python environment" in text)

if python:
    for name, structure, options in (("water", WATER, "optimizer=BFGS relax=atoms"),
                                     ("silicon", SILICON, "optimizer=BFGS relax=cell")):
        options = "runtype=Geometry model=" + own + " dtype=float64 fmax=0.001 " + options
        one = run([], "engine=ecce-ml " + options, structure)
        two = run([python, runner], options, structure)
        energies = [numbers(t, "ECCE-MLP-FINAL\nenergy:", "\n") for t in (one, two)]
        frames = [numbers(t, r"ECCE-MLP-FRAME [^\n]*\nenergy:[^\n]*\n", "ECCE-MLP-ENDFRAME") for t in (one, two)]
        converged = "Optimisation converged" in one and "Optimisation converged" in two
        print("     %s: |dE| %.1e eV, largest difference of the final structure %.1e A" %
              (name, largest(*energies), largest(*frames)))
        check(name + " optimised as with mace-torch", converged and largest(*energies) < 1e-6 and largest(*frames) < 1e-5)
sys.exit(1 if failed else 0)
