"""What a Details dialog written in Python does where wxPython is not
installed: ECCE's Windows and macOS packages, and Linux without python3-wxgtk4.0.
"""
import os
import socket
import subprocess
import sys

MESSAGE = ("The settings window %s is written in Python and needs wxPython, "
           "which is not installed.\n\n%s\n\nThe calculation and its stored "
           "settings are unchanged.")
HOW_LINUX = ("Install it with your system's packages: python3-wxgtk4.0 on "
             "Debian and Ubuntu, python3-wxpython4 on Fedora and RHEL.")
HOW_OTHER = ("ECCE for Windows and macOS does not include wxPython. Ask the "
             "author of this code pack for a window described in a .dlg file, "
             "which works everywhere.")


def program(name):
    home = os.environ.get("ECCE_HOME") or os.path.dirname(os.path.dirname(
        os.path.dirname(os.path.abspath(__file__))))
    path = os.path.join(home, "bin", name + (".exe" if os.name == "nt" else ""))
    return path if os.path.isfile(path) else None


def leave():
    """End this dialog: its .dlg form instead when there is one, else say why."""
    script, args = sys.argv[0], sys.argv[1:]
    dlg = os.path.splitext(script)[0] + ".dlg"
    native = program("ecce-dialog")
    if native and os.path.isfile(dlg):
        sys.exit(subprocess.call([native, dlg] + args))
    text = MESSAGE % (os.path.basename(script),
                      HOW_LINUX if sys.platform.startswith("linux") else HOW_OTHER)
    sys.stderr.write(text + "\n")
    if args[2:3] == ["NO_GUIValues"]:
        # The run without a window, for the defaults: there are none, and the
        # editor waits for this answer.
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            for line in ("#STARTED 0\n", "#INITIALIZED\n"):
                s.sendto(line.encode(), ("localhost", int(args[1])))
    elif args:
        box = program("msgdialog")
        if box:
            subprocess.call([box, "error", "ECCE", text])
    sys.exit(1)
