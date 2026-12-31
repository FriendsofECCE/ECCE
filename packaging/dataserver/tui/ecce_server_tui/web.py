"""Loopback-only web dashboard for ECCE server administration."""

from __future__ import annotations

import argparse
import errno
import getpass
import ipaddress
import json
import os
import pwd
import secrets
import socket
import struct
import sys
import threading
import traceback
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import Any
from urllib.parse import urlsplit

from .services import AdminService


_STATIC = {
    "/": ("index.html", "text/html; charset=utf-8"),
    "/index.html": ("index.html", "text/html; charset=utf-8"),
    "/app.js": ("app.js", "text/javascript; charset=utf-8"),
    "/style.css": ("style.css", "text/css; charset=utf-8"),
}


def _service_from_environment() -> AdminService:
    if os.geteuid() == 0:
        raise RuntimeError("Run ecce-server-web as the account that owns this data server, not as root.")
    home = Path(os.environ.get("ECCE_REALUSERHOME", str(Path.home()))).expanduser().resolve()
    try:
        if home.stat().st_uid != os.geteuid():
            raise RuntimeError("ECCE_REALUSERHOME must be owned by the account running the web dashboard.")
    except OSError as exc:
        raise RuntimeError(f"Cannot access ECCE_REALUSERHOME: {exc}") from exc
    ecce_home = Path(os.environ.get("ECCE_HOME", "/opt/ecce")).expanduser().resolve()
    return AdminService(home, ecce_home)


def _routes(service: AdminService) -> dict[str, Any]:
    return {
        "/api/status": service.get_status,
        "/api/users": service.list_users,
        "/api/groups": service.list_groups,
        "/api/profiles": service.list_profiles,
        "/api/job-creation-codes": service.list_job_creation_codes,
        "/api/catalog/data-servers": lambda: service.list_catalog("dataServers"),
        "/api/catalog/compute-resources": lambda: service.list_catalog("computeResources"),
    }


_PROC_NET_TCP = Path("/proc/net/tcp")
# Seconds a client may take per request, and requests handled at once: one
# administrator's browser needs a handful, and a stalled client must not
# hold a thread for ever.
HANDLER_TIMEOUT = 15
MAX_THREADS = 16


def _hex_endpoint(text: str) -> tuple[str, int]:
    address, _, port = text.partition(":")
    return socket.inet_ntoa(struct.pack("=I", int(address, 16))), int(port, 16)


def peer_uid(client: tuple[str, int], server: tuple[str, int]) -> int | None:
    """The Unix user owning the client end of a loopback TCP connection (Linux).

    The client's socket is listed in /proc/net/tcp with our address as its
    remote end; its uid column says who opened it.
    """
    try:
        lines = _PROC_NET_TCP.read_text(encoding="ascii").splitlines()[1:]
    except OSError:
        return None
    for line in lines:
        fields = line.split()
        if len(fields) < 8:
            continue
        try:
            if _hex_endpoint(fields[1]) == client and _hex_endpoint(fields[2]) == server:
                return int(fields[7])
        except (ValueError, struct.error, OSError):
            continue
    return None


class DashboardServer(ThreadingHTTPServer):
    """Loopback server that refuses connections opened by other Unix users."""

    daemon_threads = True

    def __init__(self, address: tuple[str, int], handler: type[BaseHTTPRequestHandler],
                 allowed_uids: frozenset[int]) -> None:
        self.allowed_uids = allowed_uids
        self.check_peer = _PROC_NET_TCP.exists()
        self.max_threads = MAX_THREADS
        self._slots = threading.BoundedSemaphore(MAX_THREADS)
        super().__init__(address, handler)

    def process_request(self, request: Any, client_address: Any) -> None:
        if not self._slots.acquire(timeout=HANDLER_TIMEOUT):
            self.shutdown_request(request)
            return
        try:
            super().process_request(request, client_address)
        except BaseException:
            self._slots.release()
            raise

    def process_request_thread(self, request: Any, client_address: Any) -> None:
        try:
            super().process_request_thread(request, client_address)
        finally:
            self._slots.release()

    def verify_request(self, request: Any, client_address: Any) -> bool:
        # Checked on accept, before a thread is started: another account on a
        # shared server can neither use a leaked token nor tie up the dashboard.
        if not self.check_peer:
            return True
        uid = peer_uid((client_address[0], client_address[1]),
                       (self.server_address[0], self.server_address[1]))
        if uid in self.allowed_uids:
            return True
        print(f"ecce-server-web: refused a connection from uid {uid}", file=sys.stderr)
        return False


def make_handler(service: AdminService, token: str) -> type[BaseHTTPRequestHandler]:
    routes = _routes(service)
    static_root = Path(__file__).with_name("web")

    class Handler(BaseHTTPRequestHandler):
        server_version = "ECCE-Server-Web/0.1"
        timeout = HANDLER_TIMEOUT

        def _is_local_request(self) -> bool:
            try:
                remote = ipaddress.ip_address(self.client_address[0])
            except ValueError:
                return False
            return remote.is_loopback and self._host_is_local()

        def _authorized(self) -> bool:
            supplied = self.headers.get("Authorization", "")
            return secrets.compare_digest(supplied, f"Bearer {token}")

        def _host_is_local(self) -> bool:
            host = self.headers.get("Host", "").lower()
            # Only the bound address: "localhost" may resolve to ::1 first, where
            # another local user can listen on the same port and catch the token.
            return host == f"127.0.0.1:{self.server.server_address[1]}"

        def _send(self, body: bytes, content_type: str, status: int = 200) -> None:
            self.send_response(status)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.send_header("X-Content-Type-Options", "nosniff")
            self.send_header("Content-Security-Policy", "default-src 'self'; connect-src 'self'; style-src 'self'; script-src 'self'; base-uri 'none'; frame-ancestors 'none'")
            self.end_headers()
            if not getattr(self, "_head_only", False):
                self.wfile.write(body)

        def _send_json(self, value: Any, status: int = 200) -> None:
            body = json.dumps(value, ensure_ascii=False).encode("utf-8")
            self._send(body, "application/json; charset=utf-8", status)

        def _fail(self, status: int, message: str) -> None:
            # app.js reads every /api answer as JSON, errors included.
            if urlsplit(self.path).path.startswith("/api"):
                self.close_connection = True
                self._discard_body()
                self._send_json({"error": message}, status)
            else:
                self.send_error(status, message)

        def _discard_body(self) -> None:
            # Closing with an unread body makes the kernel reset the connection,
            # and the browser then sees a network error instead of our answer.
            if self.command != "POST" or getattr(self, "_body_read", False):
                return
            self._body_read = True
            try:
                length = int(self.headers.get("Content-Length", "0"))
                if 0 < length <= 32768:
                    self.rfile.read(length)
            except (ValueError, OSError):
                pass

        def _server_error(self, operation: str, exc: BaseException) -> None:
            print(f"ecce-server-web: {operation} failed", file=sys.stderr)
            traceback.print_exception(type(exc), exc, exc.__traceback__, file=sys.stderr)
            if isinstance(exc, OSError):
                detail = exc.strerror or str(exc)
                if exc.filename:
                    detail += f" ({exc.filename})"
            else:
                detail = "unexpected error; the details are in the ecce-server-web output"
            self._send_json({"error": f"{operation}: {detail}"}, 500)

        def do_GET(self) -> None:
            if not self._is_local_request():
                self._fail(403, "Open the dashboard at the http://127.0.0.1:<port>/ address it printed.")
                return
            path = urlsplit(self.path).path
            if path in _STATIC:
                filename, content_type = _STATIC[path]
                try:
                    body = (static_root / filename).read_bytes()
                except OSError:
                    self.send_error(404)
                    return
                self._send(body, content_type)
                return
            route = routes.get(path)
            resource_prefix = "/api/catalog/compute-resources/"
            item_id = path[len(resource_prefix):] if path.startswith(resource_prefix) else ""
            if route is None and item_id and "/" not in item_id:
                route = lambda selected_id=item_id: service.get_compute_resource(selected_id)
            server_prefix = "/api/catalog/data-servers/"
            item_id = path[len(server_prefix):] if path.startswith(server_prefix) else ""
            if route is None and item_id and "/" not in item_id:
                route = lambda selected_id=item_id: service.get_data_server(selected_id)
            profile_prefix = "/api/profiles/"
            profile_name = path[len(profile_prefix):] if path.startswith(profile_prefix) else ""
            if route is None and profile_name and "/" not in profile_name:
                route = lambda selected_name=profile_name: service.get_profile(selected_name)
            if route is None:
                self._fail(404, "No such page.")
                return
            if not self._authorized():
                self._fail(401, "Open the dashboard link printed when ecce-server-web started.")
                return
            try:
                result = route()
            except ValueError as exc:
                self._send_json({"error": str(exc)}, 500)
                return
            except Exception as exc:  # noqa: BLE001 - answer JSON, log the rest
                self._server_error(f"Could not read {path}", exc)
                return
            self._send_json(result)

        def do_HEAD(self) -> None:
            self._head_only = True
            try:
                self.do_GET()
            finally:
                self._head_only = False

        def do_POST(self) -> None:
            self._body_read = False
            if not self._is_local_request():
                self._fail(403, "Open the dashboard at the http://127.0.0.1:<port>/ address it printed.")
                return
            path = urlsplit(self.path).path
            is_create_user = path == "/api/users"
            is_bulk_user_import = path == "/api/users/bulk"
            bulk_path = path[len("/api/users/bulk/"):] if path.startswith("/api/users/bulk/") else ""
            bulk_parts = bulk_path.split("/") if bulk_path else []
            bulk_batch_id = bulk_parts[0] if bulk_parts else ""
            is_bulk_user_delivery = len(bulk_parts) == 2 and bulk_parts[1] == "deliver"
            is_bulk_user_cancel = len(bulk_parts) == 2 and bulk_parts[1] == "cancel"
            user_path = path[len("/api/users/"):] if path.startswith("/api/users/") else ""
            user_parts = user_path.split("/") if user_path else []
            user_name = user_parts[0] if user_parts else ""
            is_update_user = len(user_parts) == 1 and user_name != "bulk"
            is_user_delivery = len(user_parts) == 2 and user_parts[1] == "deliver"
            is_create_group = path == "/api/groups"
            group_name = path[len("/api/groups/"):] if path.startswith("/api/groups/") else ""
            is_update_group = bool(group_name) and "/" not in group_name
            resource_prefix = "/api/catalog/compute-resources"
            is_create_resource = path == resource_prefix
            item_id = path[len(resource_prefix) + 1:] if path.startswith(resource_prefix + "/") else ""
            is_update_resource = bool(item_id) and "/" not in item_id
            server_prefix = "/api/catalog/data-servers"
            is_create_server = path == server_prefix
            server_id = path[len(server_prefix) + 1:] if path.startswith(server_prefix + "/") else ""
            is_update_server = bool(server_id) and "/" not in server_id
            is_create_profile = path == "/api/profiles"
            profile_prefix = "/api/profiles/"
            profile_path = path[len(profile_prefix):] if path.startswith(profile_prefix) else ""
            profile_parts = profile_path.split("/")
            is_profile_catalog = len(profile_parts) == 2 and profile_parts[1] == "catalog"
            is_profile_codes = len(profile_parts) == 2 and profile_parts[1] == "codes"
            profile_name = profile_parts[0] if is_profile_catalog else ""
            if is_profile_codes:
                profile_name = profile_parts[0]
            if not any((is_create_user, is_bulk_user_import, is_bulk_user_delivery, is_bulk_user_cancel,
                        is_update_user, is_user_delivery, is_create_group, is_update_group,
                        is_create_resource, is_update_resource, is_create_server, is_update_server,
                        is_create_profile, is_profile_catalog, is_profile_codes)):
                self._fail(405, "This dashboard does not support this operation.")
                return
            if not self._authorized():
                self._fail(401, "Open the dashboard link printed when ecce-server-web started.")
                return
            if self.headers.get_content_type() != "application/json":
                self._fail(415, "Send a JSON request.")
                return
            try:
                length = int(self.headers.get("Content-Length", "0"))
            except ValueError:
                self._fail(400, "Invalid content length.")
                return
            max_length = 300 * 1024 if is_bulk_user_import else 32768
            if not 1 <= length <= max_length:
                self._fail(413, "Request is too large for this dashboard operation.")
                return
            if is_create_user:
                operation = "Could not create the user"
            elif is_bulk_user_import:
                operation = "Could not import users"
            elif is_bulk_user_delivery:
                operation = "Could not email imported users"
            elif is_bulk_user_cancel:
                operation = "Could not cancel the pending email"
            elif is_user_delivery:
                operation = f"Could not email credentials and configuration for {user_name}"
            elif is_update_user:
                operation = f"Could not save user {user_name}"
            elif is_create_group or is_update_group:
                operation = "Could not save the group"
            elif is_create_profile:
                operation = "Could not create the profile"
            elif is_profile_catalog or is_profile_codes:
                operation = f"Could not save profile {profile_name}"
            elif is_create_resource or is_update_resource:
                operation = "Could not save the compute resource"
            else:
                operation = "Could not save the data server"
            try:
                self._body_read = True
                raw = self.rfile.read(length)
            except socket.timeout:
                self.close_connection = True
                return
            try:
                values = json.loads(raw)
                if not isinstance(values, dict):
                    raise ValueError("The request body must be a JSON object.")
                if is_create_user:
                    result = service.create_user(values)
                    status = 201
                elif is_bulk_user_import:
                    result = service.bulk_import_users(values)
                    status = 201
                elif is_bulk_user_delivery:
                    result = {"results": service.deliver_bulk_user_emails(bulk_batch_id)}
                    status = 200
                elif is_bulk_user_cancel:
                    service.cancel_bulk_user_emails(bulk_batch_id)
                    result = {"ok": True}
                    status = 200
                elif is_user_delivery:
                    result = service.email_user_setup(user_name, values)
                    status = 200
                elif is_update_user:
                    result = service.update_user(user_name, values)
                    status = 200
                elif is_create_group:
                    result = service.create_group(values)
                    status = 201
                elif is_create_profile:
                    result = service.create_profile(str(values.get("name", "")))
                    status = 201
                elif is_profile_catalog:
                    result = service.set_profile_catalog_item(
                        profile_name, str(values.get("section", "")),
                        str(values.get("itemId", "")), bool(values.get("attached")))
                    status = 200
                elif is_profile_codes:
                    result = service.save_profile_job_creation_codes(
                        profile_name, values.get("codes"))
                    status = 200
                else:
                    if is_update_group:
                        result = service.update_group(group_name, values)
                        status = 200
                    else:
                        if is_create_resource or is_update_resource:
                            resource_id = "" if is_create_resource else item_id
                            result = service.save_compute_resource(values, resource_id)
                            status = 201 if is_create_resource else 200
                        else:
                            data_server_id = "" if is_create_server else server_id
                            result = service.save_data_server(values, data_server_id)
                            status = 201 if is_create_server else 200
            except (UnicodeDecodeError, json.JSONDecodeError, ValueError) as exc:
                self._send_json({"error": str(exc)}, 400)
                return
            except Exception as exc:  # noqa: BLE001 - answer JSON, log the rest
                self._server_error(operation, exc)
                return
            self._send_json(result, status)

        def do_PUT(self) -> None:
            self._fail(405, "This dashboard does not support this operation.")

        def do_DELETE(self) -> None:
            self._fail(405, "This dashboard does not support this operation.")

    return Handler


def make_server(service: AdminService, token: str, *, port: int = 8765,
                allowed_uid: int | None = None,
                extra_uids: frozenset[int] | set[int] = frozenset()) -> DashboardServer:
    uid = os.geteuid() if allowed_uid is None else allowed_uid
    return DashboardServer(("127.0.0.1", port), make_handler(service, token),
                           frozenset(extra_uids) | {uid})


def resolve_users(names: list[str]) -> dict[str, int]:
    """Account names from --allow-user (repeated or comma-separated) to uids."""
    found: dict[str, int] = {}
    for item in names:
        for name in item.split(","):
            name = name.strip()
            if not name:
                continue
            try:
                found[name] = pwd.getpwnam(name).pw_uid
            except KeyError:
                raise ValueError(f"--allow-user: no such account: {name}") from None
    return found


def serve(service: AdminService, *, port: int = 8765,
          allow_users: dict[str, int] | None = None) -> None:
    token = secrets.token_urlsafe(32)
    try:
        server = make_server(service, token, port=port,
                             extra_uids=set((allow_users or {}).values()))
    except OSError as exc:
        if exc.errno == errno.EADDRINUSE:
            raise RuntimeError(f"port {port} on 127.0.0.1 is already in use (another "
                               "ecce-server-web?); choose another with --port.") from exc
        raise
    if not server.check_peer:
        print("ecce-server-web: /proc/net/tcp is missing, so other local accounts are not "
              "refused; keep the dashboard link private.", file=sys.stderr)
    bound = server.server_address[1]
    print(f"ECCE server dashboard: http://127.0.0.1:{bound}/#{token}")
    print(f"From another computer: ssh -L {bound}:127.0.0.1:{bound} "
          f"{getpass.getuser()}@{socket.getfqdn()}, then open the link there.")
    accounts = [getpass.getuser(), *(allow_users or {})]
    print("Accepted accounts: " + ", ".join(dict.fromkeys(accounts))
          + " (each also needs the token).")
    print("Stop with Ctrl+C.", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


def main() -> int:
    parser = argparse.ArgumentParser(description="Run the loopback-only ECCE server dashboard.")
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--allow-user", action="append", default=[], metavar="NAME",
                        help="also accept connections opened by this Unix account, e.g. "
                             "your own login when you tunnel in with ssh -L (repeatable, "
                             "or comma-separated)")
    args = parser.parse_args()
    if not 1 <= args.port <= 65535:
        parser.error("--port must be from 1 to 65535")
    try:
        allowed = resolve_users(args.allow_user)
    except ValueError as exc:
        parser.error(str(exc))
    try:
        serve(_service_from_environment(), port=args.port, allow_users=allowed)
    except (OSError, RuntimeError) as exc:
        parser.exit(1, f"ecce-server-web: {exc}\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
