#!/usr/bin/env python3
"""
The Launcher's "Machine settings..." button, driven through its real window
under Xvfb by the Launcher's test hook (ECCE_LAUNCHER_SCRIPT, see
src/apps/launcher/WxLauncherScript.H).

    launcher_test.py --build <build dir> [--pngs <dir>]

Checks that the button asks for Register Machines on the machine chosen in the
Launcher (the hook records the request instead of sending it to the gateway),
and that after a real Register Machines run saves queue changes the Launcher,
told the way the "ecce_machreg_changed" message tells it, shows them.
SKIPs (77) without Xvfb or the binaries.
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gui_test as g   # noqa: E402  (Env, check, write, read ...)


def run_launcher(display, build, env, script, timeout=120, extra=None):
    g.write(os.path.join(env.root, "lscript"), script)
    e = env.env(display)
    e.pop("ECCE_MACHREG_SCRIPT", None)
    e["ECCE_REALUSER"] = "eccetest"
    e["ECCE_LAUNCHER_SCRIPT"] =os.path.join(env.root, "lscript")
    e.update(extra or {})
    return subprocess.run([os.path.join(build, "launcher")], env=e,
                          cwd=env.root, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True, timeout=timeout)


def clean(p, what):
    fails = [l for l in p.stdout.splitlines() if "FAIL" in l]
    done = "script done failures=0" in p.stdout
    if fails or not done:
        print(p.stdout[-3000:])
    g.check(not fails and done, what + (": " + "; ".join(fails[:3]) if fails
            else "" if done else ": did not finish\n" + p.stdout[-1200:]))


def path_without_mpi(root):
    """A PATH like this one with no mpirun/mpiexec: a farm of links to
    everything else, so the test does not depend on what is installed."""
    farm = os.path.join(root, "nompi")
    os.makedirs(farm)
    for d in os.environ.get("PATH", "/usr/bin:/bin").split(os.pathsep):
        if not os.path.isdir(d):
            continue
        for f in os.listdir(d):
            t = os.path.join(farm, f)
            if not f.startswith(("mpirun", "mpiexec")) and not os.path.lexists(t):
                os.symlink(os.path.join(d, f), t)
    return farm


def launchwarn_check(disp, build, tmp):
    """The dialog for a launch-check problem: Cancel stops, Launch anyway goes on."""
    e = g.Env(tmp, "launcher-warn")
    for answer, want in (("cancel", "cancel"), ("yes", "go")):
        g.write(os.path.join(e.root, "lscript"),
                "launchwarn 'The job will stop at grompp with this error:\\n\\nNet charge 1 e. With PME, a net charge adds a uniform background charge.\\nECCE-ORIGINAL-MESSAGE\\nWARNING 1 [file topol.top]:\\n  Ewald electrostatics in a system with net charge.'\nquit\n")
        env = e.env(disp)
        env.pop("ECCE_MACHREG_SCRIPT", None)
        env.update({"ECCE_REALUSER": "eccetest", "ECCE_TEST_DIALOG_CLOSE": "1",
                    "ECCE_TEST_DIALOG_ANSWER": answer,
                    "ECCE_LAUNCHER_SCRIPT": os.path.join(e.root, "lscript")})
        p = subprocess.run([os.path.join(build, "launcher")], env=env, cwd=e.root,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                           text=True, timeout=120)
        g.check("[Launch check] The job will stop at grompp with this error:" in p.stdout
                and "Net charge 1 e. With PME" in p.stdout
                and "ECCE_TEST_DIALOG_DETAILS: WARNING 1 [file topol.top]:" in p.stdout
                and "Ewald electrostatics in a system" in p.stdout
                and "launchwarn: %s" % want in p.stdout,
                "launch-check dialog answered %s: %s" % (answer, want))


def mpi_check(disp, build, tmp):
    """Launch's MPI check on this computer: a missing mpirun for ORCA on
    4 cores offers "Run on 1 core" (taken by ECCE_TEST_DIALOG_CLOSE) and
    sets 1; a found one, 1 core, a thread-MPI GROMACS and a remote
    machine are not asked."""
    e = g.Env(tmp, "launcher-mpi")
    g.write(os.path.join(e.ue, "CONFIG.localhost"),
            "ORCA: orca\nGROMACS: gmx\nNWChem: nwchem\n")
    farm = path_without_mpi(e.root)
    fake = os.path.join(e.root, "withmpi")
    os.makedirs(fake)
    g.write(os.path.join(fake, "mpirun"), "#!/bin/sh\n")
    os.chmod(os.path.join(fake, "mpirun"), 0o755)

    def run(path, script, answer=None):
        g.write(os.path.join(e.root, "lscript"), script)
        env = e.env(disp)
        env.pop("ECCE_MACHREG_SCRIPT", None)
        if answer:
            env["ECCE_TEST_DIALOG_ANSWER"] = answer
        env.update({"ECCE_REALUSER": "eccetest", "PATH": path,
                    "ECCE_TEST_DIALOG_CLOSE": "1",
                    "ECCE_LAUNCHER_SCRIPT": os.path.join(e.root, "lscript")})
        return subprocess.run([os.path.join(build, "launcher")], env=env,
                              cwd=e.root, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, text=True, timeout=120)

    p = run(farm, """
machine localhost
procs 4
expect wsprocs 4
mpicheck GROMACS
mpicheck ORCA
expect wsprocs 1
mpicheck NWChem
machine mine
procs 4
mpicheck NWChem
quit
""")
    clean(p, "the MPI check runs")
    out = p.stdout
    g.check("mpicheck GROMACS: go" in out and out.count("ECCE_TEST_DIALOG:") == 1,
            "one warning: not for a thread-MPI GROMACS or a remote machine")
    g.check("[MPI not found] ORCA needs mpirun to run on 4 cores" in out
            and "Open MPI" in out and "mpicheck ORCA: go" in out,
            "a missing mpirun for ORCA on 4 cores is named")
    g.check("mpicheck NWChem: go" in out,
            "after Run on 1 core nothing more is asked")
    p = run(farm, """
machine localhost
procs 4
mpicheck ORCA
expect wsprocs 4
quit
""", answer="yes")
    clean(p, "the MPI check answered Launch anyway")
    g.check("ECCE_TEST_DIALOG:" in p.stdout and "mpicheck ORCA: go" in p.stdout,
            "Launch anyway goes on with the cores as set (4)")
    p = run(fake + os.pathsep + farm, """
machine localhost
procs 4
mpicheck ORCA
expect wsprocs 4
quit
""")
    clean(p, "the MPI check with mpirun found")
    g.check("ECCE_TEST_DIALOG:" not in p.stdout, "no warning with mpirun on PATH")


def local_section_check(disp, build, tmp, pngs):
    """A machine that runs jobs here shows no Remote Machine Access block;
    Username and Scratch Directory sit under a remembered Advanced fold;
    another Username brings the block back; a remote machine is unchanged."""
    e = g.Env(tmp + "-local", "launcher")
    g.write(os.path.join(e.ue, "MyMachines"), g.read(os.path.join(e.ue, "MyMachines"))
            + "loc\tlocalhost\tLinux\tx86_64\tZen4\t4:1\tssh\t:NWChem\t"
              "MN:RD:SD:UN:PW\n"
            + "locq\tlocalhost\tLinux\tx86_64\tZen4\t8:1\tssh\t:NWChem\t"
              "MN:RD:SD:UN:PW:Q\n")
    # a Slurm machine on this host: queued, so the full form, no fold
    g.write(os.path.join(e.ue, "Queues"), "Queues: locq\n"
            "locq|queueMgrName: Slurm\nlocq|prefFile: locq.Q\n")
    g.write(os.path.join(e.ue, "locq.Q"), "Queues: debug\n\n"
            "debug|minProcessors: 1\ndebug|maxProcessors: 4\n")

    def shot(name):
        return ("shot %s/launcher-%s.png" % (pngs, name)) if pngs else ""

    script = """
machine loc
expect block 0
expect password 0
expect username 0
expect scratchdir 0
expect advanced closed
expect connect 1
expect rundir %(runs)s
%(s1)s
click advanced
expect username 1
expect scratchdir 1
expect block 0
%(s2)s
username bob
expect block 1
expect password 1
%(s3)s
username eccetest
expect block 0
machine mine
expect block 1
expect password 1
expect username 1
expect scratchdir 1
expect advanced none
expect button 1
%(s4)s
machine locq
expect advanced none
expect block 1
expect password 0
expect username 1
expect scratchdir 1
expect button 1
quit
""" % {"runs": os.path.join(e.user, "ecce-runs"), "s1": shot("local-closed"),
       "s2": shot("local-advanced"), "s3": shot("local-other-user"),
       "s4": shot("remote")}
    p = run_launcher(disp, build, e, script)
    clean(p, "local machine: no remote block or password, default run "
             "directory, Advanced fold; remote machine unchanged")
    # the fold's state was saved by the click above
    p = run_launcher(disp, build, e, """
machine loc
expect advanced open
expect username 1
click advanced
quit
""")
    clean(p, "the Advanced fold is remembered")
    p = run_launcher(disp, build, e, """
machine loc
expect advanced closed
quit
""")
    clean(p, "closing the fold is remembered too")
    # #1438: the window laid out for one machine and not again for the next
    # drew one block's fields over another's.
    for first in ("mine", "loc", "locq"):
        p = run_launcher(disp, build, e, "machine %s\nlayout\nquit\n" % first)
        clean(p, "opened on %s: no two controls overlap, none outside its panel" % first)
    p = run_launcher(disp, build, e, """
machine mine
layout
machine loc
layout
click advanced
layout
machine locq
layout
machine mine
layout
quit
""")
    clean(p, "switching remote, local and queued machines: no overlap")
    shutil.rmtree(tmp + "-local", ignore_errors=True)


def pick_check(disp, build, tmp, pngs):
    """A machine picked from the drop-down goes through the choice's own
    event path. A read-only Launcher (no calculation, or one not Ready)
    eats the event, so the choice must go back to the machine whose fields
    it shows, not show a remote machine over a local machine's settings."""
    e = g.Env(tmp + "-pick", "launcher")
    g.write(os.path.join(e.ue, "MyMachines"), g.read(os.path.join(e.ue, "MyMachines"))
            + "keb\tkeb.example.org\tLinux\tx86_64\tZen4\t32:4\tssh\t:NWChem\t"
              "MN:RD:SD:UN:PW:AA:Q:TL:MM\n"
            + "nio\tlocalhost\tLinux\tx86_64\tZen4\t8:1\tssh\t:NWChem\t"
              "MN:RD:SD:UN:PW:Q\n")
    g.write(os.path.join(e.ue, "Queues"), "Queues: keb nio\n"
            "keb|queueMgrName: Slurm\nkeb|prefFile: keb.Q\n"
            "nio|queueMgrName: Slurm\nnio|prefFile: nio.Q\n")
    g.write(os.path.join(e.ue, "CONFIG.keb"), "excludeNodes: b-cn[1706-1708],b-cn1801\n")
    g.write(os.path.join(e.ue, "keb.Q"), "Queues: batch\n\n"
            "batch|minProcessors: 1\nbatch|maxProcessors: 28\nbatch|runLimit: 10080\n"
            "batch|maxGpus: 4\nbatch|gpuTypes: v100 h100\n")
    g.write(os.path.join(e.ue, "nio.Q"), "Queues: debug\n\n"
            "debug|minProcessors: 1\ndebug|maxProcessors: 4\ndebug|maxGpus: 1\n")
    g.write(os.path.join(e.ue, "MachPrefs"),
            "keb:\tandy|ssh|batch|/proj/andy/ecce||acct-1|1|1|120|0|0|1\n"
            "nio:\tandy|ssh|debug|/home/andy/jobs|/home/andy/scratch||4|1|0|0|0|0\n")
    shot = ("shot %s/launcher-pick-editable.png" % pngs) if pngs else ""
    p = run_launcher(disp, build, e, """
machine nio
expect queue debug
pick keb
expect machine nio
expect queue debug
expect procsmax 4
editable 1
pick keb
expect machine keb
expect queue batch
expect rundir /proj/andy/ecce
expect block 1
expect memrange ''
expect threads 1
expect excluded 'Excluded nodes: b-cn[1706-1708],b-cn1801'
expect ranksinfo '1 core = 1 MPI process, on 1 node'
expect gpus 0
expect gputypes v100,h100
gpus 1 h100
expect gpus 1
expect gputype h100
gpus 1
expect gputype ''
gpus 4 h100
pick nio
expect gpus 0
pick keb
expect gpus 4
expect gputype h100
gpus 0
procs 8
walltime 120
expect booked 'Books 16.0 core-h (cores \u00d7 wall time)'
walltime 1440
expect booked 'Books 192 core-h (cores \u00d7 wall time)'
threads 2
expect threads 2
expect ranksinfo '8 cores = 4 MPI processes \u00d7 2 threads, on 1 node'
expect coreswarn ''
procs 6
threads 4
expect ranksinfo '4 of 6 cores = 1 MPI process \u00d7 4 threads, on 1 node'
expect coreswarn '6 processors is not divisible by 4 threads per rank: the job will run 1 rank(s).'
code CP2K
expect threads 4
expect ranksinfo '4 of 6 cores = 1 MPI process \u00d7 4 threads, on 1 node'
code ORCA
expect threads ''
expect ranksinfo '6 cores, 1 node'
expect coreswarn ''
code LAMMPS
expect threads ''
code CP2K
expect threads 4
threads 1
expect coreswarn ''
layout
%s
pick nio
expect machine nio
expect queue debug
expect rundir /home/andy/jobs
expect gpus 0
expect excluded ''
layout
quit
""" % shot)
    clean(p, "a picked machine: refused while read-only, every field follows when editable; "
             "a queue without a memory limit shows no [0..0] range; a machine's GPU count "
             "survives a visit to a machine allowing fewer (#1464)")
    shutil.rmtree(tmp + "-pick", ignore_errors=True)


def no_limit_check(disp, build, tmp):
    """A queue without memory and scratch limits asks for none, instead of a
    tenth of "no limit" cut down to the field's top (65536 GB); a saved top is
    dropped, another saved value, a default and a tenth of a real limit stay, and a
    real limit still bounds the field."""
    e = g.Env(tmp + "-nolimit", "launcher")
    names = ("bare", "top", "kept", "dflt", "lim", "limkept", "over")
    g.write(os.path.join(e.ue, "MyMachines"), "".join(
        "%s\t%s.example.org\tLinux\tx86_64\tZen4\t32:4\tssh\t:NWChem\t"
        "MN:RD:SD:UN:PW:Q:TL:MM:SS\n" % (n, n) for n in names))
    g.write(os.path.join(e.ue, "Queues"), "Queues: %s\n" % " ".join(names) + "".join(
        "%s|queueMgrName: Slurm\n%s|prefFile: %s.Q\n" % (n, n, n) for n in names))
    more = {"dflt": "batch|defMemory: 8000\nbatch|defScratch: 500\n",
            "lim": "batch|memLimit: 200000\nbatch|scratchLimit: 3000\n"}
    more["limkept"] = more["over"] = more["lim"]
    for n in names:
        g.write(os.path.join(e.ue, n + ".Q"), "Queues: batch\n\nbatch|minProcessors: 1\n"
                "batch|maxProcessors: 28\nbatch|runLimit: 10080\n" + more.get(n, ""))
    saved = {"top": "65536000|100000000", "kept": "12000|700",
             "limkept": "12000|700", "over": "500000|9000"}
    g.write(os.path.join(e.ue, "MachPrefs"), "".join(
        "%s:\ttester|ssh|batch|/run|/scr||1|1|120|%s|1\n" % (n, saved.get(n, "0|0")) for n in names))
    want = {"bare": (0, 0), "top": (0, 0), "kept": (12, 700), "dflt": (8, 500), "lim": (20, 300),
            "limkept": (12, 700), "over": (100, 1500)}
    p = run_launcher(disp, build, e, "editable 1\n" + "".join(
        "pick %s\nexpect machine %s\nexpect memory %d\nexpect scratchspace %d\nexpect memrange '%s'\n%s" %
        ((n, n) + want[n] + ("[0..200]" if n in ("lim", "limkept", "over") else "",
         "expect memnode 'The memory is per node; this queue allows at most 200 GB per node.'\n" if n == "lim" else "")) for n in names) + "quit\n")
    clean(p, "no memory or scratch limit: nothing asked for unless saved or a default")
    shutil.rmtree(tmp + "-nolimit", ignore_errors=True)


def profile_check(disp, build, tmp, pngs):
    """Allocation profiles (#541): the machine's MachPrefs line is the
    Default profile; a profile made in Register Machines is chosen in the
    Launcher (shown only when there is more than one), fills account, run and
    scratch directory and queue, keeps its own edits, is remembered per
    machine, and leaves MachPrefs (the old file format) alone."""
    e = g.Env(tmp + "-profile", "launcher")
    g.write(os.path.join(e.ue, "MyMachines"), g.read(os.path.join(e.ue, "MyMachines"))
            + "keb\tkeb.example.org\tLinux\tx86_64\tZen4\t32:4\tssh\t:NWChem\t"
              "MN:RD:SD:UN:PW:AA:Q:TL:MM\n"
            + "wsm\tlocalhost\tLinux\tx86_64\tZen4\t8:1\tssh\t:NWChem\t"
              "MN:RD:SD:UN:PW\n")
    g.write(os.path.join(e.ue, "Queues"), "Queues: keb\n"
            "keb|queueMgrName: Slurm\nkeb|prefFile: keb.Q\n")
    g.write(os.path.join(e.ue, "keb.Q"), "Queues: batch short\n\n"
            "batch|minProcessors: 1\nbatch|maxProcessors: 28\n"
            "short|minProcessors: 1\nshort|maxProcessors: 4\n")
    prefs = ("keb:\tandy|ssh|batch|/proj/course/ecce|/scr/course|edu-1|1|1|120|0|0|1\n")
    g.write(os.path.join(e.ue, "MachPrefs"), prefs)
    # With one profile the Launcher shows no profile choice.
    p = run_launcher(disp, build, e, """
machine keb
expect profile Default
expect profilechoice 0
expect account edu-1
quit
""")
    clean(p, "a machine with only Default shows no profile choice")
    g.write(os.path.join(e.ue, "MachProfiles"),
            "profile\tkeb\tProject|naiss-2|/proj/project/ecce|/scr/project|short\n")
    shot = ("shot %s/launcher-profiles.png" % pngs) if pngs else ""
    p = run_launcher(disp, build, e, """
machine keb
expect profile Default
expect profiles Default,Project
expect profilechoice 1
expect account edu-1
expect rundir /proj/course/ecce
expect scratch /scr/course
profile Project
expect account naiss-2
expect rundir /proj/project/ecce
expect scratch /scr/project
expect queue short
%s
profile Default
expect account edu-1
expect rundir /proj/course/ecce
expect scratch /scr/course
expect queue batch
profile Project
rundir /proj/project/ecce2
profile Default
expect rundir /proj/course/ecce
profile Project
expect rundir /proj/project/ecce2
machine wsm
expect profilechoice 0
machine keb
quit
""" % shot)
    clean(p, "a profile fills the fields, keeps its own edits and leaves Default alone")
    g.check(g.read(os.path.join(e.ue, "MachPrefs")).count("keb:\tandy|ssh|") == 1
            and "|/proj/course/ecce|/scr/course|edu-1|" in g.read(os.path.join(e.ue, "MachPrefs")),
            "MachPrefs keeps the old format and the Default profile's values")
    saved = g.read(os.path.join(e.ue, "MachProfiles"))
    g.check("profile\tkeb\tProject|naiss-2|/proj/project/ecce2|" in saved
            and "last\tkeb\tProject" in saved,
            "the profile's edits are kept in MachProfiles")
    # a new session opens on the profile used last
    p = run_launcher(disp, build, e, """
machine keb
expect profile Project
expect account naiss-2
quit
""")
    clean(p, "the last-used profile is remembered")
    shutil.rmtree(tmp + "-profile", ignore_errors=True)


def cores_check(disp, build, tmp):
    """The local machine offers 1..logical cores, starts at the physical
    count, says so beside the field, and warns (never blocks) above it (#436)."""
    logical = os.cpu_count()
    cores = set()
    try:
        out = subprocess.run(["lscpu", "-p=CORE,SOCKET"], stdout=subprocess.PIPE,
                             text=True, timeout=20).stdout
        cores = {l for l in out.splitlines() if l and not l.startswith("#")}
    except (OSError, subprocess.SubprocessError):
        pass
    if not cores:
        print("SKIP cores_check: no lscpu")
        return
    phys = len(cores)
    label = "of %d cores" % phys + (" (%d threads)" % logical if logical != phys else "")
    warn = ("More than the %d physical cores: hyperthreads rarely speed up "
            "quantum chemistry." % phys)
    e = g.Env(tmp, "launcher-cores")
    script = """
machine localhost
expect wsprocs %d
expect wsprocsmax %d
expect wsprocslabel "%s"
expect coreswarn ""
procs %d
expect coreswarn ""
procs 1
expect wsprocs 1
""" % (phys, logical, label, phys)
    if logical > phys:
        script += 'procs %d\nexpect coreswarn "%s"\nexpect wsprocs %d\nprocs %d\nexpect coreswarn ""\n' % (
            logical, warn, logical, phys)
    script += "machine mine\nexpect wsprocslabel \"\"\nexpect coreswarn \"\"\nquit\n"
    p = run_launcher(disp, build, e, script)
    clean(p, "local cores: default %d, range 1..%d, label, warning" % (phys, logical))


def minimized_check(disp, build, tmp, pngs):
    """The machine is changed while the window is minimized: restored, the
    window has the size it has without that, and its rows are all there."""
    if not shutil.which("xwininfo"):
        print("  skip: no xwininfo for the minimize check")
        return
    e = g.Env(tmp, "launcher-min")
    tool = "%s %s" % (sys.executable, os.path.join(HERE, "..", "apps", "xminimize.py"))
    title = "'ECCE Launcher'"
    png = os.path.join(pngs, "launcher-restored.png") if pngs else ""
    p = run_launcher(disp, build, e, """wait 1500
machine dummy
wait 500
exec "%(t)s size %(n)s"
machine mine
wait 500
exec "%(t)s minimize %(n)s"
wait 800
machine dummy
wait 500
exec "%(t)s restore %(n)s"
wait 1000
exec "%(t)s size %(n)s"
layout
%(shot)s
quit
""" % {"t": tool, "n": title, "shot": "shot %s" % png if png else ""})
    clean(p, "machine changed while the window is minimized")
    sizes = [l.split()[-1] for l in p.stdout.splitlines() if l.startswith("xminimize: size")]
    g.check(len(sizes) == 2 and sizes[0] == sizes[1],
            "a window restored after that has its normal size: %s" % sizes)


def scaling_check(disp, build, tmp):
    """At 200 % scaling the message area still fills its five lines; it was
    held to one line with blank space under it (#1143)."""
    for scale in ("1", "2"):
        e = g.Env(tmp + "-scale" + scale, "launcher")
        p = run_launcher(disp, build, e, """
wait 1000
layout
expect logunused 0
quit
""", extra={"GDK_SCALE": scale})
        clean(p, "GDK_SCALE=%s: the message area uses its height" % scale)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", required=True)
    ap.add_argument("--pngs")
    a = ap.parse_args()
    build = os.path.abspath(a.build)
    for b in ("launcher", "machregister"):
        if not os.access(os.path.join(build, b), os.X_OK):
            print("SKIP  no %s in %s" % (b, build))
            return 77
    try:
        from xdisplay import Display
        disp = Display()
        disp.__enter__()
    except Exception as exc:
        print("SKIP  " + str(exc))
        return 77
    tmp = tempfile.mkdtemp(prefix="ecce-launcher-")
    try:
        e = g.Env(tmp, "launcher")
        # What Register Machines does when it saves: a real run of the real
        # window, with its own hook.
        g.write(os.path.join(e.root, "mscript"), """
select cluster
tab queues
set q-name gpu
set q-maxprocs 8
queue-apply
set queue short
set q-defprocs 4
queue-apply
save
expect dirty 0
quit
""")
        save = ("ECCE_MACHREG_SCRIPT=%s %s" % (os.path.join(e.root, "mscript"),
                os.path.join(build, "machregister")))
        pngs = a.pngs
        if pngs:
            os.makedirs(pngs, exist_ok=True)
        shot1 = ("shot %s/launcher-machine-settings.png" % pngs) if pngs else ""
        shot2 = ("shot %s/launcher-after-save.png" % pngs) if pngs else ""
        shot3 = ("shot %s/launcher-memory-unit.png" % pngs) if pngs else ""
        p = run_launcher(disp, build, e, """
expect button 1
machine cluster
expect machine cluster
click machine-settings
expect request 'appname=MachineRegister initmachine=cluster'
machine mine
click machine-settings
expect request 'appname=MachineRegister initmachine=mine'
machine cluster
%(shot1)s
expect queues long,short
queue long
expect queue long
expect procsmax 256
exec "%(save)s"
reload
expect machine cluster
expect queues gpu,long,short
queue gpu
expect procsmax 8
%(shot2)s
machine dummy
expect memunits GB
expect scratchunits MBytes
%(shot3)s
quit
""" % {"save": save, "shot1": shot1, "shot2": shot2,
                                       "shot3": shot3})
        clean(p, "the button names the chosen machine; the Launcher reloads "
                 "queues and defaults after a save")
        g.check("binary=%s" % os.path.join(build, "launcher") in p.stdout,
                "the hook reports the binary under test")
        q = g.read(os.path.join(e.ue, "cluster.Q"))
        g.check("gpu" in q and "short|defProcessors:" in q,
                "the save really went through Register Machines")
        local_section_check(disp, build, tmp, pngs)
        pick_check(disp, build, tmp, pngs)
        no_limit_check(disp, build, tmp)
        profile_check(disp, build, tmp, pngs)
        mpi_check(disp, build, tmp)
        cores_check(disp, build, tmp)
        scaling_check(disp, build, tmp)
        minimized_check(disp, build, tmp, pngs)
        launchwarn_check(disp, build, tmp)
    finally:
        disp.__exit__(None, None, None)
        shutil.rmtree(tmp, ignore_errors=True)
    print("%d passed, %d failed" % (g.passed, g.failed))
    return 1 if g.failed else 0


if __name__ == "__main__":
    sys.exit(main())
