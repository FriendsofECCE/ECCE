#!/usr/bin/env python3
"""
FileEDSI, the data-storage backend that needs no Apache (#216).

    ./run_tests.py         build the driver and run it
    ./run_tests.py -v      echo the driver's own output

filedsiTest.C goes through EDSIFactory with a file:// URL against a
throwaway directory and checks metadata (the per-directory .ecce-meta
sidecar), append and ranged reads, and that copy, move and remove carry
the metadata with the resource.  No server of any kind is started.

Links the static libraries of the build tree in ECCE_TEST_BUILD (ctest sets
it); missing libraries there FAIL.  Run by hand without it, it falls back to
build-cmake and SKIPs if that is not built.  Exit status is 0 only if every
check passed (or the suite was skipped).
"""

import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, "tests"))
import buildtree  # noqa: E402

BUILD = buildtree.find()
LIBS = ["eccedsi", "eccexml", "eccetdat", "eccedock", "eccedav", "eccefaces",
        "eccecipc", "ecceutil", "eccecomm", "eccercmd"]


# SftpEDSI reaches RCommand, which brings libssh in where the build has it.
SSH_LIBS = (["-lssh"] if subprocess.run(["pkg-config", "--exists", "libssh"],
                                         capture_output=True).returncode == 0 else [])


def parse_types(lines):
    """(type, ext) pairs, lower-cased extensions."""
    pairs = set()
    for kind, exts in lines:
        for e in exts.split():
            pairs.add((kind, e.lower()))
    return pairs


def check_mime_table():
    """Every AddType in httpd.conf.ecce is in data/client/config/mimetypes
    and the reverse, so Apache and FileEDSI name a file the same way."""
    conf = open(os.path.join(REPO, "packaging", "dataserver",
                             "httpd.conf.ecce")).read().splitlines()
    apache = parse_types(
        m.groups() for m in (re.match(r"^\s*AddType\s+(\S+)\s+(.*\S)\s*$", l)
                             for l in conf) if m and m.group(2) != ".shtml")
    table = []
    for l in open(os.path.join(REPO, "data", "client", "config",
                               "mimetypes")).read().splitlines():
        if l.strip() and not l.startswith("#"):
            kind, _, exts = l.partition(" ")
            table.append((kind, exts))
    ours = parse_types(table)
    for what, diff in (("in httpd.conf.ecce but not in mimetypes", apache - ours),
                       ("in mimetypes but not in httpd.conf.ecce", ours - apache)):
        if diff:
            print("FAIL mime table: %s: %s" % (what, sorted(diff)))
            return False
    print("mime table: %d (type, extension) pairs agree" % len(ours))
    return True


def compile_url_driver(build, out):
    cmd = (["g++", "-O0", "-w", "-I", os.path.join(REPO, "include"), "-o", out,
            os.path.join(HERE, "urlTest.C"), "-L" + build]
           + ["-l" + l for l in LIBS] * 3 + ["-lxerces-c", *__import__("subprocess").run(["pkg-config", "--libs", "hdf5"], capture_output=True, text=True).stdout.split(), "-lmosquitto", "-lssl", "-lcrypto"] + SSH_LIBS)
    proc = subprocess.run(cmd, capture_output=True, text=True)
    if proc.returncode != 0:
        print("could not build urlTest against %s:\n%s" % (build, proc.stderr[-2000:]))
        return False
    return True


def run_url(driver, env, *args, **extra):
    e = dict(env)
    e.pop("ECCE_LOCAL_DATA", None)
    e.update(extra)
    p = subprocess.run([driver] + list(args), capture_output=True, text=True,
                       env=e, timeout=60)
    return p.returncode, p.stdout + p.stderr


def check_urls(state, env):
    """EcceURL and EDSIServerCentral: file:// answers, and http unchanged.

    ECCE_TEST_BASELINE_BUILD names a build made before the file:// work
    (the main checkout's build-cmake will do); with it, every answer for an
    http URL, and every answer at all with ECCE_LOCAL_DATA unset, must equal
    the baseline's."""
    ok = True
    new = os.path.join(state, "urlTest")
    if not compile_url_driver(BUILD, new):
        return False
    root = "/data/local"
    _, unset = run_url(new, env, "url")
    _, local = run_url(new, env, "url", ECCE_LOCAL_DATA=root)

    def line(text, url, fn):
        for l in text.splitlines():
            if l.startswith(url + " " + fn + " "):
                return l.split(" ", 2)[2]
        return None

    expect = [
        ("file:///data/local", "isSystemFolder", "1"),
        ("file:///data/local/", "isSystemFolder", "1"),
        ("file:///data/local/users", "isSystemFolder", "1"),
        ("file:///data/local/proj", "isSystemFolder", "0"),
        ("file:///data/localx", "isSystemFolder", "0"),
        ("file:///data/local/proj", "getEcceRoot", "[file:///data/local]"),
        ("file:///data/local", "getEcceRoot", "[file:///data/local]"),
        ("file:///data/localx", "getEcceRoot", "[]"),
        ("file:///elsewhere/proj", "getEcceRoot", "[]"),
    ]
    bad = 0
    for url, fn, want in expect:
        got = line(local, url, fn)
        if got != want:
            print("FAIL file:// with ECCE_LOCAL_DATA: %s %s = %r, want %r"
                  % (url, fn, got, want))
            bad += 1
    for l in unset.splitlines():
        if l.startswith("file://") and l.split(" ", 2)[2] not in ("0", "[]"):
            print("FAIL file:// with ECCE_LOCAL_DATA unset changed: " + l)
            bad += 1
    print("urlTest: %d file:// expectations, %d failed" % (len(expect), bad))
    ok = ok and bad == 0

    base = os.environ.get("ECCE_TEST_BASELINE_BUILD")
    if base and all(os.path.exists(os.path.join(base, "lib%s.a" % l)) for l in LIBS):
        old = os.path.join(state, "urlTestOld")
        if compile_url_driver(base, old):
            _, was = run_url(old, env, "url")
            same_unset = was == unset
            http = lambda t: [l for l in t.splitlines() if l.startswith("http")]
            same_http = http(was) == http(local)
            print("urlTest vs baseline %s: unset-env output identical: %s; "
                  "http answers with ECCE_LOCAL_DATA set identical: %s"
                  % (base, same_unset, same_http))
            ok = ok and same_unset and same_http
    else:
        print("urlTest: no ECCE_TEST_BASELINE_BUILD, http-unchanged comparison skipped")

    # EDSIServerCentral: local mode with no siteconfig at all, and the
    # unchanged default path against the repository's own DataServers.
    empty_home = os.path.join(state, "emptyhome")
    os.makedirs(empty_home, exist_ok=True)
    # ECCE_HOME with the data directory but, deliberately, no siteconfig.
    if not os.path.exists(os.path.join(empty_home, "data")):
        os.symlink(os.path.join(REPO, "data"), os.path.join(empty_home, "data"))
    data = os.path.join(state, "localdata")
    rc, out = run_url(new, env, "server", data, ECCE_HOME=empty_home,
                      ECCE_LOCAL_DATA=data)
    print(out.rstrip())
    ok = ok and rc == 0 and os.path.isdir(data)
    #  A new user with no preference gets a local folder; these server
    #  checks need a user who chose the data server (LocalData off).
    server_home = os.path.join(state, "serverhome")
    os.makedirs(os.path.join(server_home, ".ECCE"), exist_ok=True)
    with open(os.path.join(server_home, ".ECCE", "EcceGlobal"), "w") as f:
        f.write("LOCALDATA:\tfalse\n")
    on_server = dict(HOME=server_home, ECCE_REALUSERHOME=server_home)
    rc, out = run_url(new, env, "server-default", ECCE_HOME=REPO, **on_server)
    print(out.rstrip())
    ok = ok and rc == 0

    # Basis set library in a server session (#119): the installed one; the
    # server's for a site's own address or a client without a library.
    standard = "/Ecce/system/GaussianBasisSetLibrary"
    for name, path, installed in (("own", standard, True),
                                  ("site", "/Ecce/system/OurLibrary", False),
                                  ("none", standard, False)):
        home = os.path.join(state, "library-" + name)
        os.makedirs(os.path.join(home, "siteconfig"))
        os.makedirs(os.path.join(home, "data", "client"))
        os.symlink(os.path.join(REPO, "data", "client", "config"),
                   os.path.join(home, "data", "client", "config"))
        if name != "none":
            os.symlink(os.path.join(REPO, "data", "admin"),
                       os.path.join(home, "data", "admin"))
        url = "http://127.0.0.1:9" + path
        with open(os.path.join(home, "siteconfig", "DataServers"), "w") as f:
            f.write("<EcceData><EcceServer><Url>http://127.0.0.1:9/Ecce</Url>"
                    "<Desc>test</Desc></EcceServer><BasisSet>%s</BasisSet>"
                    "</EcceData>\n" % url)
        want = "file://" + home + "/data/admin/basissets" if installed else url
        rc, out = run_url(new, env, "library", want, ECCE_HOME=home, **on_server)
        print(name + ": " + out.rstrip())
        ok = ok and rc == 0

    # Help: from the install tree in every mode.
    hdata = os.path.join(state, "helpdata")
    web = os.path.join(hdata, "client", "WebHelp", "EcceHelp")
    os.makedirs(os.path.join(web, "gateway"))
    os.symlink(os.path.join(REPO, "data", "client", "config"),
               os.path.join(hdata, "client", "config"))
    for page in ("homepage.html", "gateway/overview_usingtools.html"):
        open(os.path.join(web, page), "w").close()
    keys = ["Gateway", "Gateway.ecceBtn", "Gateway.calcMgrIcon"]
    _, server = run_url(new, env, "help", *keys, ECCE_DATA=hdata,
                        ECCE_HELP="http://h:8096/", **on_server)
    _, localh = run_url(new, env, "help", *keys, ECCE_DATA=hdata,
                        ECCE_HELP="http://h:8096/", ECCE_LOCAL_DATA=root)
    want_local = ["Gateway file://%s/homepage.html" % web,
                  "Gateway.ecceBtn file://%s/gateway/overview_usingtools.html" % web,
                  # no calcmgr/overview.shtml in this tree: the home page
                  "Gateway.calcMgrIcon file://%s/homepage.html" % web]
    # Help comes from the install in every mode, a central server included.
    for label, got, want in (("server", server, want_local),
                             ("local", localh, want_local)):
        lines = got.strip().splitlines()
        good = lines == want
        print("%s help %s: %s" % ("PASS" if good else "FAIL", label,
                                  "" if good else "%r, want %r" % (lines, want)))
        ok = ok and good

    # The built help tree: in local mode every help.urls key must open a
    # file that exists.
    built = os.path.join(BUILD, "ecce-help-extracted", "EcceHelp")
    if os.path.isdir(built):
        real = os.path.join(state, "helpreal")
        os.makedirs(os.path.join(real, "client", "WebHelp"))
        os.symlink(built, os.path.join(real, "client", "WebHelp", "EcceHelp"))
        os.symlink(os.path.join(REPO, "data", "client", "config"),
                   os.path.join(real, "client", "config"))
        keys = []
        with open(os.path.join(REPO, "data", "client", "config", "help.urls")) as h:
            for l in h:
                if l.strip() and not l.startswith("#") and ":" in l:
                    keys.append(l.split(":", 1)[0].strip())
        _, out = run_url(new, env, "help", *keys, ECCE_DATA=real,
                         ECCE_HELP="http://h:8096/", ECCE_LOCAL_DATA=root)
        urls = [l.rsplit(" ", 1) for l in out.splitlines()]
        missing = ["%s %s" % (k, u) for k, u in urls
                   if not u.startswith("file://")
                   or not os.path.isfile(u[7:].split("#")[0])]
        good = not missing and len(keys) > 100
        print("%s help local, built tree: %d keys, %d not a file%s" % (
                  "PASS" if good else "FAIL", len(keys), len(missing),
                  "" if not missing else ": " + "; ".join(missing)))
        ok = ok and good
    return ok


def main():
    verbose = "-v" in sys.argv[1:]
    mime_ok = check_mime_table()
    if not mime_ok:
        return 1
    if not all(os.path.exists(os.path.join(BUILD, "lib%s.a" % l)) for l in LIBS):
        buildtree.missing("no built static libraries in %s (set ECCE_TEST_BUILD)"
                          % BUILD, status=0)
    state = tempfile.mkdtemp(prefix="filedsi.")
    try:
        env = dict(os.environ)
        env.setdefault("ECCE_HOME", REPO)
        home = os.path.join(state, "home")
        os.mkdir(home)
        env["ECCE_REALUSERHOME"] = home
        env["HOME"] = home
        env["ECCE_REALUSER"] = "tester"
        rc = 0
        # resourceTest runs twice: create, then re-open in a new process.
        for name, args in (("filedsiTest", []), ("resourceTest", ["create"]),
                           ("resourceTest", ["reopen"]),
                           ("resourceTest", ["summary"]), ("lockTest", []),
                           ("opsTest", []), ("homeTest", [])):
            driver = os.path.join(state, name)
            if not os.path.exists(driver):
                cmd = (["g++", "-O0", "-w", "-I", os.path.join(REPO, "include"),
                        "-o", driver, os.path.join(HERE, name + ".C"),
                        "-L" + BUILD] + ["-l" + l for l in LIBS] * 3
                       + ["-lxerces-c", *__import__("subprocess").run(["pkg-config", "--libs", "hdf5"], capture_output=True, text=True).stdout.split(), "-lmosquitto", "-lssl", "-lcrypto"] + SSH_LIBS)
                proc = subprocess.run(cmd, capture_output=True, text=True)
                if proc.returncode != 0:
                    print("could not build %s:\n%s" % (name, proc.stderr[-3000:]))
                    rc = 1
                    continue
            scratch = os.path.join(state, name + ".store")
            if not os.path.isdir(scratch):
                os.mkdir(scratch)
            if args == ["summary"]:
                calc = os.path.join(scratch, "proj-sum", "water-opt")
                shutil.rmtree(os.path.join(scratch, "proj-sum"),
                              ignore_errors=True)
                shutil.copytree(os.path.join(REPO, "tests", "apps", "fixtures",
                                             "calc-water-opt"), calc)
                shutil.copy(os.path.join(REPO, "tools", "screenshots", "data",
                                         "project.ecce-meta"),
                            os.path.join(scratch, "proj-sum", ".ecce-meta"))
            run_env = dict(env)
            if name == "homeTest":      # local mode: writes only in the home
                run_env["ECCE_LOCAL_DATA"] = scratch
                run_env["ECCE_SERVER_LOGIN"] = "tester"
            proc = subprocess.run([driver] + args + [scratch],
                                  capture_output=True, text=True, env=run_env,
                                  timeout=120)
            lines = proc.stdout.splitlines()
            bad = [l for l in lines if l.startswith("FAIL ")]
            if verbose or bad or proc.returncode != 0:
                print(proc.stdout + proc.stderr[-2000:])
            print("%s %s: %d checks, %d failed" %
                  (name, " ".join(args), sum(1 for l in lines
                             if l.startswith(("PASS ", "FAIL "))), len(bad)))
            if proc.returncode != 0 or bad:
                rc = 1
        if not check_urls(state, env):
            rc = 1
        # The data folder: which one a session uses, and moving it.
        proc = subprocess.run([sys.executable,
                               os.path.join(HERE, "localdata_test.py"), BUILD],
                              capture_output=True, text=True, timeout=300)
        bad = [l for l in proc.stdout.splitlines() if l.startswith(("FAIL", "SKIP"))]
        if verbose or bad or proc.returncode != 0:
            print(proc.stdout + proc.stderr[-2000:])
        print("localdata_test: %d checks, %d failed" % (
            proc.stdout.count("PASS ") + proc.stdout.count("FAIL "),
            proc.stdout.count("FAIL ")))
        if proc.returncode != 0:
            rc = 1
        return rc
    finally:
        shutil.rmtree(state, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
