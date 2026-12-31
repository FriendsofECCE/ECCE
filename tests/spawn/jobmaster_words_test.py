#!/usr/bin/env python3
"""eccejobmaster starts the job store with its words as they are, also when
ECCE, the job folder and the job id hold what a shell would expand (#415).
jobmaster_words_test.py ECCEJOBMASTER SCRATCH"""
import os
import shutil
import subprocess
import sys

failures = 0


def check(ok, what):
    global failures
    print(("ok   " if ok else "FAIL ") + what)
    if not ok:
        failures += 1
    return ok


master, scratch = sys.argv[1], sys.argv[2]
shutil.rmtree(scratch, ignore_errors=True)
home = os.path.join(scratch, 'ECCE $HOME "q" it\'s `x`')
job = os.path.join(scratch, 'job $(x) "q" it\'s ;')
os.makedirs(os.path.join(home, "bin"))
os.makedirs(job)
words = os.path.join(scratch, "words.txt")
store = os.path.join(home, "bin", "eccejobstore")
with open(store, "w") as f:
    f.write('#!/bin/sh\n'
            'for a in "$@"; do printf \'[%s]\\n\' "$a"; done >> "$ECCE_TEST_WORDS"\n'
            'echo store-out; echo store-err >&2\n'
            'exit 0\n')
os.chmod(store, 0o755)
conf = os.path.join(job, "eccejobstore.conf")
open(conf, "w").close()

job_id = "it's 1; $(touch pwned) `touch pwned`"
env = dict(os.environ, ECCE_HOME=home, ECCE_TEST_WORDS=words,
           ECCE_REALUSERHOME=os.path.join(scratch, "user"))
env.pop("ECCE_JOB_LOGMODE", None)
r = subprocess.run([master, "-pipe", os.devnull, "-remoteDir", "/r d",
                    "-calcURL", "http://localhost/it's", "-restartTries", "1",
                    "-jobId", job_id, "-configFile", conf],
                   cwd=job, env=env, timeout=90,
                   stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
check(r.returncode == 0, "eccejobmaster ends with 0 (%d): %s"
      % (r.returncode, r.stdout.decode(errors="replace")[-300:]))
got = open(words).read().split("\n") if os.path.exists(words) else []
check(got[:5] == ["[-jobId]", "[%s]" % job_id, "[-configFile]", "[%s]" % conf, "[-pipe]"],
      "the store gets each word as it is: %r" % got[:5])
check(len(got) > 6 and got[6] == "", "a pipe name and nothing else follow: %r" % got[5:])
log = os.path.join(job, "eccejobstore.log")
text = open(log).read() if os.path.exists(log) else ""
check("store-out" in text and "store-err" in text,
      "standard output and error go into eccejobstore.log: %r" % text)
check(not os.path.exists(os.path.join(job, "pwned")), "nothing in a word was run")
shutil.rmtree(scratch, ignore_errors=True)
print("FAILED" if failures else "PASSED")
sys.exit(1 if failures else 0)
