"""Whole frames out of a trajectory the monitor follows while the job runs.

Each block is "#ECCE-FOLLOW <file> <offset>" and the lines added since the last
one, so a frame can be split between two blocks. The rest is kept in the job
store's scratch folder. Offset 0 starts over: the job store then replaces what
it has (Replace=yes in the .desc). The code's own script reads the frames.
"""
import os
import re
import subprocess
import sys

FRAME_END = re.compile(rb"^ECCE-TRAJ end[^\n]*\n", re.M)


def main(script):
    key = sys.argv[1] if len(sys.argv) > 1 else "."
    head, _, text = sys.stdin.buffer.read().replace(b"\r\n", b"\n").partition(b"\n")
    found = re.match(rb"#ECCE-FOLLOW .* (\d+)\s*$", head)
    if not found:
        return 0
    offset = int(found.group(1))
    state = os.path.join(key, "ecceLiveFrames")
    have, rest = 0, b""
    if offset:
        try:
            with open(state, "rb") as f:
                have, rest = int(f.readline()), f.read()
        except (OSError, ValueError):
            pass
        if offset > have:            # bytes were lost: from the next frame on
            rest = b""
            start = re.search(rb"^ECCE-TRAJ frame ", text, re.M)
            text, offset = (text[start.start():], offset + start.start()) if start else (b"", offset + len(text))
            have = offset
    rest += text[have - offset:]
    have = max(have, offset + len(text))
    ends = [m.end() for m in FRAME_END.finditer(rest)]
    cut = ends[-1] if ends else 0
    status = 0
    if cut:
        here = os.path.dirname(os.path.abspath(__file__))
        status = subprocess.run([sys.executable, os.path.join(here, script)] + sys.argv[1:],
                                input=rest[:cut]).returncode
    with open(state + ".new", "wb") as f:
        f.write(b"%d\n" % have + rest[cut:])
    os.replace(state + ".new", state)
    return status
