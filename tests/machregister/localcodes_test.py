#!/usr/bin/env python3
"""
First-start registration of this computer looks for every supported code on
the PATH (#377), with stub programs, an isolated ECCE_HOME and user home.

    localcodes_test.py --build <build dir>

Exit status 77 (CTest SKIP) without build/localcodes.
"""
import argparse
import glob
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
failures = []


def check(ok, what):
    print("%s  %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)


def stub(path):
    with open(path, "w") as h:
        h.write("#!/bin/sh\nexit 0\n")
    os.chmod(path, 0o755)


def dataWithCode(home):
    """The tree's data folder plus a made-up code that names its programs in
    its .edml, as a code pack's code does (#1171)."""
    real = os.path.join(REPO, "data")
    data = os.path.join(home, "data")
    config, cap = (os.path.join("client", d) for d in ("config", "cap"))
    for sub, made in (("", ("client",)), ("client", ("config", "cap")),
                      (config, ("ResourceDescriptor.xml",)), (cap, ())):
        os.makedirs(os.path.join(data, sub), exist_ok=True)
        for n in os.listdir(os.path.join(real, sub)):
            if n not in made:
                os.symlink(os.path.join(real, sub, n), os.path.join(data, sub, n))
    with open(os.path.join(real, config, "ResourceDescriptor.xml"), encoding="latin-1") as h:
        text = h.read()
    # CP2K's block is its pack's; the copy goes in as one of the tree's own.
    with open(os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))),
                           "packs", "CP2K", "resource.xml"), encoding="latin-1") as h:
        pack = h.read()
    a = pack.index('  <ResourceType name="cp2k_es"')
    block = pack[a:pack.index("</ResourceDescriptor>")].replace("cp2k_es", "foo_es").replace("CP2K", "Foo-MD")
    with open(os.path.join(data, config, "ResourceDescriptor.xml"), "w", encoding="latin-1") as h:
        b = text.rindex("</ResourceDescriptor>")
        h.write(text[:b] + block + text[b:])
    with open(os.path.join(real, cap, "CP2K.edml")) as h:
        edml = h.read()
    # The copy must have only the program names of the test, not CP2K's own.
    edml = re.sub(r"<ProgramNames>.*?</ProgramNames>\n", "", edml)
    with open(os.path.join(data, cap, "Foo-MD.edml"), "w") as h:
        h.write(edml.replace("</appdescriptor>",
                             "<ProgramNames>foo;touch$IFS'pwned' -x foo.mpi foo</ProgramNames>\n"
                             "</appdescriptor>"))


def systemPrograms(tmp):
    """The system's programs without its own codes: a real /usr/bin/gmx is
    GROMACS's first name and would be found before a stub of the second."""
    codes = {"nwchem", "orca"}
    for edml in (glob.glob(os.path.join(REPO, "data", "client", "cap", "*.edml"))
                 + glob.glob(os.path.join(REPO, "packs", "**", "*.edml"), recursive=True)):
        codes.add(os.path.basename(edml)[:-len(".edml")].lower())
        with open(edml, encoding="latin-1") as h:
            for names in re.findall(r"<ProgramNames>(.*?)</ProgramNames>", h.read(), re.S):
                codes.update(names.replace(";", " ").split())
    codes.discard("python3")     # a code's program, but ECCE's scripts need it
    d = os.path.join(tmp, "system")
    os.makedirs(d)
    for real in ("/usr/bin", "/bin"):
        for n in os.listdir(real):
            if n not in codes and not os.path.lexists(os.path.join(d, n)):
                os.symlink(os.path.join(real, n), os.path.join(d, n))
    return d


def run(exe, groups, code=False):
    """groups: one list of stub names per PATH directory, in PATH order."""
    tmp = tempfile.mkdtemp(prefix="localcodes_")
    home = os.path.join(tmp, "ecce")
    user = os.path.join(tmp, "user")
    os.makedirs(os.path.join(user, ".ECCE"))
    os.makedirs(home)
    if code:
        dataWithCode(home)
    for d in ("scripts", "siteconfig") + (() if code else ("data",)):
        if os.path.isdir(os.path.join(REPO, d)):
            os.symlink(os.path.join(REPO, d), os.path.join(home, d))
    bins = []
    for i, names in enumerate(groups):
        d = os.path.join(tmp, "bin%d" % i)
        os.makedirs(d)
        bins.append(d)
        for n in names:
            stub(os.path.join(d, n))
    # A relative PATH entry must be ignored, whatever the working directory holds.
    path = ":".join(bins + ["rel"])
    env = dict(os.environ, ECCE_HOME=home, HOME=user, ECCE_REALUSERHOME=user,
               ECCE_REALUSER="tester", PATH=path + ":" + systemPrograms(tmp))
    for k in ("ECCE_REMOTE_SERVER", "ECCE_SERVER_LOGIN"):
        env.pop(k, None)
    r = subprocess.run([exe], env=env, cwd=tmp, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, text=True)
    mm = os.path.join(user, ".ECCE", "MyMachines")
    text = open(mm).read() if os.path.exists(mm) else ""
    # The code list goes to MyMachines, each code's path to CONFIG.<machine>.
    for c in glob.glob(os.path.join(user, ".ECCE", "CONFIG.*")):
        text += open(c).read()
    return r.stdout, text, tmp


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", required=True)
    exe = os.path.join(os.path.abspath(ap.parse_args().build), "localcodes")
    if not os.path.exists(exe):
        return 77

    out, mm, tmp = run(exe, [["gmx"]])
    print(out)
    check(out.startswith("OK"), "registered")
    check("GROMACS (%s/bin0/gmx)" % tmp in out, "message names GROMACS and its path")
    check("Organizer" in out and "Launcher Job menu" not in out,
          "message points at the Organizer for Register Machines")
    check("GROMACS" in mm and tmp + "/bin0/gmx" in mm, "MyMachines and CONFIG hold the code and path")
    shutil.rmtree(tmp, ignore_errors=True)

    out, mm, tmp = run(exe, [["orca"], ["orca", "orca_2mkl"]])
    print(out)
    check("ORCA (%s/bin1/orca)" % tmp in out,
          "ORCA is the one with orca_2mkl, from the later PATH entry")
    check("bin0/orca" not in out, "an orca without orca_2mkl is skipped")
    shutil.rmtree(tmp, ignore_errors=True)

    out, mm, tmp = run(exe, [["orca"]])
    print(out)
    check("ORCA" not in out and "ORCA" not in mm, "orca alone is not registered")
    check("No computational codes were found" in out
          or "nwchem" in out.lower(), "none-found sentence (or a system NWChem)")
    shutil.rmtree(tmp, ignore_errors=True)

    out, mm, tmp = run(exe, [["foo-md", "foo"]], code=True)
    print(out)
    check("Foo-MD (%s/bin0/foo)" % tmp in out and tmp + "/bin0/foo" in mm,
          "a code not in ECCE's table is found by the program names of its .edml")
    shutil.rmtree(tmp, ignore_errors=True)

    out, mm, tmp = run(exe, [["python3", "gmx"]])
    check("GROMACS" in out and "MLP" not in out + mm,
          "a Python on the PATH does not register MLP")
    shutil.rmtree(tmp, ignore_errors=True)

    # Names that are not the lower-case code name come from the .edml.
    out, mm, tmp = run(exe, [["mopac", "gmx_mpi"], ["MOPAC2016.exe", "nwchem"]])
    print(out)
    check("MOPAC (%s/bin1/MOPAC2016.exe)" % tmp in out,
          "MOPAC's first name wins over its second, earlier on the PATH")
    check("GROMACS (%s/bin0/gmx_mpi)" % tmp in out, "GROMACS is found by its second name")
    check("NWChem (%s/bin1/nwchem)" % tmp in out, "NWChem is found")
    shutil.rmtree(tmp, ignore_errors=True)

    if failures:
        print("FAILED:", failures)
        return 1
    return 0


sys.exit(main())
