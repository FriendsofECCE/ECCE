#!/usr/bin/env python3
"""#413: no new literal /tmp or /bin/{rm,cp,ls,mv,rmdir} in the C++ sources.

A private temporary place comes from TempStorage::systemTempDir() (TMPDIR) with
mkstemp/mkdtemp; a local rm/cp/mv goes through ecce::fs; a command for a remote
machine says `\\rm`, not /bin/rm.  Each exception below needs its reason.
"""
import os, re, sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
PAT = re.compile(r'"/tmp[/"]|/tmp/|"/bin/(rm|cp|ls|mv|rmdir)\b|/bin/(rm|cp|ls|mv|rmdir) ')

# (file, text on the line) -> reason
ALLOW = [
    ("src/apps/machregister/WxMachineRegister.C", "/tmp (HTCondor)", "a label for the remote scratch choice"),
    ("src/apps/machregister/SiteAdminClient.C", '"/tmp"', "TMPDIR first; mkdtemp follows"),
    ("src/util/jms/MqttBroker.C", '"/tmp"', "unix socket folder: TMPDIR/XDG first, path length limit, owner checked"),
    ("src/comm/rcommand/SshMaster.C", '"/tmp"', "ssh control socket: path length limit"),
    ("src/comm/rcommand/OpenSshTransport.C", '"/tmp"', "TMPDIR first, mkdtemp/mkstemp follow; HOME fallback"),
    ("src/apps/organizer/GromacsImport.C", '"/tmp"', "ECCE_TMPDIR first; mkdtemp follows"),
    ("src/dsm/edsiimpl/SftpEDSI.C", '"/tmp"', "TMPDIR first; mkdtemp follows"),
    ("src/dock/DockObabel.C", '"/tmp"', "still to be changed, with the docking work"),
    ("src/wxgui/jms/OneInstanceChannel.C", "/tmp/ecce-one-", "unix socket folder, uid-named, owner and mode checked"),
    ("src/util/genutil/TempStorage.C", '"/tmp"', "the fallback of systemTempDir itself"),
    ("src/viz/sgcommands/SGContainer.C", "/tmp/test.rgb", "test node of the legacy SG commands"),
    ("src/tdat/chemistry/DockFragmentIO.C", '"/tmp"', "still to be changed, with the docking work"),
    ("src/apps/builder/BuilderRefine.C", 'realUserPrefPath()) + "/tmp"', "a folder under the user's ECCE home, not the system /tmp"),
    ("src/dsm/dav/test/", "/tmp", "manual test programs, not built into ECCE"),
    ("src/dsm/xml/test/", "/tmp", "manual test programs"),
    ("src/dsm/edsiimpl/test/", "/tmp", "manual test programs"),
    ("src/util/genutil/test/", "/bin/", "manual test programs"),
]

def allowed(path, line):
    return any(path.startswith(f) and t in line for f, t, _ in ALLOW)

bad = []
for dp, _, fs in os.walk(os.path.join(ROOT, "src")):
    for f in fs:
        if not f.endswith((".C", ".H", ".cpp", ".h", ".cc")):
            continue
        full = os.path.join(dp, f)
        rel = os.path.relpath(full, ROOT)
        for n, line in enumerate(open(full, errors="replace"), 1):
            if line.lstrip().startswith(("//", "*", "/*")):
                continue
            if PAT.search(line) and not allowed(rel, line):
                bad.append("%s:%d: %s" % (rel, n, line.strip()))
for b in bad:
    print("literal path:", b)
print("literal_paths:", "FAIL" if bad else "ok")
sys.exit(1 if bad else 0)
