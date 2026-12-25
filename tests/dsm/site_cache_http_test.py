#!/usr/bin/env python3
"""SiteCache::refresh() over HTTP (#192): a normal, a login-protected, a
stalled, a trickling, an endless and an old server; never a question, never
long.

    site_cache_http_test.py PROGRAM        (tests/dsm/site_cache_refresh.C)
"""
import base64
import hashlib
import http.server
import os
import subprocess
import sys
import tempfile
import threading
import time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
LINE = "\t".join(["alfa", "alfa.example.org", "Generic", "Cluster", "x86",
                  "64:1", "ssh", ":ORCA", "MN"]) + "\n"
FILES = {"Machines": LINE, "alfa.Q": "one\n"}
WANT = "Basic " + base64.b64encode(b"ann:secret").decode()
mode = "normal"
asked = []
tried = []    # the Authorization headers that came


class Server(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        name = self.path.rsplit("/", 1)[1]
        asked.append(self.path)
        if self.headers.get("Authorization"):
            tried.append(self.headers["Authorization"])
        if mode == "redirect":
            self.send_response(302)
            self.send_header("Location", "http://localhost:%d%s"
                             % (self.server.server_address[1], self.path))
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        if mode == "login" and self.headers.get("Authorization") != WANT:
            self.send_response(401)
            self.send_header("WWW-Authenticate", 'Basic realm="ECCE"')
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        if mode == "stalled":
            time.sleep(12)
            return
        if mode == "old" or name not in list(FILES) + ["INDEX"]:
            self.send_response(404)
            self.send_header("Content-Length", "3")
            self.end_headers()
            self.wfile.write(b"no\n")
            return
        body = FILES.get(name) or "".join(
            "%s  %s\n" % (hashlib.sha256(t.encode()).hexdigest(), n)
            for n, t in sorted(FILES.items()))
        self.send_response(200)
        size = 10 ** 9 if mode in ("endless", "trickling") else len(body)
        self.send_header("Content-Length", str(size))
        self.end_headers()
        try:
            self.wfile.write(body.encode())
            stop = time.time() + 12
            while mode in ("endless", "trickling") and time.time() < stop:
                self.wfile.write(b"#" * 1500)
                if mode == "trickling":
                    time.sleep(0.2)
        except OSError:
            pass


def main():
    global mode
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Server)
    server.daemon_threads = True
    threading.Thread(target=server.serve_forever, daemon=True).start()
    port = server.server_address[1]
    top = tempfile.TemporaryDirectory(prefix="site-http-")
    remote = top.name + "/.ECCE/RemoteServer"
    os.makedirs(remote)
    with open(ROOT + "/siteconfig/DataServers") as f:
        text = f.read()
    import re
    with open(remote + "/DataServers", "w") as f:
        f.write(re.sub("https?://[^:/]*:[0-9]*/Ecce",
                       "http://127.0.0.1:%d/Ecce" % port, text))
    cache = top.name + "/.ECCE/server/127.0.0.1_%d/site" % port
    env = {"PATH": os.environ["PATH"], "HOME": top.name, "ECCE_HOME": ROOT,
           "ECCE_REALUSERHOME": top.name, "ECCE_REALUSER": "ann",
           "ECCE_SESSION_ID": "0123456789abcdef", "ECCE_REMOTE_SERVER": "1",
           "ECCE_REMOTE_DIR": remote}
    bad = 0

    def run(what, expect, limit=2.0, login=False, **more):
        nonlocal bad
        del asked[:]
        args = login or []
        t = time.time()
        r = subprocess.run([sys.argv[1]] + args, env=dict(env, **more), timeout=60,
                           stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, universal_newlines=True)
        t = time.time() - t
        try:
            with open(cache + "/alfa.Q") as f:
                got = f.read()
        except OSError:
            got = None
        ok = r.returncode == 0 and got == expect and t < limit
        print("%s  %s (%.1f s)" % ("ok  " if ok else "FAIL", what, t))
        if not ok:
            bad += 1
            print("      rc %s, alfa.Q %r, asked %s\n      %s"
                  % (r.returncode, got, asked[:6], r.stdout[-400:]))

    mode = "old"
    run("a server without INDEX", None)
    mode = "redirect"
    run("a redirect is not followed", None)
    if len(asked) != 1:
        bad += 1
        print("FAIL  asked for %s" % asked)
    mode = "login"
    run("a login is needed and there is none", None)
    del tried[:]
    run("a login for another server only", None,
        login=["ann", "secret", "http://127.0.0.1:%d/Ecce/" % (port + 1)])
    if tried:
        bad += 1
        print("FAIL  the password of another server was sent")
    run("a wrong password", None,
        login=["ann", "wrong", "http://127.0.0.1:%d/Ecce/" % port])
    if len(tried) != 1:
        bad += 1
        print("FAIL  a wrong password was tried %d times" % len(tried))
    run("the session's login is used", "one\n",
        login=["ann", "secret", "http://127.0.0.1:%d/Ecce/" % port])
    FILES["alfa.Q"] = "two\n"
    for mode in ("stalled", "trickling", "endless"):
        run("a server that is %s" % mode, "one\n", limit=9.0)
    mode = "normal"
    run("a changed queue", "two\n")
    if asked != ["/Ecce/system/siteconfig/INDEX", "/Ecce/system/siteconfig/alfa.Q"]:
        bad += 1
        print("FAIL  asked for %s" % asked)
    server.shutdown()
    server.server_close()
    FILES["alfa.Q"] = "three\n"
    run("no server", "two\n")
    top.cleanup()
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
