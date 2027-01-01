"""Private account and group metadata for server-side client profiles."""

from __future__ import annotations

import contextlib
import fcntl
import hashlib
import json
import os
import tempfile
import threading
import time
import uuid
from pathlib import Path
from typing import Any, Callable


class StoreError(ValueError):
    pass


# Key under which load() remembers which version of accounts.json a snapshot
# came from; save() refuses a stale snapshot instead of overwriting a change
# made meanwhile by the web dashboard or another TUI.
REVISION_KEY = "_revision"
CATALOG_REVISION_KEY = "_revision"
PROFILE_REVISION_KEY = "_revision"

# Every hold of the lock is short (nobody holds it across human input), so a
# few seconds of waiting means something is wrong; say so instead of hanging
# the dashboard or the TUI.
LOCK_WAIT_SECONDS = 5.0
LOCK_BUSY_MESSAGE = (
    "Another administrator (the web dashboard or another TUI) is saving a "
    "change. Nothing was changed; try again in a moment.")


class Store:
    def __init__(self, real_home: Path, *, create: bool = True):
        self.root = real_home / ".ECCE" / "dataserver" / "admin"
        self._thread_lock = threading.RLock()
        self._lock_depth = 0
        self._lock_fd: int | None = None
        self.profiles_dir = self.root / "profiles"
        self.database = self.root / "accounts.json"
        self.catalog_file = self.root / "resource-catalog.json"
        if create:
            self.root.mkdir(parents=True, exist_ok=True, mode=0o700)
            self.profiles_dir.mkdir(parents=True, exist_ok=True, mode=0o700)
            os.chmod(self.root, 0o700)
            os.chmod(self.profiles_dir, 0o700)

    @contextlib.contextmanager
    def lock(self):
        """Hold admin/.lock, shared by every TUI and dashboard process.

        Raises StoreError when another holder keeps it longer than
        LOCK_WAIT_SECONDS.
        """
        deadline = time.monotonic() + LOCK_WAIT_SECONDS
        if not self._thread_lock.acquire(timeout=LOCK_WAIT_SECONDS):
            raise StoreError(LOCK_BUSY_MESSAGE)
        try:
            if self._lock_depth == 0:
                self.root.mkdir(parents=True, exist_ok=True, mode=0o700)
                fd = os.open(self.root / ".lock", os.O_RDWR | os.O_CREAT, 0o600)
                try:
                    while True:
                        try:
                            fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
                            break
                        except BlockingIOError:
                            if time.monotonic() >= deadline:
                                raise StoreError(LOCK_BUSY_MESSAGE) from None
                            time.sleep(0.05)
                except BaseException:
                    os.close(fd)
                    raise
                self._lock_fd = fd
            self._lock_depth += 1
            try:
                yield
            finally:
                self._lock_depth -= 1
                if self._lock_depth == 0 and self._lock_fd is not None:
                    os.close(self._lock_fd)
                    self._lock_fd = None
        finally:
            self._thread_lock.release()

    def _revision(self) -> str | None:
        try:
            return hashlib.sha256(self.database.read_bytes()).hexdigest()
        except FileNotFoundError:
            return None

    def load(self) -> dict[str, Any]:
        with self.lock():
            value = self._load_unlocked()
            value[REVISION_KEY] = self._revision()
            return value

    def _load_unlocked(self) -> dict[str, Any]:
        if not self.database.exists():
            return {"version": 1, "groups": {}, "users": {}, "profileCatalogs": {}}
        try:
            value = json.loads(self.database.read_text(encoding="utf-8"))
        except (OSError, UnicodeError, json.JSONDecodeError) as exc:
            raise StoreError(f"Cannot read server TUI account metadata: {exc}") from exc
        if (not isinstance(value, dict) or value.get("version") != 1 or
                not isinstance(value.get("groups"), dict) or
                not isinstance(value.get("users"), dict)):
            raise StoreError("Server TUI account metadata has an unsupported format.")
        if "profileCatalogs" not in value:
            value["profileCatalogs"] = {}
        if not isinstance(value["profileCatalogs"], dict):
            raise StoreError("Server TUI profile catalog assignments have an unsupported format.")
        return value

    def save(self, value: dict[str, Any]) -> None:
        with self.lock():
            if REVISION_KEY in value and value[REVISION_KEY] != self._revision():
                raise StoreError(
                    "The account metadata was changed meanwhile by another "
                    "administrator (the web dashboard or another TUI). Nothing "
                    "was saved; reload and make the change again.")
            data = {key: item for key, item in value.items() if key != REVISION_KEY}
            self._write_unlocked(data)
            value[REVISION_KEY] = self._revision()

    def _write_unlocked(self, value: dict[str, Any]) -> None:
        self.root.mkdir(parents=True, exist_ok=True, mode=0o700)
        os.chmod(self.root, 0o700)
        fd, temporary = tempfile.mkstemp(prefix=".accounts.", dir=self.root)
        try:
            os.fchmod(fd, 0o600)
            with os.fdopen(fd, "w", encoding="utf-8") as stream:
                json.dump(value, stream, indent=2, ensure_ascii=False)
                stream.write("\n")
                stream.flush()
                os.fsync(stream.fileno())
            os.replace(temporary, self.database)
        except Exception:
            try:
                os.unlink(temporary)
            except OSError:
                pass
            raise

    def load_catalog(self) -> dict[str, Any]:
        with self.lock():
            value = self._load_catalog_unlocked()
            value[CATALOG_REVISION_KEY] = self._catalog_revision()
            return value

    def _load_catalog_unlocked(self) -> dict[str, Any]:
        if not self.catalog_file.exists():
            return {"version": 1, "dataServers": {}, "computeResources": {}}
        try:
            value = json.loads(self.catalog_file.read_text(encoding="utf-8"))
        except (OSError, UnicodeError, json.JSONDecodeError) as exc:
            raise StoreError(f"Cannot read the shared resource catalog: {exc}") from exc
        if (not isinstance(value, dict) or value.get("version") != 1 or
                not isinstance(value.get("dataServers"), dict) or
                not isinstance(value.get("computeResources"), dict)):
            raise StoreError("The shared resource catalog has an unsupported format.")
        return value

    def save_catalog(self, value: dict[str, Any]) -> None:
        with self.lock():
            if (CATALOG_REVISION_KEY in value and
                    value[CATALOG_REVISION_KEY] != self._catalog_revision()):
                raise StoreError(
                    "The shared resource catalog was changed meanwhile by another "
                    "administrator (the web dashboard or another TUI). Nothing "
                    "was saved; reload and make the change again.")
            data = {key: item for key, item in value.items()
                    if key != CATALOG_REVISION_KEY}
            self._write_catalog_unlocked(data)
            value[CATALOG_REVISION_KEY] = self._catalog_revision()

    def _catalog_revision(self) -> str | None:
        try:
            return hashlib.sha256(self.catalog_file.read_bytes()).hexdigest()
        except FileNotFoundError:
            return None

    def _write_catalog_unlocked(self, value: dict[str, Any]) -> None:
        self.root.mkdir(parents=True, exist_ok=True, mode=0o700)
        os.chmod(self.root, 0o700)
        fd, temporary = tempfile.mkstemp(prefix=".resource-catalog.", dir=self.root)
        try:
            os.fchmod(fd, 0o600)
            with os.fdopen(fd, "w", encoding="utf-8") as stream:
                json.dump(value, stream, indent=2, ensure_ascii=False)
                stream.write("\n")
                stream.flush()
                os.fsync(stream.fileno())
            os.replace(temporary, self.catalog_file)
        except Exception:
            try:
                os.unlink(temporary)
            except OSError:
                pass
            raise

    def load_profile(self, name: str) -> dict[str, Any]:
        """Resolve catalog references and return a client-ready profile."""
        from .profiles import load_profile, normalize_profile

        with self.lock():
            profile = load_profile(self.profile_path(name))
            db = self.load()
            catalog = self.load_catalog()
            assigned = db["profileCatalogs"].get(name, {})
            if not isinstance(assigned, dict):
                raise StoreError(f"Catalog assignments for profile '{name}' are invalid.")
            for section in ("dataServers", "computeResources"):
                refs = assigned.get(section, [])
                if not isinstance(refs, list):
                    raise StoreError(f"Catalog assignments for profile '{name}' are invalid.")
                for item_id in refs:
                    if not isinstance(item_id, str) or item_id not in catalog[section]:
                        raise StoreError(f"Profile '{name}' refers to a missing {section} catalog entry.")
                    entry = dict(catalog[section][item_id])
                    # Older shared catalog records predate the profile username field.
                    # Profiles written in version 3 require it even when it is blank.
                    if section == "dataServers":
                        entry.setdefault("username", "")
                    profile[section].append(entry)
                    if section == "computeResources":
                        profile["jobCreationCodes"] = sorted(
                            set(profile["jobCreationCodes"]) |
                            {code["name"] for code in entry.get("codes", [])})
            return normalize_profile(profile)

    def load_profile_definition(self, name: str) -> dict[str, Any]:
        """Load the editable profile file, remembering which version it was."""
        from .profiles import load_profile

        with self.lock():
            profile = load_profile(self.profile_path(name))
            profile[PROFILE_REVISION_KEY] = self.profile_revision(name)
            return profile

    def profile_revision(self, name: str) -> str | None:
        try:
            return hashlib.sha256(self.profile_path(name).read_bytes()).hexdigest()
        except FileNotFoundError:
            return None

    def save_profile_definition(self, name: str, profile: dict[str, Any]) -> None:
        """Replace an editable profile file under the shared admin lock.

        A profile carrying a revision (from load_profile_definition or
        profile_revision) is refused if the file changed since; None means
        the file must still be absent.
        """
        from .profiles import save_profile

        with self.lock():
            if (PROFILE_REVISION_KEY in profile and
                    profile[PROFILE_REVISION_KEY] != self.profile_revision(name)):
                raise StoreError(
                    f"The profile '{name}' was changed meanwhile by another "
                    "administrator (the web dashboard or another TUI). Nothing "
                    "was saved; reload and make the change again.")
            data = {key: item for key, item in profile.items()
                    if key != PROFILE_REVISION_KEY}
            save_profile(self.profile_path(name), data)
            profile[PROFILE_REVISION_KEY] = self.profile_revision(name)

    def update_profile_definition(self, name: str,
                                  change: Callable[[dict[str, Any]], None]) -> dict[str, Any]:
        """Re-read the profile, apply change and save it, all in one lock."""
        with self.lock():
            profile = self.load_profile_definition(name)
            change(profile)
            self.save_profile_definition(name, profile)
            return profile

    @staticmethod
    def new_catalog_id() -> str:
        return uuid.uuid4().hex

    @staticmethod
    def safe_name(name: str) -> str:
        if not name or name in {".", ".."} or any(c not in "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-" for c in name):
            raise StoreError("Names may contain letters, numbers, period, underscore, and hyphen.")
        return name

    def profile_path(self, name: str) -> Path:
        return self.profiles_dir / (self.safe_name(name) + ".json")
