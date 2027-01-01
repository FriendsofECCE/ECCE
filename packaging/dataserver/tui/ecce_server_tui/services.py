"""Service adapters used by the ECCE server administration interfaces."""

from __future__ import annotations

import csv
import io
import ipaddress
import os
import re
import shutil
import socket
import stat
import subprocess
import secrets
import tempfile
import threading
import time
import uuid
from email.message import EmailMessage
from email.utils import getaddresses
from pathlib import Path
from typing import Any, Callable
from urllib.parse import urlsplit

from .profiles import (VERSION as PROFILE_VERSION, ProfileError, combine_profiles,
                       empty_profile, load_profile, normalize_profile, save_profile)
from .codes import available_codes
from .store import Store, StoreError


_USERNAME = re.compile(r"^[A-Za-z0-9]+$")
_EMAIL = re.compile(r"^[^\s@]+@[^\s@]+\.[^\s@]+$")


# Characters that let one "address" name several recipients or a display name.
_ADDRESS_SPECIALS = frozenset(',;<>()"')


def valid_email(value: str) -> bool:
    """True for exactly one plain addr-spec (no display name, no list)."""
    if (not isinstance(value, str) or len(value) > 254 or not _EMAIL.fullmatch(value) or
            any(char in _ADDRESS_SPECIALS for char in value)):
        return False
    parsed = getaddresses([value])
    return len(parsed) == 1 and parsed[0] == ("", value)


def mailer_command(mailer: str, address: str) -> list[str]:
    """sendmail argv naming the one recipient; never -t, which reads them from To:."""
    if not valid_email(address):
        raise ValueError(f"'{address}' is not one plain email address.")
    return [mailer, "-oi", "--", address]


# ecceadm: every .htaccess grants it. bulk: /api/users/bulk is the bulk import.
RESERVED_USERNAMES = frozenset({"ecceadm", "bulk"})
_GROUPFILE_MODULE = re.compile(r"(?m)^\s*LoadModule\s+authz_groupfile_module\s")


def check_username_allowed(username: str) -> None:
    """Refuse names a student must never get (see RESERVED_USERNAMES)."""
    if username in RESERVED_USERNAMES:
        raise ValueError(f"'{username}' is a reserved name; choose another.")


def check_person_name(value: str) -> None:
    """Names go into AuthName; anything else there can break the user's tree."""
    if not value or not all(c.isalnum() or c in " .'-" for c in value):
        raise ValueError("First and last names may contain letters, digits, spaces, "
                         "hyphens, apostrophes and periods only.")


def _server_running(statedir: Path) -> bool:
    try:
        pid = int((statedir / "logs" / "httpd.pid").read_text().strip())
        os.kill(pid, 0)
    except PermissionError:
        return True
    except (OSError, ValueError):
        return False
    return True


def require_group_file_support(real_home: Path) -> None:
    """Refuse AuthGroupFile while a running Apache lacks mod_authz_groupfile.

    A data server started before an upgrade keeps its old httpd.conf, and
    every .htaccess naming AuthGroupFile would answer 500 until a restart.
    """
    statedir = real_home / ".ECCE" / "dataserver"
    try:
        config = (statedir / "httpd.conf").read_text(encoding="utf-8", errors="replace")
    except FileNotFoundError:
        return
    if _GROUPFILE_MODULE.search(config) or not _server_running(statedir):
        return
    raise ValueError(
        "The running data server was started before this ECCE version and cannot "
        "read group access yet. Restart the data server first "
        "(ecce-dataserver-stop, then ecce-dataserver-start); nothing was changed.")


def delete_profile(store: Store, name: str) -> None:
    """Delete a profile that no group or user names, with its catalog assignments."""
    with store.lock():
        name = store.safe_name(name)
        path = store.profile_path(name)
        if not path.is_file():
            raise ValueError(f"No profile named '{name}'.")
        db = store.load()
        users = sorted(user for user, record in db["users"].items() if record.get("profile") == name)
        groups = sorted(group for group, record in db["groups"].items() if record.get("profile") == name)
        if users or groups:
            used = ([("users: " + ", ".join(users))] if users else []) + \
                   ([("groups: " + ", ".join(groups))] if groups else [])
            raise ValueError(f"The profile '{name}' is still assigned to " + "; ".join(used) +
                             ". Assign another profile first.")
        # Save first: a refused save (StoreError) leaves the profile in place.
        db["profileCatalogs"].pop(name, None)
        store.save(db)
        path.unlink()


def _atomic_write(path: Path, contents: str, mode: int) -> None:
    fd, temporary = tempfile.mkstemp(prefix=f".{path.name}.", dir=path.parent)
    try:
        os.fchmod(fd, mode)
        with os.fdopen(fd, "w", encoding="utf-8") as output:
            output.write(contents)
            output.flush()
            os.fsync(output.fileno())
        os.replace(temporary, path)
    except Exception:
        try:
            os.unlink(temporary)
        except OSError:
            pass
        raise


def sync_group_file_access(real_home: Path, db: dict[str, Any],
                           save: Callable[[dict[str, Any]], None] | None = None) -> None:
    """Apply group memberships to Apache while preserving direct shares.

    Everything is computed and checked first; then the database is saved
    (when save is given) and only after that the groups file and the
    .htaccess files are replaced, so a failed save leaves Apache unchanged.
    """
    require_group_file_support(real_home)
    members_by_group: dict[str, list[str]] = {
        group: [username for username, record in db["users"].items()
                if _USERNAME.fullmatch(username) and group in record.get("groups", [])]
        for group in db["groups"]
    }
    statedir = real_home / ".ECCE" / "dataserver"
    group_file = statedir / "groups"
    statedir.mkdir(parents=True, exist_ok=True)
    if group_file.is_symlink():
        raise ValueError("Cannot update Apache groups: the groups file is a symbolic link.")

    def apache_group(kind: str, group: str) -> str:
        return f"ecce_{kind}_{group.encode('utf-8').hex()}"

    group_lines: list[str] = []
    for group, members in sorted(members_by_group.items()):
        policy = db["groups"].get(group, {}).get("fileAccess", "none")
        if policy in {"read", "readwrite"}:
            group_lines.append(f"{apache_group('read', group)}: {' '.join(sorted(members))}")
        if policy == "readwrite":
            group_lines.append(f"{apache_group('write', group)}: {' '.join(sorted(members))}")
    group_contents = "\n".join(group_lines) + ("\n" if group_lines else "")

    users_root = statedir / "htdocs" / "Ecce" / "users"
    group_file_value = str(group_file).replace("\\", "\\\\").replace('"', '\\"')
    writes: list[tuple[Path, str, int]] = []
    for username, record in db["users"].items():
        if not _USERNAME.fullmatch(username):
            continue
        directory = users_root / username
        access_file = directory / ".htaccess"
        if not directory.is_dir():
            continue
        if directory.is_symlink() or access_file.is_symlink():
            raise ValueError(f"Cannot apply group file access for '{username}': account directory is a symbolic link.")
        current = access_file.read_text(encoding="utf-8") if access_file.exists() else ""
        read_line = re.search(r"(?m)^#R#(.*?)#R#\s*$", current)
        write_line = re.search(r"(?m)^#RW#(.*?)#RW#\s*$", current)
        readers = ({user for user in read_line.group(1).split()
                    if _USERNAME.fullmatch(user)} if read_line else set())
        writers = ({user for user in write_line.group(1).split()
                    if _USERNAME.fullmatch(user)} if write_line else {username})
        # The markers hold direct and group grants together (the client's
        # access dialog edits them), so take the previous group grants out,
        # but keep anyone recorded as a direct grant who is still listed.
        previous = record.get("groupFileAccess", {})
        direct = record.get("directFileAccess", {})
        if not isinstance(previous, dict):
            previous = {}
        if not isinstance(direct, dict):
            direct = {}
        kept_readers = readers & set(direct.get("read", []))
        kept_writers = writers & set(direct.get("write", []))
        readers.difference_update(previous.get("read", []))
        writers.difference_update(previous.get("write", []))
        readers |= kept_readers
        writers |= kept_writers
        writers.add(username)
        readers.discard(username)
        readers.difference_update(writers)

        group_readers: set[str] = set()
        group_writers: set[str] = set()
        apache_read_groups: set[str] = set()
        apache_write_groups: set[str] = set()
        for group in record.get("groups", []):
            details = db["groups"].get(group, {})
            policy = details.get("fileAccess", "none")
            peers = set(members_by_group.get(group, [])) - {username}
            if policy in {"read", "readwrite"}:
                group_readers.update(peers)
                apache_read_groups.add(apache_group("read", group))
            if policy == "readwrite":
                group_writers.update(peers)
                apache_write_groups.add(apache_group("write", group))
        group_readers.difference_update(group_writers)
        direct_readers = set(readers)
        direct_writers = set(writers)
        readers.update(group_readers)
        writers.update(group_writers)
        readers.difference_update(writers)

        read_users = sorted(direct_readers | direct_writers | {"ecceadm"})
        write_users = sorted(direct_writers | {"ecceadm"})
        auth_name = re.search(r"(?m)^AuthName\s+.*$", current)
        realm = auth_name.group(0) if auth_name else f'AuthName "Ecce-{username}"'
        contents = "\n".join([
            "# ECCE .htaccess File #\n#\n## DO NOT EDIT ## - file automatically generated\n#",
            f"#R#{' '.join(sorted(readers))}#R#",
            f"#RW#{' '.join(sorted(writers))}#RW#",
            realm,
            f'AuthGroupFile "{group_file_value}"',
            "<Limit OPTIONS HEAD GET PROPFIND>",
            "Allow from all",
            f"Require user {' '.join(read_users)}",
            *[f"Require group {name}" for name in sorted(apache_read_groups)],
            "</Limit>",
            "<Limit PUT DELETE PROPPATCH MKCOL COPY MOVE LOCK UNLOCK POST>",
            "Allow from all",
            f"Require user {' '.join(write_users)}",
            *[f"Require group {name}" for name in sorted(apache_write_groups)],
            "</Limit>",
        ]) + "\n"
        mode = stat.S_IMODE(access_file.stat().st_mode) if access_file.exists() else 0o644
        writes.append((access_file, contents, mode))
        record["groupFileAccess"] = {
            "read": sorted(group_readers),
            "write": sorted(group_writers),
        }
        record["directFileAccess"] = {
            "read": sorted(direct_readers),
            "write": sorted(direct_writers - {username}),
        }

    if save is not None:
        save(db)
    _atomic_write(group_file, group_contents, 0o600)
    for access_file, contents, mode in writes:
        _atomic_write(access_file, contents, mode)


class ServerCommands:
    """Run the packaged data-server administration commands."""

    def __init__(self, ecce_home: Path):
        self.bin_dir = ecce_home / "bin"

    def run(self, script: str, *args: str,
            input_text: str | None = None) -> tuple[int, str]:
        path = self.bin_dir / script
        if not path.is_file() or not os.access(path, os.X_OK):
            return 127, f"Required ECCE command is missing or not executable: {path}"
        try:
            result = subprocess.run(
                [str(path), *args], input=input_text, text=True,
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                timeout=180, check=False,
            )
        except subprocess.TimeoutExpired:
            return 124, f"{script} did not finish within three minutes."
        return result.returncode, result.stdout[-12000:].strip()

    def generate_tls(self, *, force: bool = False) -> tuple[int, str]:
        """Generate a certificate, enable TLS, and restart a running server."""
        args = ("--force",) if force else ()
        rc, output = self.run("ecce-dataserver-cert-generate", *args)
        if rc:
            return rc, output

        rc, enabled = self.run("ecce-remote-setup", "--server", "--tls")
        if rc:
            return rc, "Certificate generated, but TLS could not be enabled.\n" + enabled

        rc, status = self.run("ecce-dataserver-status")
        if rc:
            return rc, "TLS is enabled, but server status could not be checked.\n" + status
        if "Data server:  running" not in status:
            return 0, output + "\nTLS is enabled; the server will use it when next started."

        rc, stopped = self.run("ecce-dataserver-stop")
        if rc:
            return rc, "TLS is enabled, but the running server could not be stopped for restart.\n" + stopped
        # SIGTERM returns at once; starting while the old Apache still holds
        # the port reports success, and then the old one exits.
        deadline = time.monotonic() + 30
        while True:
            _rc, status = self.run("ecce-dataserver-status")
            if ("Data server:  running" not in status and
                    "httpd:        running" not in status):
                break
            if time.monotonic() > deadline:
                return 1, ("TLS is enabled, but the old server did not stop within 30 s; "
                           "start it again with ecce-dataserver-start.\n" + status)
            time.sleep(0.5)
        rc, started = self.run("ecce-dataserver-start")
        if rc:
            return rc, "TLS is enabled, but the server did not restart successfully.\n" + started
        _rc, status = self.run("ecce-dataserver-status")
        if "Data server:  running" not in status:
            return 1, "TLS is enabled, but the restarted server is not listening.\n" + status
        return 0, output + "\n" + enabled + "\n" + started


class AdminService:
    """Administration operations and safe summaries shared by both interfaces."""

    def __init__(self, real_home: Path, ecce_home: Path):
        self.home = real_home
        self.ecce_home = ecce_home
        self.store = Store(real_home, create=False)
        self.commands = ServerCommands(ecce_home)
        self._write_lock = threading.Lock()
        self._pending_bulk_lock = threading.Lock()
        self._pending_bulk: dict[str, tuple[float, list[dict[str, str]]]] = {}

    def bulk_import_users(self, values: dict[str, Any]) -> dict[str, Any]:
        """Create users from pasted CSV and retain emailed credentials briefly."""
        csv_text = values.get("csv", "")
        default_groups = values.get("groups", [])
        default_profile = values.get("profile", "")
        client_location = values.get("clientLocation", "remote")
        send_email = values.get("sendEmail", True)
        allow_no_password = values.get("allowNoPassword", False)
        if not isinstance(csv_text, str) or len(csv_text.encode("utf-8")) > 256 * 1024:
            raise ValueError("Paste a CSV file no larger than 256 KiB.")
        if not isinstance(default_groups, list) or any(not isinstance(g, str) for g in default_groups):
            raise ValueError("Default groups must be a list of names.")
        if not isinstance(default_profile, str) or not isinstance(client_location, str):
            raise ValueError("Default profile and client location must be text.")
        if not isinstance(send_email, bool):
            raise ValueError("The email option must be true or false.")
        if not isinstance(allow_no_password, bool):
            raise ValueError("The no-password option must be true or false.")
        if client_location not in {"local", "remote"}:
            raise ValueError("Client location must be local or remote.")
        default_groups = list(dict.fromkeys(g.strip() for g in default_groups if g.strip()))
        default_profile = default_profile.strip()

        db = self.store.load()
        missing = sorted(set(default_groups) - set(db["groups"]))
        if missing:
            raise ValueError("Create these groups first: " + ", ".join(missing))
        if default_profile and not self.store.profile_path(default_profile).is_file():
            raise ValueError(f"No profile named '{default_profile}'.")

        try:
            reader = csv.DictReader(io.StringIO(csv_text, newline=""))
            if not reader.fieldnames:
                raise ValueError("The CSV text must include a header row.")
            headers = [" ".join((h or "").strip().casefold().split()) for h in reader.fieldnames]
            if len(headers) != len(set(headers)):
                raise ValueError("The CSV contains duplicate column headings.")
            group_columns = [h for h in headers if h in {"group", "groups", "group assignment"}]
            if len(group_columns) > 1:
                raise ValueError("Use only one 'group', 'groups', or 'group assignment' column.")
            if "username" not in headers:
                raise ValueError("CSV headings must include 'username'.")
            rows: list[dict[str, Any]] = []
            existing = ({name.casefold() for name in db["users"]} |
                        {user["username"].casefold() for user in self.list_users()})
            seen: set[str] = set()
            for line_number, raw in enumerate(reader, start=2):
                if None in raw:
                    raise ValueError(f"CSV line {line_number}: row has more values than the header.")
                row = {" ".join((key or "").strip().casefold().split()): (value or "").strip()
                       for key, value in raw.items()}
                if not any(row.values()):
                    continue
                username = row.get("username", "")
                if not _USERNAME.fullmatch(username) or len(username) > 64:
                    raise ValueError(f"CSV line {line_number}: username must contain letters and numbers only.")
                if username.casefold() in seen or username.casefold() in existing:
                    raise ValueError(f"CSV line {line_number}: account '{username}' is duplicated or already exists (letter case is ignored).")
                email = row.get("email", "")
                if email and not valid_email(email):
                    raise ValueError(f"CSV line {line_number}: enter a valid email address or leave it blank.")
                row_groups_text = row.get(group_columns[0], "") if group_columns else ""
                row_groups = (list(dict.fromkeys(part.strip() for part in re.split(r"[,;]", row_groups_text) if part.strip()))
                              if row_groups_text else default_groups)
                absent = sorted(set(row_groups) - set(db["groups"]))
                if absent:
                    raise ValueError(f"CSV line {line_number}: unknown group(s): {', '.join(absent)}.")
                profile = row.get("profile", "") or default_profile
                if profile and not self.store.profile_path(profile).is_file():
                    raise ValueError(f"CSV line {line_number}: no profile named '{profile}'.")
                if not row_groups and not profile:
                    raise ValueError(f"CSV line {line_number}: assign a group or profile in the CSV or import form.")
                try:
                    self._validate_new_user(username, row_groups, profile, db, existing | seen)
                except ValueError as exc:
                    raise ValueError(f"CSV line {line_number}: {exc}") from exc
                seen.add(username.casefold())
                supplied_password = row.get("password", "")
                if (not email or not send_email) and not supplied_password and not allow_no_password:
                    raise ValueError(
                        f"CSV line {line_number}: include a password when email delivery is disabled "
                        "or no email address is provided, or enable account creation without a password "
                        "and set the password later.")
                password = supplied_password or secrets.token_urlsafe(18)
                if not password or len(password) > 4096 or any(c in password for c in "\r\n\x00"):
                    raise ValueError(f"CSV line {line_number}: password must be a non-empty single line.")
                first = row.get("first name", "") or username
                last = row.get("last name", "") or username
                if len(first) > 128 or len(last) > 128:
                    raise ValueError(f"CSV line {line_number}: a name is too long.")
                try:
                    check_person_name(first)
                    check_person_name(last)
                except ValueError as exc:
                    raise ValueError(f"CSV line {line_number}: {exc}") from exc
                if email and send_email:
                    if profile:
                        resolved = self.store.load_profile(profile)
                    else:
                        selected_profiles = []
                        for group in row_groups:
                            group_profile = db["groups"].get(group, {}).get("profile", "")
                            if not group_profile:
                                raise ValueError(f"CSV line {line_number}: group '{group}' has no client profile.")
                            selected_profiles.append(self.store.load_profile(group_profile))
                        if not selected_profiles:
                            raise ValueError(f"CSV line {line_number}: assign a profile before emailing this user.")
                        resolved = combine_profiles(selected_profiles)
                    if client_location == "remote":
                        for server in resolved["dataServers"]:
                            host = (urlsplit(server["url"]).hostname or "").lower()
                            try:
                                loopback = ipaddress.ip_address(host).is_loopback
                            except ValueError:
                                loopback = host == "localhost" or host.endswith(".localhost")
                            if loopback:
                                raise ValueError(
                                    f"CSV line {line_number}: server '{server['name']}' uses a loopback URL, "
                                    "so it cannot be emailed for a remote client.")
                rows.append({"username": username, "email": email, "groups": row_groups,
                             "profile": profile, "password": password,
                             "first": first, "last": last})
                if len(rows) > 200:
                    raise ValueError("A bulk import can contain at most 200 users.")
        except csv.Error as exc:
            raise ValueError(f"Could not read CSV: {exc}") from exc
        if not rows:
            raise ValueError("The CSV contains no user rows.")

        created: list[str] = []
        failed: list[str] = []
        pending: list[dict[str, str]] = []
        with self._write_lock:
            # Accounts first, without the admin lock (a batch would hold it for
            # minutes); then one metadata save and one Apache group update.
            for row in rows:
                try:
                    self._add_account(row["username"], row["first"], row["last"], row["password"])
                except (OSError, ValueError) as exc:
                    failed.append(f"{row['username']}: {exc}")
                    continue
                created.append(row["username"])
                if row["email"] and send_email:
                    pending.append({"username": row["username"], "email": row["email"],
                                    "password": row["password"],
                                    "clientLocation": client_location})
            if created:
                by_name = {row["username"]: row for row in rows}
                with self.store.lock():
                    db = self.store.load()
                    for username in created:
                        row = by_name[username]
                        db["users"][username] = {"email": row["email"], "groups": row["groups"],
                                                 "profile": row["profile"]}
                    try:
                        sync_group_file_access(self.home, db, self.store.save)
                    except (OSError, ValueError) as exc:
                        try:
                            self.store.save(db)   # the accounts exist; keep their details
                        except StoreError:
                            pass
                        raise ValueError(
                            f"Created {', '.join(created)}, but their group file access could "
                            f"not be updated: {exc}") from exc

        batch_id = ""
        if pending:
            batch_id = uuid.uuid4().hex
            with self._pending_bulk_lock:
                now = time.monotonic()
                self._pending_bulk = {key: item for key, item in self._pending_bulk.items() if item[0] > now}
                expires = now + 600
                self._pending_bulk[batch_id] = (expires, pending)
            timer = threading.Timer(600, self._expire_bulk_batch, args=(batch_id, expires))
            timer.daemon = True
            timer.start()
        return {"created": created, "failed": failed, "emailBatchId": batch_id,
                "emailRecipients": [{"username": row["username"], "email": row["email"]}
                                    for row in pending]}

    def _expire_bulk_batch(self, batch_id: str, expires: float) -> None:
        with self._pending_bulk_lock:
            current = self._pending_bulk.get(batch_id)
            if current and current[0] == expires:
                self._pending_bulk.pop(batch_id, None)

    def deliver_bulk_user_emails(self, batch_id: str) -> list[dict[str, str]]:
        if not isinstance(batch_id, str) or not re.fullmatch(r"[0-9a-f]{32}", batch_id):
            raise ValueError("The bulk email batch is invalid or expired.")
        with self._pending_bulk_lock:
            pending = self._pending_bulk.get(batch_id)
            if not pending or pending[0] <= time.monotonic():
                self._pending_bulk.pop(batch_id, None)
                raise ValueError(
                    "The bulk email batch expired (or the dashboard restarted). The accounts "
                    "exist; a password the import generated is lost, so set it with "
                    "Email login + configuration.")
            rows = list(pending[1])
        results = []
        for row in rows:
            try:
                sent = self.email_user_setup(row["username"], {
                    "password": row["password"], "passwordAgain": row["password"],
                    "clientLocation": row["clientLocation"]})
                results.append({"username": sent["username"], "status": "sent"})
            except (OSError, ValueError, StoreError, ProfileError) as exc:
                results.append({"username": row["username"], "status": str(exc)})
        with self._pending_bulk_lock:
            self._pending_bulk.pop(batch_id, None)
        return results

    def cancel_bulk_user_emails(self, batch_id: str) -> None:
        with self._pending_bulk_lock:
            self._pending_bulk.pop(batch_id, None)

    def get_status(self) -> dict[str, Any]:
        code, output = self.commands.run("ecce-dataserver-status")
        listening = []
        for line in output.splitlines():
            if line.startswith("Listening:"):
                listening.extend(line.partition(":")[2].split())
        return {
            "ok": code == 0,
            "running": "Data server:  running" in output,
            "tlsEnabled": (self.home / ".ECCE" / "tls" / "enabled").is_file(),
            "listening": listening,
            "message": output or ("Status check completed." if code == 0 else "Status check failed."),
        }

    def list_users(self) -> list[dict[str, Any]]:
        db = self.store.load()
        accounts = self.home / ".ECCE" / "dataserver" / "users"
        names: set[str] = set()
        try:
            for line in accounts.read_text(encoding="utf-8").splitlines():
                username, separator, _password_hash = line.partition(":")
                if separator and username.isascii() and username.isalnum():
                    names.add(username)
        except FileNotFoundError:
            pass
        result = []
        for username in sorted(names):
            record = db["users"].get(username, {})
            groups = sorted(record.get("groups", []))
            profile = record.get("profile", "") or ", ".join(sorted({
                db["groups"].get(group, {}).get("profile", "") for group in groups
            } - {""}))
            result.append({
                "username": username,
                "email": record.get("email", ""),
                "groups": groups,
                "profile": profile,
            })
        return result

    def create_user(self, values: dict[str, Any]) -> dict[str, Any]:
        """Create a data-server account without retaining its password."""
        username = values.get("username", "")
        first = values.get("first", "")
        last = values.get("last", "")
        email = values.get("email", "")
        groups = values.get("groups", [])
        profile = values.get("profile", "")
        password = values.get("password", "")
        password_again = values.get("passwordAgain", "")
        if not isinstance(username, str) or not _USERNAME.fullmatch(username):
            raise ValueError("ECCE usernames must contain letters and numbers only.")
        if not all(isinstance(value, str) for value in (first, last, email, profile, password, password_again)):
            raise ValueError("User fields must be text.")
        if not isinstance(groups, list) or any(not isinstance(group, str) for group in groups):
            raise ValueError("Groups must be a list of names.")
        groups = list(dict.fromkeys(group.strip() for group in groups if group.strip()))
        profile = profile.strip()
        first = first.strip() or username
        last = last.strip() or username
        email = email.strip()
        if len(username) > 64 or len(first) > 128 or len(last) > 128 or len(email) > 254:
            raise ValueError("A user field is too long.")
        check_username_allowed(username)
        check_person_name(first)
        check_person_name(last)
        if not isinstance(email, str) or (email and not valid_email(email)):
            raise ValueError("Enter a valid email address, or leave it blank.")
        if not isinstance(password, str) or not password or password != password_again:
            raise ValueError("Enter the same non-empty password twice.")
        if len(password) > 4096:
            raise ValueError("The password is too long.")
        if any(c in password for c in "\r\n\x00"):
            raise ValueError("Passwords cannot contain line breaks or NUL bytes.")

        with self._write_lock, self.store.lock():
            db = self.store.load()
            self._validate_new_user(username, groups, profile, db)
            self._add_account(username, first, last, password)
            db["users"][username] = {"email": email, "groups": groups, "profile": profile}
            sync_group_file_access(self.home, db, self.store.save)
        return {"username": username, "email": email, "groups": groups, "profile": profile}

    def _validate_new_user(self, username: str, groups: list[str], profile: str,
                           db: dict[str, Any], existing: set[str] | None = None) -> None:
        """Every check create_user makes before it runs ecce-dataserver-adduser.

        existing holds casefolded names already taken; by default the
        metadata's users and the data server's accounts.
        """
        check_username_allowed(username)
        if existing is None:
            existing = ({name.casefold() for name in db["users"]} |
                        {user["username"].casefold() for user in self.list_users()})
        if username.casefold() in existing:
            raise ValueError(f"Data-server account '{username}' already exists "
                             "(letter case is ignored).")
        missing = sorted(set(groups) - set(db["groups"]))
        if missing:
            raise ValueError("Choose existing groups only: " + ", ".join(missing))
        self._validate_group_settings(profile, "none")
        require_group_file_support(self.home)

    def _add_account(self, username: str, first: str, last: str, password: str) -> None:
        rc, output = self.commands.run(
            "ecce-dataserver-adduser", "--stdin", username, first, last,
            input_text=password + "\n",
        )
        if rc:
            raise ValueError(output or "Account creation failed.")

    def update_user(self, username: str, values: dict[str, Any]) -> dict[str, Any]:
        """Update a user's email, group memberships, and direct profile."""
        if not isinstance(username, str) or not _USERNAME.fullmatch(username):
            raise ValueError("ECCE usernames must contain letters and numbers only.")
        email = values.get("email", "")
        groups = values.get("groups", [])
        profile = values.get("profile", "")
        if not all(isinstance(value, str) for value in (email, profile)):
            raise ValueError("Email and profile names must be text.")
        if not isinstance(groups, list) or any(not isinstance(group, str) for group in groups):
            raise ValueError("Groups must be a list of names.")
        email = email.strip()
        profile = profile.strip()
        groups = list(dict.fromkeys(group.strip() for group in groups if group.strip()))
        if email and not valid_email(email):
            raise ValueError("Enter a valid email address, or leave it blank.")
        if len(email) > 254:
            raise ValueError("The email address is too long.")

        with self._write_lock, self.store.lock():
            db = self.store.load()
            if username not in {user["username"] for user in self.list_users()}:
                raise ValueError(f"No data-server account named '{username}'.")
            missing = sorted(set(groups) - set(db["groups"]))
            if missing:
                raise ValueError("Create these groups first: " + ", ".join(missing))
            if profile:
                path = self.store.profile_path(profile)
                if not path.is_file():
                    raise ValueError(f"No profile named '{profile}'.")
                self.store.load_profile(profile)
            record = db["users"].setdefault(username, {"email": "", "groups": [], "profile": ""})
            record["email"] = email
            record["groups"] = groups
            record["profile"] = profile
            sync_group_file_access(self.home, db, self.store.save)
        return {"username": username, "email": email, "groups": groups, "profile": profile}

    def email_user_setup(self, username: str, values: dict[str, Any]) -> dict[str, Any]:
        """Set a known password and email it with the user's resolved profile."""
        if not isinstance(username, str) or not _USERNAME.fullmatch(username):
            raise ValueError("ECCE usernames must contain letters and numbers only.")
        password = values.get("password", "")
        password_again = values.get("passwordAgain", "")
        client_location = values.get("clientLocation", "remote")
        if not isinstance(password, str) or not isinstance(password_again, str):
            raise ValueError("Password fields must be text.")
        if not isinstance(client_location, str):
            raise ValueError("Client location must be local or remote.")
        if not password or password != password_again:
            raise ValueError("Enter the same non-empty password twice.")
        if len(password) > 4096 or any(char in password for char in "\r\n\x00"):
            raise ValueError("The password is too long or contains a line break.")
        if client_location not in {"local", "remote"}:
            raise ValueError("Client location must be local or remote.")
        mailer = os.environ.get("ECCE_SENDMAIL") or shutil.which("sendmail")
        if not mailer:
            raise ValueError("No sendmail-compatible mailer is configured.")
        sender = os.environ.get("ECCE_TUI_FROM", f"ecce@{socket.getfqdn()}")
        if "\r" in sender or "\n" in sender:
            raise ValueError("ECCE_TUI_FROM must be a single email address line.")

        with self._write_lock, self.store.lock():
            db = self.store.load()
            if username not in {user["username"] for user in self.list_users()}:
                raise ValueError(f"No data-server account named '{username}'.")
            record = db["users"].get(username)
            if record is None:
                raise ValueError(f"No managed details for '{username}'.")
            address = str(record.get("email", "")).strip()
            if not valid_email(address):
                raise ValueError(f"Add a valid email address for '{username}' first.")

            direct_profile = str(record.get("profile", "")).strip()
            if direct_profile:
                profile = self.store.load_profile(direct_profile)
            else:
                selected = []
                for group in record.get("groups", []):
                    details = db["groups"].get(group)
                    if not details or not details.get("profile"):
                        raise ValueError(f"Group '{group}' has no assigned configuration profile.")
                    selected.append(self.store.load_profile(details["profile"]))
                if not selected:
                    raise ValueError("Assign a profile directly or through a group before emailing configuration.")
                profile = combine_profiles(selected)

            for server in profile["dataServers"]:
                server["username"] = username
            if client_location == "remote":
                for server in profile["dataServers"]:
                    host = (urlsplit(server["url"]).hostname or "").lower()
                    try:
                        loopback = ipaddress.ip_address(host).is_loopback
                    except ValueError:
                        loopback = host == "localhost" or host.endswith(".localhost")
                    if loopback:
                        raise ValueError(
                            f"Server '{server['name']}' uses a loopback URL; set a client-reachable URL before remote delivery.")

            output = self.store.root / "users" / f"{username}.json"
            save_profile(output, profile)
            attachment = output.read_bytes()

        rc, result = self.commands.run(
            "ecce-dataserver-adduser", "--passwd", username,
            input_text=password + "\n")
        if rc:
            raise ValueError(result or "Could not set the data-server password; email was not sent.")

        message = EmailMessage()
        message["To"] = address
        message["From"] = sender
        message["Subject"] = "Your ECCE data-server account and client configuration"
        message.set_content(
            f"Hello {username},\n\nYour ECCE data-server login is:\n"
            f"Username: {username}\nPassword: {password}\n\n"
            "Your ECCE client configuration is attached. In ECCE, open Preferences "
            "and choose Load Configuration. The configuration does not contain "
            "data-server or compute-resource passwords.\n")
        message.add_attachment(attachment, maintype="application", subtype="json",
                               filename="ecce-configuration.json")
        try:
            sent = subprocess.run(mailer_command(mailer, address), input=message.as_bytes(),
                                  stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                  timeout=30, check=False)
        except (OSError, subprocess.TimeoutExpired) as exc:
            raise ValueError(f"Password was updated, but email delivery failed: {exc}") from exc
        if sent.returncode:
            detail = sent.stderr.decode("utf-8", errors="replace")[-2000:]
            raise ValueError("Password was updated, but email delivery failed: " +
                             (detail or "Mailer returned an error."))
        return {"username": username, "email": address, "profilePath": str(output)}

    def list_groups(self) -> list[dict[str, Any]]:
        db = self.store.load()
        result = []
        for name, details in sorted(db["groups"].items()):
            members = [username for username, record in db["users"].items()
                       if name in record.get("groups", [])]
            result.append({
                "name": name,
                "profile": details.get("profile", ""),
                "members": len(members),
                "fileAccess": details.get("fileAccess", "none"),
            })
        return result

    def create_group(self, values: dict[str, Any]) -> dict[str, Any]:
        name = values.get("name", "")
        profile = values.get("profile", "")
        policy = values.get("fileAccess", "none")
        if not all(isinstance(value, str) for value in (name, profile, policy)):
            raise ValueError("Group fields must be text.")
        name = self.store.safe_name(name.strip())
        profile = profile.strip()
        self._validate_group_settings(profile, policy)
        with self._write_lock, self.store.lock():
            db = self.store.load()
            if name in db["groups"]:
                raise ValueError(f"Group '{name}' already exists.")
            db["groups"][name] = {"profile": profile, "fileAccess": policy}
            sync_group_file_access(self.home, db, self.store.save)
        return {"name": name, "profile": profile, "members": 0, "fileAccess": policy}

    def update_group(self, name: str, values: dict[str, Any]) -> dict[str, Any]:
        if not isinstance(name, str):
            raise ValueError("Group name must be text.")
        name = self.store.safe_name(name)
        profile = values.get("profile", "")
        policy = values.get("fileAccess", "none")
        if not isinstance(profile, str) or not isinstance(policy, str):
            raise ValueError("Group fields must be text.")
        profile = profile.strip()
        self._validate_group_settings(profile, policy)
        with self._write_lock, self.store.lock():
            db = self.store.load()
            if name not in db["groups"]:
                raise ValueError(f"No group named '{name}'.")
            db["groups"][name]["profile"] = profile
            db["groups"][name]["fileAccess"] = policy
            sync_group_file_access(self.home, db, self.store.save)
        return next(group for group in self.list_groups() if group["name"] == name)

    def _validate_group_settings(self, profile: str, policy: str) -> None:
        if policy not in {"none", "read", "readwrite"}:
            raise ValueError("Choose no access, read access, or read/write access.")
        if profile:
            path = self.store.profile_path(profile)
            if not path.is_file():
                raise ValueError(f"No profile named '{profile}'.")
            self.store.load_profile(profile)

    def list_profiles(self) -> list[dict[str, Any]]:
        result = []
        for path in sorted(self.store.profiles_dir.glob("*.json")):
            try:
                profile = self.store.load_profile(path.stem)
                result.append({
                    "name": path.stem,
                    "dataServers": len(profile["dataServers"]),
                    "computeResources": len(profile["computeResources"]),
                    "codes": len(profile["jobCreationCodes"]),
                    "error": "",
                })
            except (ProfileError, StoreError) as exc:
                result.append({"name": path.stem, "dataServers": 0,
                               "computeResources": 0, "codes": 0, "error": str(exc)})
        return result

    def create_profile(self, name: str) -> dict[str, Any]:
        """Create an empty client profile using the same file format as the TUI."""
        with self._write_lock, self.store.lock():
            name = self.store.safe_name(name)
            destination = self.store.profile_path(name)
            if destination.exists():
                raise ValueError(f"Profile '{name}' already exists.")
            save_profile(destination, empty_profile())
        return next(profile for profile in self.list_profiles() if profile["name"] == name)

    def set_profile_catalog_item(self, name: str, section: str, item_id: str,
                                 attached: bool) -> dict[str, Any]:
        """Attach or detach a shared catalog entry from a profile."""
        if section not in {"dataServers", "computeResources"}:
            raise ValueError("Choose dataServers or computeResources.")
        with self._write_lock, self.store.lock():
            name = self.store.safe_name(name)
            if not self.store.profile_path(name).is_file():
                raise ValueError(f"No profile named '{name}'.")
            catalog = self.store.load_catalog()
            item = catalog[section].get(item_id)
            if item is None:
                raise ValueError("No catalog entry with that ID.")
            db = self.store.load()
            assignments = db["profileCatalogs"].setdefault(
                name, {"dataServers": [], "computeResources": []})
            refs = assignments.setdefault(section, [])
            if attached:
                effective = self.store.load_profile(name)
                if any(entry["name"].casefold() == item["name"].casefold()
                       for entry in effective[section]):
                    raise ValueError("This profile already contains a resource with that name.")
                refs.append(item_id)
            else:
                if item_id not in refs:
                    raise ValueError("That catalog item is not attached to this profile.")
                refs.remove(item_id)
            self.store.save(db)
        return self.get_profile(name)

    def get_profile(self, name: str) -> dict[str, Any]:
        name = self.store.safe_name(name)
        if not self.store.profile_path(name).is_file():
            raise ValueError(f"No profile named '{name}'.")
        db = self.store.load()
        catalog = self.store.load_catalog()
        assigned = db["profileCatalogs"].get(name, {})
        profile = load_profile(self.store.profile_path(name))
        attached = {}
        for section in ("dataServers", "computeResources"):
            attached[section] = [
                {"id": item_id, "name": catalog[section][item_id]["name"]}
                for item_id in assigned.get(section, [])
                if item_id in catalog[section]
            ]
        return {"name": name, "dataServers": [entry["name"] for entry in profile["dataServers"]],
                "computeResources": [entry["name"] for entry in profile["computeResources"]],
                "codes": profile["jobCreationCodes"], "attached": attached}

    def list_job_creation_codes(self) -> list[str]:
        return available_codes(self.ecce_home)

    def save_profile_job_creation_codes(self, name: str, selected: Any) -> dict[str, Any]:
        if not isinstance(selected, list) or any(not isinstance(code, str) for code in selected):
            raise ValueError("Job creation codes must be a list of names.")
        with self._write_lock, self.store.lock():
            name = self.store.safe_name(name)
            path = self.store.profile_path(name)
            if not path.is_file():
                raise ValueError(f"No profile named '{name}'.")
            profile = load_profile(path)
            available = set(self.list_job_creation_codes())
            unavailable = set(profile["jobCreationCodes"]) - available
            unknown = set(selected) - available - unavailable
            if unknown:
                raise ValueError("Choose only job creation codes available in ECCE.")
            profile["jobCreationCodes"] = sorted(set(selected), key=str.casefold)
            save_profile(path, profile)
        return self.get_profile(name)

    def list_catalog(self, section: str) -> list[dict[str, Any]]:
        if section not in {"dataServers", "computeResources"}:
            raise ValueError("Unknown catalog section.")
        catalog = self.store.load_catalog()
        result = []
        for item_id, entry in sorted(
                catalog[section].items(), key=lambda pair: pair[1]["name"].casefold()):
            if section == "dataServers":
                address = entry["url"]
                if "@" in urlsplit(address).netloc:
                    address = "[server URL with user information redacted]"
                details = "TLS certificate pinned" if entry.get("tlsCertificatePem") else "System certificate store"
            else:
                address = entry["host"]
                details = f"{len(entry['codes'])} codes, {len(entry['queues'])} queues"
            result.append({"id": item_id, "name": entry["name"],
                           "address": address, "details": details})
        return result

    def get_compute_resource(self, item_id: str) -> dict[str, Any]:
        catalog = self.store.load_catalog()
        entry = catalog["computeResources"].get(item_id)
        if entry is None:
            raise ValueError("No compute resource with that ID.")
        candidate = {
            "format": "ecce-configuration", "version": PROFILE_VERSION,
            "dataServers": [], "computeResources": [entry], "jobCreationCodes": [],
        }
        return normalize_profile(candidate)["computeResources"][0]

    def get_data_server(self, item_id: str) -> dict[str, Any]:
        catalog = self.store.load_catalog()
        entry = catalog["dataServers"].get(item_id)
        if entry is None:
            raise ValueError("No data server with that ID.")
        candidate = {
            "format": "ecce-configuration", "version": 2,
            "dataServers": [entry], "computeResources": [], "jobCreationCodes": [],
        }
        return normalize_profile(candidate)["dataServers"][0]

    def save_data_server(self, values: dict[str, Any], item_id: str = "") -> dict[str, Any]:
        with self._write_lock, self.store.lock():
            return self._save_data_server(values, item_id)

    def _save_data_server(self, values: dict[str, Any], item_id: str) -> dict[str, Any]:
        name = values.get("name", "")
        url = values.get("url", "")
        pem = values.get("tlsCertificatePem", "")
        if not all(isinstance(value, str) for value in (name, url, pem)):
            raise ValueError("Data-server fields must be text.")
        if "PRIVATE KEY" in pem:
            raise ValueError("A data-server definition can contain only the public TLS certificate.")
        if pem:
            try:
                checked = subprocess.run(
                    ["openssl", "x509", "-noout", "-checkend", "0"], input=pem, text=True,
                    stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=15, check=False,
                )
            except (OSError, subprocess.TimeoutExpired) as exc:
                raise ValueError(f"Could not validate the TLS certificate with openssl: {exc}") from exc
            if checked.returncode:
                detail = checked.stderr.decode("utf-8", errors="replace") if isinstance(checked.stderr, bytes) else checked.stderr
                raise ValueError("The public TLS certificate is invalid or expired. " + detail.strip())
        candidate = {
            "format": "ecce-configuration", "version": 2,
            "dataServers": [{"name": name, "url": url, "tlsCertificatePem": pem,
                             "username": values.get("username", "")}],
            "computeResources": [], "jobCreationCodes": [],
        }
        entry = normalize_profile(candidate)["dataServers"][0]
        catalog = self.store.load_catalog()
        if item_id and item_id not in catalog["dataServers"]:
            raise ValueError("The data server no longer exists.")
        for other_id, other in catalog["dataServers"].items():
            if other_id != item_id and other["name"].casefold() == entry["name"].casefold():
                raise ValueError(f"A data server named '{entry['name']}' already exists.")
        if item_id:
            db = self.store.load()
            for profile_name, refs in db["profileCatalogs"].items():
                if item_id not in refs.get("dataServers", []):
                    continue
                embedded = load_profile(self.store.profile_path(profile_name))["dataServers"]
                other_names = {server["name"].casefold() for server in embedded}
                other_names.update(
                    catalog["dataServers"][other_ref]["name"].casefold()
                    for other_ref in refs.get("dataServers", []) if other_ref != item_id
                )
                if entry["name"].casefold() in other_names:
                    raise ValueError(
                        f"'{entry['name']}' would duplicate a server in profile '{profile_name}'.")
        item_id = item_id or self.store.new_catalog_id()
        catalog["dataServers"][item_id] = entry
        self.store.save_catalog(catalog)
        return {"id": item_id, "name": entry["name"], "url": entry["url"],
                "tlsCertificatePinned": bool(entry["tlsCertificatePem"])}

    def save_compute_resource(self, values: dict[str, Any], item_id: str = "") -> dict[str, Any]:
        with self._write_lock, self.store.lock():
            return self._save_compute_resource(values, item_id)

    def _save_compute_resource(self, values: dict[str, Any], item_id: str) -> dict[str, Any]:
        # The one save path for the web dashboard and the Textual screen.
        text_fields = ("name", "host", "queueManager")
        if any(not isinstance(values.get(field, ""), str) for field in text_fields):
            raise ValueError("Compute resource text fields must be strings.")
        entry = {field: values.get(field, "") for field in text_fields}
        for field in ("processors", "nodes"):
            value = values.get(field)
            if isinstance(value, bool) or not isinstance(value, int):
                raise ValueError(f"{field} must be an integer.")
            entry[field] = value
        # Stored profiles (and get_compute_resource) carry 0/1, the forms send
        # true/false; both must save.
        allocation = values.get("allocationAccounts", False)
        if not isinstance(allocation, (bool, int)) or allocation not in (0, 1):
            raise ValueError("Allocation accounts must be true/false or 0/1.")
        entry["allocationAccounts"] = bool(allocation)
        for field in ("codes", "queues", "settings"):
            if not isinstance(values.get(field, []), list):
                raise ValueError(f"{field} must be a JSON list.")
            entry[field] = values.get(field, [])

        catalog = self.store.load_catalog()
        if item_id and item_id not in catalog["computeResources"]:
            raise ValueError("The compute resource no longer exists.")
        # Neither editor shows these (#1286); keep what the client profile set.
        old = catalog["computeResources"].get(item_id, {}) if item_id else {}
        for field in ("moreSettings", "runDirectory"):
            if field in values:
                entry[field] = values[field]
            elif field in old:
                entry[field] = old[field]
        old_codes = {code["name"]: code for code in old.get("codes", [])}
        entry["codes"] = [dict(code) if isinstance(code, dict) else code for code in entry["codes"]]
        for code in entry["codes"]:
            if not isinstance(code, dict) or not isinstance(code.get("name"), str):
                continue  # normalize_profile reports it
            kept = old_codes.get(code["name"]) or {}
            if "moreSettings" in kept and "moreSettings" not in code:
                code["moreSettings"] = kept["moreSettings"]
        candidate = {
            "format": "ecce-configuration", "version": PROFILE_VERSION,
            "dataServers": [], "computeResources": [entry], "jobCreationCodes": [],
        }
        entry = normalize_profile(candidate)["computeResources"][0]
        for other_id, other in catalog["computeResources"].items():
            if other_id != item_id and other["name"].casefold() == entry["name"].casefold():
                raise ValueError(f"A compute resource named '{entry['name']}' already exists.")
        if item_id:
            db = self.store.load()
            for profile_name, refs in db["profileCatalogs"].items():
                if item_id not in refs.get("computeResources", []):
                    continue
                embedded = load_profile(self.store.profile_path(profile_name))["computeResources"]
                other_names = {resource["name"].casefold() for resource in embedded}
                other_names.update(
                    catalog["computeResources"][other_ref]["name"].casefold()
                    for other_ref in refs.get("computeResources", [])
                    if other_ref != item_id
                )
                if entry["name"].casefold() in other_names:
                    raise ValueError(
                        f"'{entry['name']}' would duplicate a resource in profile '{profile_name}'.")
        item_id = item_id or self.store.new_catalog_id()
        catalog["computeResources"][item_id] = entry
        self.store.save_catalog(catalog)
        return {"id": item_id, "name": entry["name"], "host": entry["host"],
                "codes": len(entry["codes"]), "queues": len(entry["queues"])}
