#!/usr/bin/env python3
"""Server administration (ecce-server-tui / ecce-server-web) access rules.

Each case runs on a throwaway $ECCE_REALUSERHOME; no Apache is needed.

    tests/dataserver/admin_access_test.py CASE

CASE is one of: reserved, shares, lock, adduser, module.
"""

import atexit
import multiprocessing
import os
import re
import shutil
import stat
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
DATASERVER = REPO / "packaging" / "dataserver"
ADDUSER = DATASERVER / "ecce-dataserver-adduser"
sys.path.insert(0, str(DATASERVER / "tui"))

from ecce_server_tui import services  # noqa: E402
from ecce_server_tui.store import Store, StoreError  # noqa: E402

failures = []


def check(condition, message):
    print(("ok - " if condition else "not ok - ") + message)
    if not condition:
        failures.append(message)


def make_home(users):
    home = Path(tempfile.mkdtemp(prefix="ecce-admin-test-"))
    atexit.register(shutil.rmtree, home, True)
    statedir = home / ".ECCE" / "dataserver"
    statedir.mkdir(parents=True)
    for username, markers in users.items():
        directory = statedir / "htdocs" / "Ecce" / "users" / username
        directory.mkdir(parents=True)
        read, write = markers
        (directory / ".htaccess").write_text(
            "# ECCE .htaccess File #\n#\n## DO NOT EDIT ## - file automatically generated\n#\n"
            f"#R#{read}#R#\n#RW#{write}#RW#\nAuthName \"Ecce-{username}\"\n"
            "<Limit OPTIONS HEAD GET PUT DELETE PROPFIND PROPPATCH MKCOL COPY MOVE LOCK UNLOCK POST>\n"
            f"Allow from all\nRequire user {username} ecceadm\n</Limit>\n")
    (statedir / "users").write_text("".join(f"{u}:x\n" for u in users))
    return home


def access(home, username):
    return (home / ".ECCE" / "dataserver" / "htdocs" / "Ecce" / "users" /
            username / ".htaccess").read_text()


def markers(text, tag):
    found = re.search(rf"(?m)^#{tag}#(.*?)#{tag}#$", text)
    return set(found.group(1).split()) if found else set()


def require_users(text):
    return [set(line.split()[2:]) for line in text.splitlines()
            if line.startswith("Require user ")]


def sync(home, db):
    store = Store(home)
    services.sync_group_file_access(home, db)
    store.save(db)
    return store.load()


def case_reserved():
    home = make_home({})
    admin = services.AdminService(home, home / "no-ecce-home")
    base = {"first": "Eve", "last": "Admin", "password": "secret1", "passwordAgain": "secret1"}
    for values, expect, what in [
        (dict(base, username="ecceadm"), "reserved", "the dashboard refuses 'ecceadm' as a student name"),
        (dict(base, username="anna", password="a\nb", passwordAgain="a\nb"), "line break",
         "the dashboard refuses a password with a line break"),
        (dict(base, username="anna", first='Ann"e'), "letters",
         "the dashboard refuses a quote in a first name"),
    ]:
        try:
            admin.create_user(values)
            message = ""
        except ValueError as exc:
            message = str(exc)
        check(expect in message.lower(), f"{what} ({message!r})")
    if shutil.which("htpasswd"):
        statedir = home / ".ECCE" / "dataserver"
        result = subprocess.run(
            [str(ADDUSER), "--stdin", "ecceadm"], input="secret1\n", text=True,
            env=dict(os.environ, ECCE_REALUSERHOME=str(home)),
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        users = (statedir / "users").read_text()
        check(result.returncode != 0 and "ecceadm:" not in users,
              "ecce-dataserver-adduser refuses 'ecceadm'")


def case_shares():
    # anna shares her home with bert directly; then both join a read/write
    # group with carl; then bert and carl leave it.
    home = make_home({"anna": ("", "anna bert"), "bert": ("", "bert"), "carl": ("", "carl")})
    db = {"version": 1, "profileCatalogs": {},
          "groups": {"lab": {"profile": "", "fileAccess": "readwrite"}},
          "users": {name: {"email": "", "groups": ["lab"], "profile": ""}
                    for name in ("anna", "bert", "carl")}}
    db = sync(home, db)
    text = access(home, "anna")
    check({"bert", "carl"} <= markers(text, "RW"), "group writers appear in the owner's #RW#")
    db["users"]["bert"]["groups"] = []
    db["users"]["carl"]["groups"] = []
    db = sync(home, db)
    text = access(home, "anna")
    check("bert" in markers(text, "RW"), "a direct share survives joining and leaving a group")
    check("carl" not in markers(text, "RW") | markers(text, "R"),
          "a former group member loses group access")
    check(all("bert" in users for users in require_users(text)),
          "the direct share is still in Require user")

    # An #RW# marker without its owner must not lock the owner out.
    home = make_home({"dora": ("", "bert")})
    db = {"version": 1, "profileCatalogs": {}, "groups": {},
          "users": {"dora": {"email": "", "groups": [], "profile": ""}}}
    sync(home, db)
    lines = require_users(access(home, "dora"))
    check(lines and all("dora" in users for users in lines), "the owner is in every Require user")
    mode = stat.S_IMODE((home / ".ECCE" / "dataserver" / "groups").stat().st_mode)
    check(mode == 0o600, f"the groups file is 0600 (got {oct(mode)})")


def _writer(home, tag, count):
    store = Store(Path(home))
    for number in range(count):
        with store.lock():
            db = store.load()
            db["users"][f"{tag}{number}"] = {"email": "", "groups": [], "profile": ""}
            store.save(db)


def case_lock():
    home = make_home({})
    if not hasattr(Store, "lock"):
        check(False, "Store has an interprocess lock")
        return
    workers = [multiprocessing.Process(target=_writer, args=(str(home), tag, 25))
               for tag in ("a", "b")]
    for worker in workers:
        worker.start()
    for worker in workers:
        worker.join(60)
    users = Store(home).load()["users"]
    check(len(users) == 50, f"two processes saving at once lose nothing ({len(users)} of 50)")

    store = Store(home)
    stale = store.load()
    fresh = store.load()
    fresh["users"]["late"] = {"email": "", "groups": [], "profile": ""}
    store.save(fresh)
    stale["users"]["other"] = {"email": "", "groups": [], "profile": ""}
    try:
        store.save(stale)
        refused = False
    except StoreError:
        refused = True
    check(refused and "late" in store.load()["users"],
          "a stale snapshot is refused instead of overwriting a newer save")


def case_adduser():
    if not shutil.which("htpasswd"):
        print("ok - skipped: htpasswd (apache2-utils) is not installed")
        return
    home = make_home({})
    result = subprocess.run(
        [str(ADDUSER), "--stdin", "mary", "Mary Ann", "Smith"], input="secret1\n", text=True,
        env=dict(os.environ, ECCE_REALUSERHOME=str(home)),
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    check(result.returncode == 0, "adduser accepts the first name 'Mary Ann'")
    text = access(home, "mary") if result.returncode == 0 else ""
    check('AuthName "Ecce-Mary Ann.Smith"' in text, "AuthName with a space is quoted")
    check("AuthGroupFile" not in text, "a new account's .htaccess does not need mod_authz_groupfile")
    result = subprocess.run(
        [str(ADDUSER), "--stdin", "jim", 'Jim"', "Smith"], input="secret1\n", text=True,
        env=dict(os.environ, ECCE_REALUSERHOME=str(home)),
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    check(result.returncode != 0, "adduser refuses a quote in a name")


def case_module():
    home = make_home({"anna": ("", "anna")})
    statedir = home / ".ECCE" / "dataserver"
    (statedir / "logs").mkdir()
    (statedir / "logs" / "httpd.pid").write_text(f"{os.getpid()}\n")
    (statedir / "httpd.conf").write_text("LoadModule authz_user_module x/mod_authz_user.so\n")
    before = access(home, "anna")
    db = {"version": 1, "profileCatalogs": {},
          "groups": {"lab": {"profile": "", "fileAccess": "read"}},
          "users": {"anna": {"email": "", "groups": ["lab"], "profile": ""}}}
    try:
        services.sync_group_file_access(home, db)
        message = ""
    except ValueError as exc:
        message = str(exc)
    check("restart" in message.lower(), "a running old Apache without the module is refused")
    check(access(home, "anna") == before, "no AuthGroupFile is written for an Apache that cannot read it")
    (statedir / "httpd.conf").write_text(
        "LoadModule authz_groupfile_module x/mod_authz_groupfile.so\n")
    services.sync_group_file_access(home, db)
    check("AuthGroupFile" in access(home, "anna"), "group access is written once the module is loaded")


CASES = {"reserved": case_reserved, "shares": case_shares, "lock": case_lock,
         "adduser": case_adduser, "module": case_module}

if __name__ == "__main__":
    if len(sys.argv) != 2 or sys.argv[1] not in CASES:
        sys.exit("usage: admin_access_test.py " + "|".join(CASES))
    CASES[sys.argv[1]]()
    if failures:
        print(f"{len(failures)} check(s) failed")
        sys.exit(1)
