#!/usr/bin/env python3
"""The client's cache of the central server's site settings (#192).

    site_cache_test.py [--driver PROGRAM]

Without --driver the driver is compiled here (g++ and OpenSSL, a few
seconds).  The published folder is made by packaging/dataserver/
ecce-site-publish itself, so the INDEX format is the server's own.
"""
import argparse
import hashlib
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
LINE = "\t".join(["%s", "%s.example.org", "Generic", "Cluster", "x86",
                  "64:1", "ssh", ":ORCA", "MN"]) + "\n"
failures = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what)
    if not ok:
        failures.append(what)


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write(text)


def read(path):
    with open(path) as f:
        return f.read()


def names(folder):
    return sorted(os.listdir(folder)) if os.path.isdir(folder) else None


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--driver")
    driver = p.parse_args().driver
    tmp = tempfile.TemporaryDirectory(prefix="site-cache-")
    top = tmp.name
    if not driver:
        driver = top + "/driver"
        subprocess.check_call(
            [os.environ.get("CXX", "g++"), "-std=c++17", "-Wall", "-I", ROOT + "/include",
             ROOT + "/tests/dsm/site_cache_driver.C",
             ROOT + "/src/dsm/edsiimpl/SiteCacheStore.C", "-lcrypto", "-o", driver])

    site, pub = top + "/ecce/siteconfig", top + "/pub"
    cache = top + "/home/.ECCE/server/host_8096/site"

    def publish():
        subprocess.check_call(
            ["bash", ROOT + "/packaging/dataserver/ecce-site-publish", pub],
            env=dict(os.environ, ECCE_HOME=top + "/ecce"))

    def update(where=cache, source=pub, fail=""):
        out = subprocess.run([driver, where, source, fail], check=True,
                             stdout=subprocess.PIPE, universal_newlines=True)
        result, why, asked = out.stdout.split("\n")[:3]
        return result, why, asked.split()

    # A server without INDEX: nothing appears.
    os.makedirs(pub)
    check(update()[0] == "NOT_PUBLISHED" and names(cache) is None,
          "a server without INDEX leaves no cache")

    write(site + "/Machines", "# list\n" + LINE % ("alfa", "alfa"))
    write(site + "/Queues", "alfa: batch\n")
    write(site + "/alfa.Q", "one\n")
    write(site + "/CONFIG.alfa", "shell: sh\n")
    write(site + "/CONFIG.localhost", "shell: never\n")
    write(site + "/submit.site", "x\n")
    publish()

    # Interrupted the first time: no half cache, and nothing fetched twice.
    r = update(fail="Machines")
    check(r[0] == "FAILED" and names(cache) is None,
          "an interrupted first fetch leaves no cache")
    first = [n for n in r[2] if n not in ("INDEX", "Machines")]
    r = update()
    check(r[0] == "UPDATED" and first and not set(first) & set(r[2]),
          "the next start fetches only what is missing")
    check(names(cache) == ["CONFIG.alfa", "INDEX", "Machines", "Queues",
                           "alfa.Q", "submit.site"],
          "the published files are there, CONFIG.localhost is not")
    r = update()
    check(r[0] == "UNCHANGED" and r[2] == ["INDEX"],
          "an unchanged server costs one request")

    # The administrator changes a queue and removes a CONFIG file.
    write(site + "/alfa.Q", "two\n")
    os.remove(site + "/CONFIG.alfa")
    publish()
    before = read(cache + "/alfa.Q")
    r = update(fail="alfa.Q")
    check(r[0] == "FAILED" and before == read(cache + "/alfa.Q") and
          "CONFIG.alfa" in names(cache), "offline: the cache is as it was")
    r = update()
    check(r[0] == "UPDATED" and r[2] == ["INDEX", "alfa.Q"] and
          read(cache + "/alfa.Q") == "two\n" and "CONFIG.alfa" not in names(cache),
          "a changed queue arrives alone, a removed file goes")
    check(not os.path.exists(cache + ".part"), "no working folder is left")

    # A damaged cache repairs itself; a link in it is replaced, not followed.
    outside = top + "/outside"
    write(outside, "mine\n")
    os.remove(cache + "/alfa.Q")
    os.symlink(outside, cache + "/alfa.Q")
    r = update()
    check(r[0] == "UPDATED" and read(outside) == "mine\n" and
          not os.path.islink(cache + "/alfa.Q"), "a link is replaced, not followed")

    # A hostile or damaged server.
    good = {n: read(cache + "/" + n) for n in names(cache)}

    def hostile(what, files, extra="", expect="FAILED"):
        bad = tempfile.mkdtemp(dir=top)
        index = "# x\n"
        for name, text in files.items():
            write(bad + "/" + name, text)
            index += "%s  %s\n" % (hashlib.sha256(text.encode()).hexdigest(), name)
        write(bad + "/INDEX", index + extra)
        r = update(source=bad)
        same = names(cache) == sorted(good) and all(
            read(cache + "/" + n) == t for n, t in good.items())
        check(r[0] == expect and (same or expect != "FAILED"), what)
        return r

    ok = {"Machines": LINE % ("evil", "evil")}
    zero = "0" * 64 + "  "
    for name in ("../CONFIG.x", "/etc/x.Q", "C:x.Q", "a\\b.Q", "..", ".x.Q",
                 "CONFIG.a/../../x", "CONFIG.x ", "-x.Q", "CONFIG.x."):
        r = hostile("refused: %r" % name, ok, zero + name + "\n")
        check(r[2] == ["INDEX"], "  and nothing more is asked for")
    hostile("a line that is no entry", ok, "<html>\n")
    hostile("an INDEX without Machines", {"Queues": "x\n"})
    hostile("an incomplete machine line", {"Machines": "evil\tevil\n"})
    hostile("a file too large", dict(ok, **{"big.Q": "x" * (1024 * 1024 + 1)}))
    hostile("an INDEX too large", ok, "#" * (256 * 1024) + "\n")
    hostile("a file that is not what INDEX says", ok, zero + "Machines2.Q\n")
    bad = tempfile.mkdtemp(dir=top)
    write(bad + "/Machines", LINE % ("evil", "evil"))
    write(bad + "/INDEX", zero + "Machines\n")
    r = update(source=bad)
    check(r[0] == "FAILED" and read(cache + "/Machines") == good["Machines"],
          "a file with another hash is not taken")
    r = hostile("other files are ignored", ok, zero + "DataServers\n" + zero + "NUL.Q\n"
                + zero + "localhost.Q\n" + zero + "run.sh\n", expect="UPDATED")
    check(set(r[2]) <= {"INDEX", "Machines"}, "  and not asked for")
    # The cache folder: the user's own, no link, closed to others.
    if os.name != "nt":
        other = top + "/other"
        update(where=other + "/s/k/site")
        check(os.stat(other + "/s/k/site").st_mode & 0o77 == 0 and
              os.stat(other + "/s/k").st_mode & 0o77 == 0,
              "nobody else can read or write the cache")
        os.chmod(other + "/s/k/site", 0o777)
        update(where=other + "/s/k/site")
        check(os.stat(other + "/s/k/site").st_mode & 0o77 == 0,
              "a cache open to others is closed")
        for what in ("site", "site.part"):
            write(top + "/precious/letter", "dear\n")
            os.makedirs(top + "/link-" + what + "/s/k")
            os.symlink(top + "/precious", top + "/link-" + what + "/s/k/" + what)
            r = update(where=top + "/link-" + what + "/s/k/site")
            check(r[0] == "FAILED" and names(top + "/precious") == ["letter"],
                  "%s as a link is refused and nothing behind it touched" % what)
    for text, good in (("frontendMachine: gate.example.org\n", True),
                       ("frontendMachine { gate }\n", True),
                       ("FrontendMachine: a$(id)\n", False),
                       ("frontendMachine {\n-oX=y\n}\n", False),
                       ("frontendMachine -oX=y\n", False)):
        write(site + "/CONFIG.alfa", text)
        publish()
        check((update()[0] != "FAILED") == good, "gateway %r" % text.strip())

    tmp.cleanup()
    print("%d failure(s)" % len(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
