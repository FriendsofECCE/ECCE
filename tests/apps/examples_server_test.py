#!/usr/bin/env python3
"""Opening an example set when the calculations are on a data server (#193,
#569): two users of one server at the same time, each in their own folder.

    tests/apps/examples_server_test.py

open      both have every calculation, whole, with its properties, and nothing
          under a working name ("-example-new") is left
cut off   a calculation is missing, half of it is there under the working
          name, one is an older copy and one was run again: the next start
          adds, replaces and keeps, and the other user's folder is as it was

Same installed tree and isolation as run_tests.py (ECCE_TEST_HOME). Exit 77
(skip) without an install, a data server or Xvfb.
"""
import base64
import glob
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
import xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps        # noqa: E402
import fixture     # noqa: E402
import run_tests   # noqa: E402
from examples_preparsed_test import VOLATILE   # noqa: E402
from examples_topup_test import EXAMPLES, exampleSetVersion   # noqa: E402

SET, PROJECT = "getting-started", "Examples/Getting_Started"
SECOND = "seconduser"
STALE, RERUN, GONE = "ethanol", "methane", "ammonia"
ECCE = "http://www.emsl.pnl.gov/ecce"
# s for a set of six calculations, two users at once.  The server syncs a
# property file to disk for each of some 250 requests a user: over half a
# second each on a hard disk that is busy with something else.
LIMIT = 300
FOLDER_WRITES = 8     # property requests on a calculation's own folder
STORED = {os.path.basename(os.path.dirname(p)): os.path.dirname(p) for p in
          glob.glob(os.path.join(EXAMPLES, SET, "*", "stored", "*",
                                 ".ecce-meta"))}


def dav(user, method, path, body=None, **headers):
    """The reply's text, None if the server refuses."""
    url = "http://localhost:%d/Ecce/users/%s/%s" % (
        fixture.dataserverPort(), user, urllib.parse.quote(path))
    login = "%s:%s" % (user, fixture.passwordFor(user))
    request = urllib.request.Request(
        url, method=method, data=body.encode() if body else None,
        headers=dict(headers, Authorization="Basic " + base64.b64encode(
            login.encode()).decode()))
    if body:
        request.add_header("Content-Type", "text/xml")
    try:
        with urllib.request.urlopen(request, timeout=30) as reply:
            return reply.read().decode("utf-8", "replace")
    except (urllib.error.URLError, OSError):
        return None


def props(user, path):
    """{name without namespace: value} of ECCE's own properties, or None."""
    text = dav(user, "PROPFIND", path + "/", Depth="0")
    if text is None:
        return None
    # ECCE's namespace holds a colon more than its names say.
    return {e.tag.split("}")[1]: (e.text or "") for e in ET.fromstring(text).iter()
            if e.tag.startswith("{" + ECCE)}


def setProps(user, path, **values):
    body = ('<?xml version="1.0"?><D:propertyupdate xmlns:D="DAV:" '
            'xmlns:e="%s:"><D:set><D:prop>%s</D:prop></D:set>'
            '</D:propertyupdate>' % (ECCE, "".join(
                "<e:%s>%s</e:%s>" % (k, v, k) for k, v in values.items())))
    reply = dav(user, "PROPPATCH", path + "/", body)
    if reply is None or "200 OK" not in reply:
        raise RuntimeError("cannot set %s of %s" % (sorted(values), path))


def onDisk(user, path=PROJECT):
    return os.path.join(fixture.stateDir(), "htdocs", "Ecce", "users", user,
                        path)


def snapshot(folder):
    """{file: (time, size)}, the server's own property files included."""
    out = {}
    for base, _dirs, files in os.walk(folder):
        for name in files:
            path = os.path.join(base, name)
            st = os.stat(path)
            out[os.path.relpath(path, folder)] = (st.st_mtime_ns, st.st_size)
    return out


def shippedStamp(calc):
    with open(os.path.join(os.path.dirname(STORED[calc]), "stamp")) as f:
        return f.readline().strip()


def shippedProps(calc):
    """The plain ones: markup comes back from the server written anew."""
    out = {}
    with open(os.path.join(STORED[calc], ".ecce-meta"),
              errors="replace") as f:
        for line in f:
            part = line.rstrip("\n").split("\t")
            if part[0] == "." and part[1].startswith(ECCE + ":"):
                name = part[1].rsplit(":", 1)[1]
                if name not in VOLATILE and not re.search(r"[<&\\%]", part[-1]):
                    out[name] = part[-1]
    return out


def files(folder):
    """{relative name: size}, a shipped X.gz as X with its unpacked size."""
    out = {}
    for base, dirs, names in os.walk(folder):
        dirs[:] = [d for d in dirs if d != ".DAV"]
        for name in names:
            path = os.path.join(base, name)
            rel = os.path.relpath(path, folder)
            if name == ".ecce-meta":
                continue
            size = os.path.getsize(path)
            if folder in STORED.values() and rel.endswith(".gz"):
                rel = rel[:-3]
                with open(path, "rb") as f:
                    f.seek(-4, 2)
                    size = int.from_bytes(f.read(4), "little")
            out[rel] = size
    return out


def finished(user):
    return ((props(user, PROJECT) or {}).get("exampleSet") ==
            exampleSetVersion())


def whole(user, stage, bad, but=()):
    """Every calculation is there as shipped, and nothing else."""
    folder = onDisk(user)
    there = sorted(n for n in os.listdir(folder) if n != ".DAV") \
        if os.path.isdir(folder) else []
    if there != sorted(STORED):
        bad.append("%s: %s has %s" % (stage, user, there))
    if not finished(user):
        bad.append("%s: the set of %s is not marked complete" % (stage, user))
    for calc in set(there) & set(STORED) - set(but):
        have = props(user, PROJECT + "/" + calc) or {}
        if have.get("exampleStamp") != shippedStamp(calc):
            bad.append("%s: %s/%s has the stamp %r"
                       % (stage, user, calc, have.get("exampleStamp")))
        if "exampleUnfinished" in have:
            bad.append("%s: %s/%s is marked unfinished" % (stage, user, calc))
        wrong = [k for k, v in shippedProps(calc).items()
                 if have.get(k, "").strip() != v.strip()]
        if wrong:
            bad.append("%s: %s/%s lost or changed %s"
                       % (stage, user, calc, sorted(wrong)))
        mine, shipped = files(os.path.join(folder, calc)), files(STORED[calc])
        missing = [n for n in shipped if mine.get(n) != shipped[n]]
        if missing:
            bad.append("%s: %s/%s: missing or cut: %s"
                       % (stage, user, calc, sorted(missing)[:5]))


def folderWrites(user, calc):
    """The property requests on the folder of a calculation being copied."""
    url = "/users/%s/%s/%s-example-new" % (user, PROJECT, calc)
    with open(os.path.join(fixture.stateDir(), "logs", "access_log")) as f:
        return len(re.findall(r'"PROPPATCH \S*%s/? ' % re.escape(url),
                              f.read()))


def organizer(display, user, ready, env, out):
    # The two users share this Unix account, so the second start would only
    # raise the first one's window.
    env = dict(env, ECCE_MULTIPLE_INSTANCES="1")
    auth = fixture.authFile(os.path.join(fixture.stateHome(), ".ECCE",
                                         "auth-%s.pipe" % user), user=user)
    out[user] = apps.run(display, "organizer", windowTimeout=60, settle=LIMIT,
                         ready=ready, args=("-pipe", auth),
                         env=dict(env, ECCE_REALUSER=user))


def case(display, results):
    results.checks += 1
    first, bad, logs = fixture.realUser(), [], {}
    subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-dataserver-adduser"),
                    "-b", SECOND, fixture.passwordFor(SECOND), "Second", "User"],
                   stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT,
                   timeout=60)
    work = tempfile.mkdtemp(prefix="exsrv-", dir=fixture.stateHome())
    script = os.path.join(work, "commands")
    with open(script, "w") as f:
        f.write("examples %s\n" % SET)

    # open: both at once
    started = time.time()
    both = [threading.Thread(target=organizer, args=(
        display, user, lambda: finished(first) and finished(SECOND),
        {"ECCE_TEST_ORGANIZER": script}, logs)) for user in (first, SECOND)]
    for t in both:
        t.start()
    for t in both:
        t.join()
    print("      open: %.0f s" % (time.time() - started))
    for user in (first, SECOND):
        whole(user, "open", bad)
        if user not in logs or logs[user].crashed:
            bad.append("open: the Organizer of %s crashed" % user)
        for calc in sorted(STORED):
            count = folderWrites(user, calc)
            if not 0 < count <= FOLDER_WRITES:
                bad.append("open: %s/%s: %d property requests on the folder"
                           % (user, calc, count))
    if bad:
        results.fail("examples on a data server", "; ".join(bad))
        for result in logs.values():
            print(run_tests._tail(result.log or "", 20))
        return

    # cut off: the next start finishes it
    dav(first, "DELETE", PROJECT + "/" + GONE + "/")
    dav(first, "MKCOL", PROJECT + "/" + GONE + "-example-new/")
    setProps(first, PROJECT + "/" + GONE + "-example-new",
             exampleUnfinished="1")
    prop = sorted(n for n in os.listdir(onDisk(first, PROJECT + "/" + STALE +
                                               "/Props")) if n != ".DAV")[0]
    dav(first, "DELETE", "%s/%s/Props/%s" % (PROJECT, STALE, prop))
    # An older copy has no fingerprint; with this one's, the removed file
    # would be the user's change and the copy kept.
    setProps(first, PROJECT + "/" + STALE, exampleStamp="1 0 0",
             exampleFingerprint="")
    # Already named to the user as kept, so the snapshot sees only the copy.
    setProps(first, PROJECT + "/" + RERUN, exampleStamp="1 0 0",
             job_jobid="4711", launch_machine="cluster",
             exampleKept=shippedStamp(RERUN))
    setProps(first, PROJECT, exampleSet="unfinished")
    before = {"the calculation that was run again":
              (onDisk(first, PROJECT + "/" + RERUN), None),
              "the other user's folder": (onDisk(SECOND), None)}
    before = {k: (p, snapshot(p)) for k, (p, _) in before.items()}
    prefs = os.path.join(fixture.stateHome(), ".ECCE", "Organizer")
    with open(prefs, "w") as f:
        f.write("Organizer.ExampleSet:\t%s\n" % exampleSetVersion())
    started = time.time()
    organizer(display, first, lambda: finished(first),
              {"ECCE_NO_EXAMPLE_IMPORT": ""}, logs)
    print("      cut off: %.0f s" % (time.time() - started))
    log = logs[first].log or ""
    whole(first, "cut off", bad, but=(RERUN,))
    if logs[first].crashed or logs[first].returncode in (134, 139):
        bad.append("cut off: the Organizer crashed (%s)" % (logs[first].note or
                                                           logs[first].signalName))
    if not re.search(r"example kept: %s \(it was run\)" % RERUN, log):
        bad.append("cut off: the log does not say that %s is kept" % RERUN)
    for what, (path, old) in before.items():
        if snapshot(path) != old:
            bad.append("cut off: %s was changed" % what)
    shutil.rmtree(work, ignore_errors=True)
    if bad:
        results.fail("examples on a data server", "; ".join(bad))
        print("\n".join(l for l in log.splitlines() if "xample" in l)[-3000:])


def main():
    run_tests.checkApp = lambda display, name, results, verbose=False: \
        case(display, results)
    sys.argv = [sys.argv[0], "--app", "organizer"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
