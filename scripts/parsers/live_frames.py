"""Whole frames out of a trajectory the monitor follows while the job runs.

Each block is "#ECCE-FOLLOW <file> <offset>" and the lines added since the last
one, so a frame can be split between two blocks. The rest is kept in the job
store's scratch folder. Offset 0 starts over: the job store then replaces what
it has (Replace=yes in the .desc). The code's own script reads the frames.

loop() is the other half: the part of a job script that adds them.
"""
import os
import re
import subprocess
import sys

FRAME_END = re.compile(rb"^ECCE-TRAJ end[^\n]*\n", re.M)


FOLDER = os.path.dirname(os.path.abspath(sys.argv[0]))      # a code pack's own, when it is one

# Every n-th new frame of a growing trajectory is added to ecce-live-traj.txt:
# the same frames as at the end if the run takes its planned length, fewer if
# they would not fit in 10 MB. Only what is new is read, and only whole frames.
LOOP = r"""ecceLive() {
  [ -s @file@ ] || return 0
  liveNew=0; liveFrames=0; liveEvery=0
  [ ! -s ecce-live-traj.state ] || read liveNew liveFrames liveEvery < ecce-live-traj.state
  if [ "$liveFrames" -eq 0 ]; then
    @ready@ || return 0
    { @head@
    } > ecce-live-traj.txt
  fi
  liveSize=$(wc -c < @file@)
  liveUsed=$(wc -c < ecce-live-traj.txt)
  tail -c +$((liveNew + 1)) @file@ | LC_ALL=C awk -v from="$liveNew" -v size="$liveSize" -v i="$liveFrames" \
    -v every="$liveEvery" -v used="$liveUsed" -v planned="$livePlanned" '
    BEGIN { limit = 10000000; at = from }
    { at += length($0) + 1; if (at > size) exit
      n++; bytes += length($0) + 1; if (!i || i % every == 0) line[n] = $0 }
    n == @countLine@ { last = $1 + @extra@ }
    n >= @countLine@ && n == last {
      if (!i) {
        every = planned > 101 ? int((planned - 2) / 100) + 1 : 1
        while (planned / every * bytes > limit - used && every < planned) every++
      }
      if (i % every == 0 && used + bytes <= limit) {
        used += bytes
        for (k = 1; k <= n; k++) print line[k]
        print "ECCE-TRAJ end"
      }
      i++; done = at; n = bytes = 0
    }
    END { if (done) printf "%.0f %d %d\n", done, i, every > "ecce-live-traj.next" }' > ecce-live-traj.new
  # The state names the frames only once they are in the file.
  cat ecce-live-traj.new >> ecce-live-traj.txt
  [ ! -f ecce-live-traj.next ] || mv -f ecce-live-traj.next ecce-live-traj.state
}
livePlanned=$(@planned@)
rm -f ecce-live-traj.txt ecce-live-traj.state ecce-live-traj.new ecce-live-traj.next
me=$$
# Told to stop, it finishes the command it is at and leaves no sleep behind.
( trap 'kill $! 2>/dev/null; exit' TERM
  while kill -0 $me 2>/dev/null; do sleep "${ECCE_LIVE_SECONDS:-30}" & wait $!; ecceLive; done ) < /dev/null > /dev/null 2>&1 &
livePid=$!
"""

# The status of the run stays $?.
STOP = """liveStatus=$?
kill $livePid 2>/dev/null; wait $livePid 2>/dev/null
rm -f ecce-live-traj.state ecce-live-traj.new ecce-live-traj.next
(exit "$liveStatus")
"""


def loop(**parts):
    """LOOP for a code; the program and STOP follow it in the job script.
    file: the trajectory; countLine: the line of a frame with the number of
    atoms; extra: the lines a frame has besides them; planned: a command that
    prints the number of frames of the whole run; ready: a command that is true
    when head, which prints what the parse script needs first, can run."""
    text = LOOP
    for name, value in parts.items():
        text = text.replace('@%s@' % name, str(value))
    return text


def parse(script, text):
    return subprocess.run([sys.executable, os.path.join(FOLDER, script)] + sys.argv[1:],
                          input=text, stdout=subprocess.PIPE)


def history(script, state, offset, text):
    """For a script that carries something from frame to frame: it gets all of
    the text again, and what it printed before is left out."""
    have, cut, printed, before = 0, 0, 0, b""
    if offset:
        try:
            with open(state, "rb") as f:
                have, cut, printed = [int(n) for n in f.readline().split()]
                before = f.read()
        except (OSError, ValueError):
            pass
        if offset > have:            # bytes were lost: the end of the job brings all frames
            return 0
    before += text[have - offset:]
    have = max(have, offset + len(text))
    ends = [m.end() for m in FRAME_END.finditer(before)]
    status = 0
    if ends and ends[-1] > cut:
        cut = ends[-1]
        done = parse(script, FRAME_END.sub(b"", before[:cut]))
        status = done.returncode
        sys.stdout.buffer.write(done.stdout[printed:])
        printed = len(done.stdout)
    save(state, b"%d %d %d\n" % (have, cut, printed) + before)
    return status


def save(state, text):
    with open(state + ".new", "wb") as f:
        f.write(text)
    os.replace(state + ".new", state)


def main(script, carries=False):
    key = sys.argv[1] if len(sys.argv) > 1 else "."
    head, _, text = sys.stdin.buffer.read().replace(b"\r\n", b"\n").partition(b"\n")
    found = re.match(rb"#ECCE-FOLLOW .* (\d+)\s*$", head)
    if not found:
        return 0
    offset = int(found.group(1))
    state = os.path.join(key, "ecceLiveFrames")
    if carries:
        return history(script, state, offset, text)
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
        done = parse(script, rest[:cut])
        status = done.returncode
        sys.stdout.buffer.write(done.stdout)
    save(state, b"%d\n" % have + rest[cut:])
    return status
