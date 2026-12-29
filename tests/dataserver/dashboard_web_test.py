#!/usr/bin/env python3
"""The ECCE server web dashboard's request handling (#1604).

Drives ecce_server_tui.web in-process on an ephemeral loopback port with a
stub AdminService: the token and the Host check guard every API call,
errors come back as JSON, nothing changes without the token, a client that
stops sending is dropped, and a connection from another Unix user is
refused before it reaches a handler thread.
"""
import http.client
import json
import os
import socket
import subprocess
import sys
import threading
import time
from http.server import ThreadingHTTPServer

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "packaging", "dataserver", "tui"))

from ecce_server_tui import web  # noqa: E402

TOKEN = "test-token-123"
failures = []


def check(ok, what, detail=""):
    print(("ok    " if ok else "FAIL  ") + what + ("" if ok else "  " + str(detail)))
    if not ok:
        failures.append(what)


class StubService:
    """Answers every AdminService call; records the calls that change things."""

    def __init__(self):
        self.calls = []
        self.fail_with = None

    def __getattr__(self, name):
        def method(*args, **kwargs):
            if name.startswith(("create_", "update_", "save_", "set_")):
                self.calls.append(name)
                if self.fail_with is not None:
                    raise self.fail_with
                return {"name": "x", "username": "x"}
            if name == "get_status":
                return {"ok": True, "running": True, "tlsEnabled": False,
                        "listening": [], "message": ""}
            return []
        return method


def start(service, **kwargs):
    if hasattr(web, "make_server"):
        server = web.make_server(service, TOKEN, port=0, **kwargs)
    else:
        server = ThreadingHTTPServer(("127.0.0.1", 0), web.make_handler(service, TOKEN))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server


def request(port, method, path, body=None, headers=None, token=True):
    conn = http.client.HTTPConnection("127.0.0.1", port, timeout=10)
    hdrs = dict(headers or {})
    if token:
        hdrs.setdefault("Authorization", f"Bearer {TOKEN}")
    conn.request(method, path, body=body, headers=hdrs)
    resp = conn.getresponse()
    data = resp.read()
    conn.close()
    try:
        parsed = json.loads(data)
    except ValueError:
        parsed = None
    return resp.status, resp.getheader("Content-Type", ""), parsed


def json_error(status, ctype, parsed, want):
    return (status == want and ctype.startswith("application/json")
            and isinstance(parsed, dict) and bool(parsed.get("error")))


def main():
    svc = StubService()
    server = start(svc)
    port = server.server_address[1]
    try:
        st, ct, body = request(port, "GET", "/api/users")
        check(st == 200 and body == [], "GET with token and Host 127.0.0.1:<port> answers", (st, body))

        st, ct, body = request(port, "GET", "/api/users", token=False)
        check(json_error(st, ct, body, 401), "GET without token: 401 with a JSON error", (st, ct, body))

        st, ct, body = request(port, "GET", "/api/users", headers={"Host": f"localhost:{port}"})
        check(st == 403, "Host localhost:<port> is refused (another user may own [::1]:<port>)", st)
        check(json_error(st, ct, body, 403), "403 on /api carries a JSON error", (ct, body))

        st, ct, body = request(port, "GET", "/api/users", headers={"Host": f"evil.example:{port}"})
        check(st == 403, "a foreign Host is refused", st)

        st, ct, body = request(port, "GET", "/api/nothing-here")
        check(json_error(st, ct, body, 404), "unknown /api path: 404 with a JSON error", (st, ct, body))

        st, ct, body = request(port, "POST", "/api/groups", body=b"name=x",
                               headers={"Content-Type": "text/plain"})
        check(json_error(st, ct, body, 415), "non-JSON POST: 415 with a JSON error", (st, ct, body))

        # Headers only: the server refuses before reading, and an unread body
        # would make the close a reset.
        st, ct, body = request(port, "POST", "/api/groups",
                               headers={"Content-Type": "application/json",
                                        "Content-Length": "40000"})
        check(json_error(st, ct, body, 413), "oversized POST: 413 with a JSON error", (st, ct, body))

        before = list(svc.calls)
        st, ct, body = request(port, "POST", "/api/users", token=False,
                               body=json.dumps({"username": "eve"}),
                               headers={"Content-Type": "application/json"})
        check(json_error(st, ct, body, 401), "POST without token: 401 with a JSON error", (st, ct, body))
        check(svc.calls == before, "POST without token changes nothing", svc.calls)

        # Keep-alive: a HEAD must not leave later answers on the connection bodiless.
        conn = http.client.HTTPConnection("127.0.0.1", port, timeout=10)
        hdrs = {"Authorization": f"Bearer {TOKEN}"}
        conn.request("HEAD", "/api/users", headers=hdrs)
        conn.getresponse().read()
        conn.request("GET", "/api/users", headers=hdrs)
        data = conn.getresponse().read()
        conn.close()
        check(data == b"[]", "a GET after a HEAD on one connection has its body", data)

        svc.fail_with = OSError(28, "No space left on device")
        st, ct, body = request(port, "POST", "/api/groups", body=json.dumps({"name": "g"}),
                               headers={"Content-Type": "application/json"})
        msg = (body or {}).get("error", "") if isinstance(body, dict) else ""
        check(st == 500 and "user" not in msg.lower() and "group" in msg.lower()
              and "No space left" in msg,
              "a failed group save names the group operation and the cause", (st, msg))
        svc.fail_with = RuntimeError("unexpected")
        try:
            st, ct, body = request(port, "POST", "/api/profiles", body=json.dumps({"name": "p"}),
                                   headers={"Content-Type": "application/json"})
            check(json_error(st, ct, body, 500), "an unexpected error still answers 500 JSON", (st, body))
        except (OSError, http.client.HTTPException) as exc:
            check(False, "an unexpected error still answers 500 JSON", exc)
        svc.fail_with = None

        # A client that sends half a request must be dropped, not hold a thread.
        server.RequestHandlerClass.timeout = 1
        sock = socket.create_connection(("127.0.0.1", port))
        sock.settimeout(6)
        sock.sendall(b"GET /api/users HTTP/1.1\r\nHost: 127.0.0.1:%d\r\n" % port)
        t0 = time.monotonic()
        try:
            closed = sock.recv(4096) is not None
        except socket.timeout:
            closed = False
        sock.close()
        check(closed and time.monotonic() - t0 < 5, "a stalled client is dropped by the handler timeout")
        check(getattr(web, "HANDLER_TIMEOUT", None) and 0 < web.HANDLER_TIMEOUT <= 60,
              "the handler has a default timeout")
        check(0 < getattr(server, "max_threads", 0) <= 64, "worker threads are bounded",
              getattr(server, "max_threads", None))
    finally:
        server.shutdown()
        server.server_close()

    # Peer check: a connection from another Unix user never reaches a handler.
    if not os.path.exists("/proc/net/tcp"):
        print("skip  peer-uid check: no /proc/net/tcp")
    elif not hasattr(web, "make_server"):
        check(False, "a connection from another Unix user is refused", "no peer check")
    else:
        svc2 = StubService()
        server = start(svc2)
        port = server.server_address[1]
        try:
            st, _, _ = request(port, "GET", "/api/users")
            check(st == 200, "own Unix user passes the peer check", st)
        finally:
            server.shutdown()
            server.server_close()
        server = start(svc2, allowed_uid=os.geteuid() + 1)
        port = server.server_address[1]
        try:
            try:
                st, _, _ = request(port, "GET", "/api/users")
                refused = False
            except (OSError, http.client.HTTPException):
                refused = True
            check(refused, "a connection from another Unix user is refused")
        finally:
            server.shutdown()
            server.server_close()
        # --allow-user: an extra uid is accepted, an unlisted one is not.
        server = start(svc2, allowed_uid=os.geteuid() + 1, extra_uids={os.geteuid()})
        port = server.server_address[1]
        try:
            st, _, _ = request(port, "GET", "/api/users")
            check(st == 200, "a uid named by --allow-user is accepted", st)
        finally:
            server.shutdown()
            server.server_close()
        server = start(svc2, allowed_uid=os.geteuid() + 1, extra_uids={os.geteuid() + 2})
        port = server.server_address[1]
        try:
            try:
                request(port, "GET", "/api/users")
                refused = False
            except (OSError, http.client.HTTPException):
                refused = True
            check(refused, "a uid not named by --allow-user is still refused")
        finally:
            server.shutdown()
            server.server_close()
        check(web.resolve_users(["root, "]) == {"root": 0}, "--allow-user resolves a name")
        try:
            web.resolve_users(["no-such-account-xyz"])
            bad = False
        except ValueError:
            bad = True
        check(bad, "--allow-user with an unknown name is an error")
        pkg = os.path.join(HERE, "..", "..", "packaging", "dataserver", "tui")
        proc = subprocess.run(
            [sys.executable, "-c", "import sys; from ecce_server_tui.web import main; "
             "sys.argv=['x','--allow-user','no-such-account-xyz']; raise SystemExit(main())"],
            cwd=pkg, capture_output=True, text=True, timeout=30)
        check(proc.returncode == 2 and "no such account" in proc.stderr,
              "ecce-server-web --allow-user <unknown> exits 2", (proc.returncode, proc.stderr))

    print(f"{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
