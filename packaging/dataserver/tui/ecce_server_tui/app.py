"""Numbered terminal interface for ECCE server administration."""

from __future__ import annotations

import getpass
import ipaddress
import csv
import json
import os
import re
import secrets
import shutil
import socket
import stat
import string
import subprocess
import tempfile
import sys
from email.message import EmailMessage
from pathlib import Path
from typing import Any
from urllib.parse import urlsplit

from .profiles import (
    ProfileError,
    combine_profiles,
    empty_profile,
    load_profile,
    normalize_profile,
    save_profile,
)
from .store import Store, StoreError


_USER = re.compile(r"^[A-Za-z0-9]+$")
_EMAIL = re.compile(r"^[^\s@]+@[^\s@]+\.[^\s@]+$")
_SETTINGS = (
    "shell", "sourceFile", "allocationCommand", "frontendMachine",
    "frontendBypass", "perlPath", "pythonPath", "qmgrPath", "libPath", "xappsPath",
    "noRemoteAccess", "userSubmit", "singleConnect", "checkScratch",
    "isSameDomain",
)


def _profile_template() -> dict[str, Any]:
    return empty_profile()


class ServerTUI:
    def __init__(self) -> None:
        if os.geteuid() == 0:
            raise RuntimeError("Run ecce-server-tui as the account that owns this data server, not as root.")
        self.home = Path(os.environ.get("ECCE_REALUSERHOME", str(Path.home()))).expanduser().resolve()
        try:
            if self.home.stat().st_uid != os.geteuid():
                raise RuntimeError("ECCE_REALUSERHOME must be owned by the account running the TUI.")
        except OSError as exc:
            raise RuntimeError(f"Cannot access ECCE_REALUSERHOME: {exc}") from exc
        self.ecce_home = Path(os.environ.get("ECCE_HOME", "/opt/ecce")).expanduser().resolve()
        self.store = Store(self.home)

    def run(self) -> None:
        while True:
            print("\nECCE data server administration")
            print("1. Control data server")
            print("2. Manage users")
            print("3. Manage groups and user types")
            print("4. Manage client configuration profiles")
            print("0. Exit")
            choice = input("Choice: ").strip()
            try:
                if choice == "1":
                    self.server_menu()
                elif choice == "2":
                    self.users_menu()
                elif choice == "3":
                    self.groups_menu()
                elif choice == "4":
                    self.profiles_menu()
                elif choice == "0":
                    return
                else:
                    print("Choose one of the listed numbers.")
            except (ProfileError, StoreError, OSError, ValueError) as exc:
                print(f"Error: {exc}")
            input("Press Enter to continue...")

    def _command(self, script: str, *args: str, input_text: str | None = None) -> tuple[int, str]:
        path = self.ecce_home / "bin" / script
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
        output = result.stdout[-12000:]
        return result.returncode, output.strip()

    def server_menu(self) -> None:
        rc, output = self._command("ecce-dataserver-status")
        print("\nCurrent data-server status")
        print(output or ("Status check completed." if rc == 0 else "Status check failed."))
        while True:
            print("\nControl data server")
            print("1. Show status")
            print("2. Start data server")
            print("3. Stop data server")
            print("4. Generate TLS certificate")
            print("5. Install certificate and enable TLS")
            print("0. Back")
            choice = input("Choice: ").strip()
            if choice == "0":
                return
            if choice == "3" and input("Stop the data server? [y/N] ").strip().lower() != "y":
                continue
            if choice == "4":
                force = input("Replace an existing certificate/key? [y/N] ").strip().lower() == "y"
                rc, output = self._command(
                    "ecce-dataserver-cert-generate", *( ["--force"] if force else [] )
                )
            elif choice == "5":
                cert = input("Path to certificate PEM: ").strip()
                key = input("Path to matching private key: ").strip()
                if not cert or not key:
                    print("Certificate and key paths are required.")
                    continue
                if input("Install this pair and enable TLS for the data server and broker? [y/N] ").strip().lower() != "y":
                    continue
                try:
                    validity = subprocess.run(
                        ["openssl", "x509", "-in", cert, "-noout", "-checkend", "0"],
                        stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                        timeout=15, check=False,
                    )
                except (OSError, subprocess.TimeoutExpired) as exc:
                    print(f"Could not validate the certificate with openssl: {exc}")
                    continue
                if validity.returncode != 0:
                    detail = validity.stderr.decode("utf-8", errors="replace").strip()
                    print(f"The certificate is invalid or expired. {detail}")
                    continue
                rc, output = self._command(
                    "ecce-remote-setup", "--server", "--tls", "--cert", cert, "--key", key
                )
            elif choice in {"1", "2", "3"}:
                script = {"1": "ecce-dataserver-status", "2": "ecce-dataserver-start",
                          "3": "ecce-dataserver-stop"}[choice]
                rc, output = self._command(script)
            else:
                print("Choose one of the listed numbers.")
                continue
            print(output or ("Completed." if rc == 0 else "Command failed without output."))

    def _database(self) -> dict[str, Any]:
        return self.store.load()

    def users_menu(self) -> None:
        while True:
            print("\nManage users")
            print("1. List users")
            print("2. Add user and send client configuration")
            print("3. Bulk import users from CSV")
            print("4. Change user password")
            print("5. Update user email and resend configuration")
            print("6. Delete user account")
            print("0. Back")
            choice = input("Choice: ").strip()
            if choice == "0":
                return
            if choice == "1":
                self.list_users()
            elif choice == "2":
                self.add_user()
            elif choice == "3":
                path = input("CSV file path: ").strip()
                groups = input("Groups for these users (comma separated): ").strip()
                profile = input("Profile override [optional]: ").strip()
                location = input("Client location: [l]ocal to server, [r]emote: ").strip().lower()
                try:
                    result = self.import_users_csv(path, groups, profile, location)
                    for line in result:
                        print(line)
                except (OSError, ValueError, StoreError, ProfileError) as exc:
                    print(f"CSV import was not started: {exc}")
            elif choice == "4":
                self.change_password()
            elif choice == "5":
                self.update_email_and_resend()
            elif choice == "6":
                self.delete_user()
            else:
                print("Choose one of the listed numbers.")

    def list_users(self) -> None:
        db = self._database()
        users = self._server_accounts()
        if not users:
            print("No data-server accounts found.")
            return
        for username in sorted(users):
            record = db["users"].get(username, {})
            profile = record.get("profile", "")
            if not profile:
                profile = ", ".join(sorted({
                    db["groups"].get(group, {}).get("profile", "")
                    for group in record.get("groups", [])
                } - {""})) or "(group profiles not assigned)"
            print(f"{username}: {record.get('email') or '(no email)'}; "
                  f"groups: {', '.join(record.get('groups', [])) or '(none)'}; "
                  f"profile: {profile}")

    def _server_accounts(self) -> set[str]:
        account_file = self.home / ".ECCE" / "dataserver" / "users"
        accounts: set[str] = set()
        try:
            for line in account_file.read_text(encoding="utf-8").splitlines():
                username, separator, _hash = line.partition(":")
                if separator and _USER.fullmatch(username):
                    accounts.add(username)
        except FileNotFoundError:
            pass
        return accounts

    @staticmethod
    def _email(value: str) -> str:
        value = value.strip()
        if value and not _EMAIL.fullmatch(value):
            raise ValueError("Enter a valid email address, or leave it blank.")
        return value

    @staticmethod
    def _random_password() -> str:
        alphabet = string.ascii_letters + string.digits
        alphabet = "".join(char for char in alphabet if char not in "0O1lI")
        return "".join(secrets.choice(alphabet) for _ in range(16))

    def email_user_credentials(self, username: str, address: str, password: str) -> tuple[bool, str]:
        mailer = os.environ.get("ECCE_SENDMAIL") or shutil.which("sendmail")
        if not mailer:
            return False, "No sendmail-compatible mailer is configured."
        message = EmailMessage()
        message["To"] = address
        sender = os.environ.get("ECCE_TUI_FROM", f"ecce@{socket.getfqdn()}")
        if "\r" in sender or "\n" in sender:
            return False, "ECCE_TUI_FROM must be a single email address line."
        message["From"] = sender
        message["Subject"] = "Your ECCE data-server account"
        message.set_content(
            f"Hello {username},\n\n"
            "Your ECCE data-server account has been created.\n\n"
            f"Username: {username}\nPassword: {password}\n\n"
            "A separate email will contain your ECCE client configuration.\n"
        )
        try:
            result = subprocess.run(
                [mailer, "-t", "-oi"], input=message.as_bytes(),
                stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                timeout=30, check=False,
            )
        except (OSError, subprocess.TimeoutExpired) as exc:
            return False, str(exc)
        if result.returncode:
            detail = result.stderr.decode("utf-8", errors="replace")[-2000:]
            return False, detail or "Mailer returned an error."
        return True, ""

    def import_users_csv(self, path_text: str, groups_text: str,
                         profile_name: str, client_location: str) -> list[str]:
        """Create users from a heading-based CSV and mail credentials/profile separately."""
        path = Path(path_text).expanduser()
        if not path.is_file():
            raise ValueError(f"CSV file does not exist: {path}")
        db = self._database()
        groups = list(dict.fromkeys(part.strip() for part in groups_text.split(",") if part.strip()))
        missing_groups = sorted(set(groups) - set(db["groups"]))
        if missing_groups:
            raise ValueError("Create these groups first: " + ", ".join(missing_groups))
        profile_name = profile_name.strip()
        if profile_name:
            self.store.load_profile(profile_name)
        target = client_location.strip().lower()
        if target not in {"l", "r", "local", "remote"}:
            raise ValueError("Client location must be local or remote.")
        target = "l" if target in {"l", "local"} else "r"
        with path.open("r", encoding="utf-8-sig", newline="") as source:
            reader = csv.DictReader(source)
            if not reader.fieldnames:
                raise ValueError("The CSV file must have a header row.")
            normalized_headers = [" ".join((header or "").strip().casefold().split())
                                  for header in reader.fieldnames]
            if len(normalized_headers) != len(set(normalized_headers)):
                raise ValueError("The CSV file contains duplicate column headings.")
            group_columns = [header for header in normalized_headers
                             if header in {"group", "groups", "group assignment"}]
            if len(group_columns) > 1:
                raise ValueError("Use only one 'group', 'groups', or 'group assignment' column.")
            required = {"username", "email"}
            if not required.issubset(normalized_headers):
                raise ValueError("CSV headings must include 'username' and 'email'.")
            rows: list[dict[str, str]] = []
            seen: set[str] = set()
            existing = self._server_accounts()
            for line_number, raw in enumerate(reader, start=2):
                if None in raw:
                    raise ValueError(f"CSV line {line_number}: row has more values than the header.")
                row: dict[str, str] = {}
                for key, value in raw.items():
                    normalized = " ".join((key or "").strip().casefold().split())
                    row[normalized] = (value or "").strip()
                if not any(row.values()):
                    continue
                username = row.get("username", "")
                if not _USER.fullmatch(username):
                    raise ValueError(f"CSV line {line_number}: username must contain letters and numbers only.")
                if username in seen:
                    raise ValueError(f"CSV line {line_number}: username '{username}' appears more than once.")
                seen.add(username)
                email = self._email(row.get("email", ""))
                if not email:
                    raise ValueError(f"CSV line {line_number}: email is required.")
                if username in db["users"] or username in existing:
                    raise ValueError(f"CSV line {line_number}: account '{username}' already exists.")
                row_groups_text = row.get(group_columns[0], "") if group_columns else ""
                row_groups_text = row_groups_text or groups_text
                row_groups = list(dict.fromkeys(
                    part.strip() for part in re.split(r"[,;]", row_groups_text) if part.strip()))
                missing = sorted(set(row_groups) - set(db["groups"]))
                if missing:
                    raise ValueError(f"CSV line {line_number}: unknown group(s): {', '.join(missing)}.")
                row_profile = row.get("profile", "") or profile_name
                if row_profile:
                    self.store.load_profile(row_profile)
                if not row_groups and not row_profile:
                    raise ValueError(f"CSV line {line_number}: assign a group or profile in the CSV or import form.")
                user_record = {"email": email, "groups": row_groups, "profile": row_profile}
                resolved_profile = self._user_profile(user_record, db)
                self._validate_client_location(resolved_profile, target)
                password = row.get("password", "") or self._random_password()
                if "\n" in password or "\r" in password or not password:
                    raise ValueError(f"CSV line {line_number}: password must be a non-empty single line.")
                first = row.get("first name", "") or username
                last = row.get("last name", "") or username
                if any(char in first + last for char in "\r\n"):
                    raise ValueError(f"CSV line {line_number}: names cannot contain line breaks.")
                rows.append({"username": username, "email": email, "password": password,
                             "first": first, "last": last, "groups": row_groups,
                             "profile": row_profile})
        if not rows:
            raise ValueError("The CSV file contains no user rows.")

        outcomes: list[str] = []
        for row in rows:
            username, password, email = row["username"], row["password"], row["email"]
            code, output = self._command(
                "ecce-dataserver-adduser", "--stdin", username, row["first"], row["last"],
                input_text=password + "\n")
            if code:
                outcomes.append(f"{username}: account creation failed: {output or 'unknown error'}")
                continue
            record = {"email": email, "groups": row["groups"], "profile": row["profile"]}
            db["users"][username] = record
            self._sync_group_file_access(db)
            self.store.save(db)
            credentials_ok, detail = self.email_user_credentials(username, email, password)
            outcomes.append(f"{username}: credentials email " +
                            ("sent" if credentials_ok else f"failed ({detail})"))
            try:
                self.deliver_user_profile(username, record, target)
                outcomes.append(f"{username}: configuration email attempted separately")
            except (OSError, ValueError, StoreError, ProfileError) as exc:
                outcomes.append(f"{username}: configuration email failed ({exc})")
        return outcomes

    def add_user(self) -> None:
        db = self._database()
        username = input("Username (letters and numbers): ").strip()
        if not _USER.fullmatch(username):
            raise ValueError("ECCE usernames must contain letters and numbers only.")
        if username in db["users"]:
            raise ValueError(f"User '{username}' is already managed by the TUI.")
        existing_account = username in self._server_accounts()
        if existing_account:
            if input(f"Data-server account '{username}' already exists. Add profile/email details to it? [y/N] ").strip().lower() != "y":
                return
        first = input("First name [optional]: ").strip() or username
        last = input("Last name [optional]: ").strip() or username
        email = self._email(input("Email address [optional]: "))
        groups = sorted(db["groups"])
        selected_group = ""
        if groups:
            print("Available user types/groups: " + ", ".join(groups))
            selected_group = input("Assign group [blank for none]: ").strip()
            if selected_group and selected_group not in db["groups"]:
                raise ValueError(f"No group named '{selected_group}'.")
        else:
            print("Create a group and assign a configuration profile before sending a client profile.")

        profile = input("Client profile override [blank to use group profile]: ").strip()
        if profile:
            path = self.store.profile_path(profile)
            if not path.is_file():
                raise ValueError(f"No profile named '{profile}'.")
            self.store.load_profile(profile)
        record = {"email": email, "groups": [selected_group] if selected_group else [],
                  "profile": profile}
        client_location = ""
        if email and (selected_group or profile):
            self._user_profile(record, db)
            client_location = input("Client location: [l]ocal to server, [r]emote: ").strip().lower()
            self._validate_client_location(self._user_profile(record, db), client_location)

        if not existing_account:
            password = getpass.getpass("Initial data-server password: ")
            if not password:
                raise ValueError("The password cannot be empty.")
            if getpass.getpass("Repeat password: ") != password:
                raise ValueError("The passwords do not match.")
            rc, output = self._command(
                "ecce-dataserver-adduser", "--stdin", username, first, last,
                input_text=password + "\n",
            )
            if output:
                print(output)
            if rc != 0:
                print("The account was not added to TUI metadata because account creation failed.")
                return

        db["users"][username] = record
        self._sync_group_file_access(db)
        self.store.save(db)
        if email and (selected_group or profile):
            self.deliver_user_profile(username, record, client_location)
        elif email:
            print("User created with an email address. Assign a group with a profile to send configuration.")
        else:
            print("User created. Add an email address and group later to send a client profile.")

    def change_password(self) -> None:
        username = input("Username: ").strip()
        if not _USER.fullmatch(username):
            raise ValueError("ECCE usernames must contain letters and numbers only.")
        password = getpass.getpass("New password: ")
        if not password or getpass.getpass("Repeat new password: ") != password:
            raise ValueError("The passwords are empty or do not match.")
        rc, output = self._command("ecce-dataserver-adduser", "--passwd", username,
                                   input_text=password + "\n")
        print(output or ("Password changed." if rc == 0 else "Password change failed."))

    def update_email_and_resend(self) -> None:
        db = self._database()
        username = input("Username: ").strip()
        record = db["users"].get(username)
        if record is None:
            raise ValueError(f"No TUI-managed user named '{username}'.")
        email = self._email(input("Email address: "))
        if not email:
            raise ValueError("An email address is required for configuration delivery.")
        record["email"] = email
        self.store.save(db)
        self.deliver_user_profile(username, record)

    def delete_user(self) -> None:
        db = self._database()
        username = input("Username to delete: ").strip()
        if not _USER.fullmatch(username) or username not in self._server_accounts():
            raise ValueError(f"No data-server account named '{username}'.")
        if input(f"Revoke data-server login for '{username}'? [y/N] ").strip().lower() != "y":
            return
        delete_data = input("Permanently delete this user's stored data too? [y/N] ").strip().lower() == "y"
        if delete_data and input("This permanently removes the user's data directory. Confirm [y/N]: ").strip().lower() != "y":
            return
        args = [username, "--yes"]
        if delete_data:
            args.append("--delete-data")
        rc, output = self._command("ecce-dataserver-deluser", *args)
        print(output or ("User deleted." if rc == 0 else "User deletion failed."))
        if rc == 0:
            if username in db["users"]:
                db["users"][username]["groups"] = []
                self._sync_group_file_access(db)
            db["users"].pop(username, None)
            self.store.save(db)
            generated_profile = self.store.root / "users" / f"{username}.json"
            try:
                generated_profile.unlink()
            except FileNotFoundError:
                pass

    def groups_menu(self) -> None:
        while True:
            print("\nManage groups and user types")
            print("1. List groups")
            print("2. Create group")
            print("3. Assign a configuration profile to a group")
            print("4. Add user to group")
            print("5. Remove user from group")
            print("6. Delete group")
            print("7. Set group file access policy")
            print("0. Back")
            choice = input("Choice: ").strip()
            if choice == "0":
                return
            if choice == "1":
                db = self._database()
                if not db["groups"]:
                    print("No groups defined.")
                for name, value in sorted(db["groups"].items()):
                    policy = value.get("fileAccess", "none")
                    print(f"{name}: profile {value.get('profile') or '(unassigned)'}; "
                          f"member file access: {policy}")
            elif choice == "2":
                self.create_group()
            elif choice == "3":
                self.assign_profile_to_group()
            elif choice == "4":
                self.change_membership(add=True)
            elif choice == "5":
                self.change_membership(add=False)
            elif choice == "6":
                self.delete_group()
            elif choice == "7":
                self.set_group_file_access()
            else:
                print("Choose one of the listed numbers.")

    def create_group(self) -> None:
        db = self._database()
        name = self.store.safe_name(input("Group/user-type name: ").strip())
        if name in db["groups"]:
            raise ValueError(f"Group '{name}' already exists.")
        db["groups"][name] = {"profile": "", "fileAccess": "none"}
        self.store.save(db)
        print(f"Created group '{name}'. Assign a profile to it next.")

    def assign_profile_to_group(self) -> None:
        db = self._database()
        group = input("Group name: ").strip()
        if group not in db["groups"]:
            raise ValueError(f"No group named '{group}'.")
        profiles = sorted(p.stem for p in self.store.profiles_dir.glob("*.json"))
        if not profiles:
            raise ValueError("Create or import a profile first.")
        print("Profiles: " + ", ".join(profiles))
        profile = self.store.safe_name(input("Profile name: ").strip())
        if profile not in profiles:
            raise ValueError(f"No profile named '{profile}'.")
        db["groups"][group]["profile"] = profile
        members = [u for u, r in db["users"].items() if group in r.get("groups", [])]
        for username in members:
            self._user_profile(db["users"][username], db)
        self.store.save(db)
        print(f"Assigned profile '{profile}' to group '{group}'.")
        for username in members:
            record = db["users"][username]
            if record.get("email") and input(
                    f"Send updated configuration to {username} ({record['email']})? [y/N] ").strip().lower() == "y":
                self.deliver_user_profile(username, record)

    def change_membership(self, *, add: bool) -> None:
        db = self._database()
        username = input("Username: ").strip()
        if username not in db["users"]:
            raise ValueError(f"No TUI-managed user named '{username}'.")
        group = input("Group: ").strip()
        if group not in db["groups"]:
            raise ValueError(f"No group named '{group}'.")
        memberships = db["users"][username].setdefault("groups", [])
        if add:
            if group in memberships:
                raise ValueError(f"User '{username}' is already in group '{group}'.")
            memberships.append(group)
        else:
            if group not in memberships:
                raise ValueError(f"User '{username}' is not in group '{group}'.")
            memberships.remove(group)
        self._user_profile(db["users"][username], db)
        self._sync_group_file_access(db)
        self.store.save(db)
        print(f"Updated groups for '{username}'.")
        record = db["users"][username]
        if record.get("email") and input(
                f"Send updated configuration to {username} ({record['email']})? [y/N] ").strip().lower() == "y":
            self.deliver_user_profile(username, record)

    def delete_group(self) -> None:
        db = self._database()
        group = input("Group name: ").strip()
        if group not in db["groups"]:
            raise ValueError(f"No group named '{group}'.")
        members = [u for u, r in db["users"].items() if group in r.get("groups", [])]
        if members:
            print("Remove all group members first: " + ", ".join(sorted(members)))
            return
        if input(f"Delete group '{group}'? [y/N] ").strip().lower() != "y":
            return
        del db["groups"][group]
        self._sync_group_file_access(db)
        self.store.save(db)
        print(f"Deleted group '{group}'.")

    def set_group_file_access(self) -> None:
        db = self._database()
        group = input("Group name: ").strip()
        if group not in db["groups"]:
            raise ValueError(f"No group named '{group}'.")
        print("1. No group file access")
        print("2. Group members can read one another's files")
        print("3. Group members can read and write one another's files")
        choice = input("File access policy: ").strip()
        policies = {"1": "none", "2": "read", "3": "readwrite"}
        if choice not in policies:
            raise ValueError("Choose policy 1, 2, or 3.")
        db["groups"][group]["fileAccess"] = policies[choice]
        self._sync_group_file_access(db)
        self.store.save(db)
        print(f"Updated file access policy for '{group}'.")

    def _sync_group_file_access(self, db: dict[str, Any]) -> None:
        """Apply group membership ACLs while retaining non-group shares."""
        members_by_group: dict[str, list[str]] = {
            group: [username for username, record in db["users"].items()
                    if _USER.fullmatch(username) and group in record.get("groups", [])]
            for group in db["groups"]
        }
        users_root = self.home / ".ECCE" / "dataserver" / "htdocs" / "Ecce" / "users"
        for username, record in db["users"].items():
            if not _USER.fullmatch(username):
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
                        if _USER.fullmatch(user)} if read_line else set())
            writers = ({user for user in write_line.group(1).split()
                        if _USER.fullmatch(user)} if write_line else {username})
            previous = record.get("groupFileAccess", {})
            if isinstance(previous, dict):
                readers.difference_update(previous.get("read", []))
                writers.difference_update(previous.get("write", []))

            group_readers: set[str] = set()
            group_writers: set[str] = set()
            for group in record.get("groups", []):
                details = db["groups"].get(group, {})
                policy = details.get("fileAccess", "none")
                peers = set(members_by_group.get(group, [])) - {username}
                if policy in {"read", "readwrite"}:
                    group_readers.update(peers)
                if policy == "readwrite":
                    group_writers.update(peers)
            group_readers.difference_update(group_writers)
            readers.update(group_readers)
            writers.update(group_writers)
            readers.discard(username)
            writers.add(username)
            readers.difference_update(writers)

            # The markers are also read by ECCE's Access Control dialog. Keep
            # Apache's method-level authorization in sync with those lists.
            read_users = sorted(readers | writers | {"ecceadm"})
            write_users = sorted(writers | {"ecceadm"})
            auth_name = re.search(r"(?m)^AuthName\s+.*$", current)
            realm = auth_name.group(0) if auth_name else f"AuthName Ecce-{username}"
            contents = (
                "# ECCE .htaccess File #\n#\n## DO NOT EDIT ## - file automatically generated\n#\n"
                f"#R#{' '.join(sorted(readers))}#R#\n"
                f"#RW#{' '.join(sorted(writers))}#RW#\n"
                f"{realm}\n"
                "<Limit OPTIONS HEAD GET PROPFIND>\n"
                "Allow from all\n"
                f"require user {' '.join(read_users)}\n"
                "</Limit>\n"
                "<Limit PUT DELETE PROPPATCH MKCOL COPY MOVE LOCK UNLOCK POST>\n"
                "Allow from all\n"
                f"require user {' '.join(write_users)}\n"
                "</Limit>\n"
            )
            mode = stat.S_IMODE(access_file.stat().st_mode) if access_file.exists() else 0o644
            fd, temporary = tempfile.mkstemp(prefix=".htaccess.", dir=directory)
            try:
                os.fchmod(fd, mode)
                with os.fdopen(fd, "w", encoding="utf-8") as output:
                    output.write(contents)
                    output.flush()
                    os.fsync(output.fileno())
                os.replace(temporary, access_file)
            except Exception:
                try:
                    os.close(fd)
                except OSError:
                    pass
                try:
                    os.unlink(temporary)
                except OSError:
                    pass
                raise
            record["groupFileAccess"] = {
                "read": sorted(group_readers),
                "write": sorted(group_writers),
            }

    def profiles_menu(self) -> None:
        while True:
            print("\nClient configuration profiles")
            print("1. List profiles")
            print("2. Create profile")
            print("3. Import client JSON profile")
            print("4. Add data server")
            print("5. Add compute resource")
            print("6. Export profile")
            print("0. Back")
            choice = input("Choice: ").strip()
            if choice == "0":
                return
            if choice == "1":
                for path in sorted(self.store.profiles_dir.glob("*.json")):
                    try:
                        profile = self.store.load_profile(path.stem)
                        print(f"{path.stem}: {len(profile['dataServers'])} data servers, "
                              f"{len(profile['computeResources'])} compute resources")
                    except ProfileError as exc:
                        print(f"{path.stem}: invalid profile ({exc})")
            elif choice == "2":
                self.create_profile()
            elif choice == "3":
                self.import_profile()
            elif choice == "4":
                self.edit_profile(self._choose_profile(), self.add_data_server)
            elif choice == "5":
                self.edit_profile(self._choose_profile(), self.add_compute_resource)
            elif choice == "6":
                self.export_profile()
            else:
                print("Choose one of the listed numbers.")

    def _choose_profile(self) -> tuple[str, dict[str, Any]]:
        names = sorted(p.stem for p in self.store.profiles_dir.glob("*.json"))
        if not names:
            raise ValueError("Create or import a profile first.")
        print("Profiles: " + ", ".join(names))
        name = self.store.safe_name(input("Profile name: ").strip())
        if name not in names:
            raise ValueError(f"No profile named '{name}'.")
        return name, self.store.load_profile(name)

    def edit_profile(self, selected: tuple[str, dict[str, Any]], editor: Any) -> None:
        name, _effective_profile = selected
        profile = load_profile(self.store.profile_path(name))
        editor(profile)
        save_profile(self.store.profile_path(name), profile)
        print(f"Updated profile '{name}'.")

    def create_profile(self) -> None:
        name = self.store.safe_name(input("Profile name: ").strip())
        path = self.store.profile_path(name)
        if path.exists():
            raise ValueError(f"Profile '{name}' already exists.")
        save_profile(path, _profile_template())
        print(f"Created empty profile '{name}'. Add servers and compute resources next.")

    def import_profile(self) -> None:
        source = Path(input("Path to client JSON profile: ").strip()).expanduser()
        profile = load_profile(source)
        name = self.store.safe_name(input("Save as profile name: ").strip())
        path = self.store.profile_path(name)
        if path.exists() and input(f"Replace profile '{name}'? [y/N] ").strip().lower() != "y":
            return
        save_profile(path, profile)
        print(f"Imported '{source}' as profile '{name}'.")

    def add_data_server(self, profile: dict[str, Any]) -> None:
        name = input("Data server display name: ").strip()
        url = input("Server URL (https://host:port/Ecce; use localhost only for local clients): ").strip()
        cert_path = input("Path to pinned public server.pem [blank for system CA]: ").strip()
        pem = Path(cert_path).expanduser().read_text(encoding="utf-8") if cert_path else ""
        profile["dataServers"].append({"name": name, "url": url, "tlsCertificatePem": pem})

    def add_compute_resource(self, profile: dict[str, Any]) -> None:
        resource: dict[str, Any] = {
            "name": input("Registration name: ").strip(),
            "host": input("Host or SSH alias: ").strip(),
            "vendor": input("Vendor: ").strip(),
            "model": input("Model: ").strip(),
            "processor": input("Processor type: ").strip(),
            "processors": self._number("Processors", 1),
            "nodes": self._number("Nodes", 0),
            "allocationAccounts": input("Uses allocation accounts? [y/N] ").strip().lower() == "y",
            "queueManager": input("Queue manager name [None for unqueued]: ").strip() or "None",
            "codes": [],
            "queues": [],
            "settings": [],
        }
        codes = input("Available code names (comma separated): ").strip()
        for code_name in (part.strip() for part in codes.split(",")):
            if not code_name:
                continue
            program = input(f"  Program path for {code_name} [blank if site default]: ").strip()
            modules = input(f"  Modules for {code_name} (space separated): ").split()
            resource["codes"].append({"name": code_name, "program": program, "modules": modules})
        if resource["queueManager"] != "None":
            print("Enter queues; leave the name blank when finished.")
            while True:
                qname = input("Queue name [blank to finish]: ").strip()
                if not qname:
                    break
                resource["queues"].append({
                    "name": qname,
                    "minProcessors": self._number("Minimum processors", 0),
                    "maxProcessors": self._number("Maximum processors", 0),
                    "maxCPU": self._number("Maximum CPU minutes", 0),
                    "maxMemory": self._number("Maximum memory", 0),
                    "minScratch": self._number("Minimum scratch", 0),
                    "defProcessors": self._number("Default processors", 0),
                    "defRun": self._number("Default run minutes", 0),
                    "defMemory": self._number("Default memory", 0),
                    "defScratch": self._number("Default scratch", 0),
                    "memUnits": input("Memory units [blank if none]: ").strip(),
                    "requestLines": input("Queue request lines [one line]: ").strip(),
                })
        print("Optional shared machine settings (blank key to finish).")
        print("Allowed: " + ", ".join(_SETTINGS))
        while True:
            key = input("Setting name: ").strip()
            if not key:
                break
            value = input("Setting value: ").strip()
            resource["settings"].append({"name": key, "value": value})
        profile["computeResources"].append(resource)
        profile["jobCreationCodes"] = sorted(
            set(profile["jobCreationCodes"]) | {code["name"] for code in resource["codes"]}
        )

    @staticmethod
    def _number(label: str, default: int) -> int:
        raw = input(f"{label} [{default}]: ").strip()
        value = default if not raw else int(raw)
        if value < 0:
            raise ValueError(f"{label} cannot be negative.")
        return value

    def export_profile(self) -> None:
        name, profile = self._choose_profile()
        path = Path(input("Output JSON path: ").strip()).expanduser()
        save_profile(path, profile)
        print(f"Exported profile '{name}' to {path}.")

    def _user_profile(self, record: dict[str, Any],
                       db: dict[str, Any] | None = None) -> dict[str, Any]:
        if db is None:
            db = self._database()
        direct_profile = record.get("profile", "")
        if direct_profile and not isinstance(direct_profile, str):
            raise ValueError("The user's assigned profile name is invalid.")
        direct_profile = direct_profile.strip()
        if direct_profile:
            return self.store.load_profile(direct_profile)
        selected = []
        for group in record.get("groups", []):
            details = db["groups"].get(group)
            if not details or not details.get("profile"):
                raise ValueError(f"Group '{group}' has no assigned configuration profile.")
            selected.append(self.store.load_profile(details["profile"]))
        if not selected:
            raise ValueError("Assign the user to a group with a profile before sending configuration.")
        return combine_profiles(selected)

    @staticmethod
    def _validate_client_location(profile: dict[str, Any], target: str) -> None:
        if target not in {"l", "r"}:
            raise ValueError("Choose local or remote for the client location.")
        if target == "r":
            for server in profile["dataServers"]:
                host = (urlsplit(server["url"]).hostname or "").lower()
                try:
                    loopback = ipaddress.ip_address(host).is_loopback
                except ValueError:
                    loopback = host == "localhost" or host.endswith(".localhost")
                if loopback:
                    raise ValueError(f"Server '{server['name']}' uses a loopback URL; set a client-reachable URL before remote delivery.")

    def deliver_user_profile(self, username: str, record: dict[str, Any],
                             client_location: str | None = None) -> None:
        address = self._email(record.get("email", ""))
        if not address:
            print("No email address is stored; configuration was not sent.")
            return
        profile = self._user_profile(record)
        # Each configured data-server entry in this mailed profile belongs to
        # the selected user. The username is a login hint; no password is sent.
        for server in profile["dataServers"]:
            server["username"] = username
        target = client_location or input("Client location: [l]ocal to server, [r]emote: ").strip().lower()
        self._validate_client_location(profile, target)
        output = self.store.root / "users" / f"{self.store.safe_name(username)}.json"
        save_profile(output, profile)
        mailer = os.environ.get("ECCE_SENDMAIL") or shutil.which("sendmail")
        if not mailer:
            print(f"Profile saved to {output}; no sendmail-compatible mailer is configured.")
            return
        message = EmailMessage()
        message["To"] = address
        sender = os.environ.get("ECCE_TUI_FROM", f"ecce@{socket.getfqdn()}")
        if "\r" in sender or "\n" in sender:
            raise ValueError("ECCE_TUI_FROM must be a single email address line.")
        message["From"] = sender
        message["Subject"] = "Your ECCE client configuration"
        message.set_content(
            f"Hello {username},\n\nYour ECCE client configuration is attached. In ECCE, open Preferences "
            "and choose Load Configuration.\n\n"
            "Your data-server and compute-resource passwords are not included. "
            "ECCE will ask you to sign in when you connect.\n"
        )
        message.add_attachment(
            output.read_bytes(), maintype="application", subtype="json",
            filename="ecce-configuration.json",
        )
        try:
            result = subprocess.run(
                [mailer, "-t", "-oi"], input=message.as_bytes(),
                stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                timeout=30, check=False,
            )
        except (OSError, subprocess.TimeoutExpired) as exc:
            print(f"Profile saved to {output}; email delivery failed: {exc}")
            return
        if result.returncode:
            detail = result.stderr.decode("utf-8", errors="replace")[-2000:]
            print(f"Profile saved to {output}; email delivery failed: {detail or 'mailer returned an error'}")
        else:
            print(f"Configuration profile emailed to {address}.")


def main() -> int:
    try:
        try:
            from .textual_app import run_textual
        except (ImportError, AttributeError, TypeError) as exc:
            print(f"ecce-server-tui: Textual is unavailable or too old ({exc}); using the basic terminal menu.",
                  file=sys.stderr)
            ServerTUI().run()
            return 0
        return run_textual()
    except (KeyboardInterrupt, EOFError):
        print("\nExiting ECCE server administration.")
    except (RuntimeError, StoreError) as exc:
        print(f"ecce-server-tui: {exc}", file=sys.stderr)
        return 1
    return 0
