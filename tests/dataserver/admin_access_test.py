#!/usr/bin/env python3
"""Server administration (ecce-server-tui / ecce-server-web) access rules.

Each case runs on a throwaway $ECCE_REALUSERHOME; no Apache is needed.

    tests/dataserver/admin_access_test.py CASE

CASE is one of: reserved, shares, lock, adduser, module, lockinput, lockbusy,
profilestale, recipient, bulk, deleteprofile, dashsave.
"""

import atexit
import builtins
import fcntl
import json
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
from ecce_server_tui.store import LOCK_BUSY_MESSAGE, Store, StoreError  # noqa: E402
from ecce_server_tui.profiles import empty_profile  # noqa: E402

failures = []


def check(condition, message):
    print(("ok - " if condition else "not ok - ") + message)
    if not condition:
        failures.append(message)
    return condition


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
    # Two tight save loops can keep the polled flock busy past
    # LOCK_WAIT_SECONDS on a loaded machine; the busy error says "try again",
    # so do what a person would. Lost updates are what this case checks.
    store = Store(Path(home))
    for number in range(count):
        for _attempt in range(20):
            try:
                with store.lock():
                    db = store.load()
                    db["users"][f"{tag}{number}"] = {"email": "", "groups": [], "profile": ""}
                    store.save(db)
                break
            except StoreError as exc:
                if str(exc) != LOCK_BUSY_MESSAGE:
                    raise
        else:
            sys.exit(4)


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
        worker.join(100)
    codes = [worker.exitcode for worker in workers]
    check(codes == [0, 0], f"both writer processes finish without an error ({codes})")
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




# --- #1615 review: locking, profile revisions, recipients, bulk import ---

def _lock_free(home):
    """True when nobody holds admin/.lock (flock conflicts across open files)."""
    path = home / ".ECCE" / "dataserver" / "admin" / ".lock"
    fd = os.open(path, os.O_RDWR | os.O_CREAT, 0o600)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        return True
    except BlockingIOError:
        return False
    finally:
        os.close(fd)


def _classic_tui(home):
    os.environ["ECCE_REALUSERHOME"] = str(home)
    os.environ["ECCE_HOME"] = str(home / "no-ecce-home")
    from ecce_server_tui.app import ServerTUI
    return ServerTUI()


def case_lockinput():
    home = make_home({})
    tui = _classic_tui(home)
    tui.store.save_profile_definition("lab", empty_profile())
    seen = {}

    def editor(profile):
        seen["edit"] = _lock_free(home)
        profile["jobCreationCodes"].append("NWChem")

    tui.edit_profile(("lab", None), editor)
    check(seen.get("edit") is True, "the classic TUI does not hold the admin lock while the editor asks questions")
    check("NWChem" in Store(home).load_profile_definition("lab")["jobCreationCodes"],
          "the edited profile is saved")

    def racing_editor(profile):
        free = _lock_free(home)
        seen["race"] = free
        if free:   # with the lock held, another Store would block forever
            other = Store(home)
            changed = other.load_profile_definition("lab")
            changed["jobCreationCodes"].append("ORCA")
            other.save_profile_definition("lab", changed)
        profile["jobCreationCodes"].append("MOPAC")

    try:
        tui.edit_profile(("lab", None), racing_editor)
        refused = False
    except StoreError:
        refused = True
    codes = Store(home).load_profile_definition("lab")["jobCreationCodes"]
    check(seen.get("race") is True and refused and "ORCA" in codes and "MOPAC" not in codes,
          f"an edit that raced another administrator is refused, not saved over it ({codes})")

    source = home / "import.json"
    imported = empty_profile()
    imported["jobCreationCodes"] = ["CP2K"]
    source.write_text(json.dumps(imported))
    answers = iter([str(source), "lab"])

    def fake_input(prompt=""):
        if "Replace" in prompt:
            seen["replace"] = _lock_free(home)
            return "y"
        return next(answers)

    real_input = builtins.input
    builtins.input = fake_input
    try:
        tui.import_profile()
    finally:
        builtins.input = real_input
    check(seen.get("replace") is True, "the classic TUI does not hold the admin lock at the Replace? prompt")
    check(Store(home).load_profile_definition("lab")["jobCreationCodes"] == ["CP2K"],
          "the confirmed import replaces the profile")


def case_lockbusy():
    home = make_home({})
    Store(home)
    path = home / ".ECCE" / "dataserver" / "admin" / ".lock"
    fd = os.open(path, os.O_RDWR | os.O_CREAT, 0o600)
    fcntl.flock(fd, fcntl.LOCK_EX)
    code = ("import sys; from pathlib import Path; sys.path.insert(0, sys.argv[1]);"
            "from ecce_server_tui.store import Store, StoreError\n"
            "try:\n    Store(Path(sys.argv[2])).load()\n"
            "except StoreError as exc:\n    print(exc); sys.exit(3)\n")
    try:
        result = subprocess.run([sys.executable, "-c", code, str(DATASERVER / "tui"), str(home)],
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=40)
        rc, output = result.returncode, result.stdout
    except subprocess.TimeoutExpired:
        rc, output = None, "still waiting after 40 s"
    finally:
        os.close(fd)
    check(rc == 3 and "another administrator" in output.lower(),
          f"a held admin lock gives a clear StoreError after a few seconds ({rc}, {output.strip()!r})")


def case_profilestale():
    home = make_home({})
    store = Store(home)
    store.save_profile_definition("lab", empty_profile())
    stale = store.load_profile_definition("lab")
    fresh = store.load_profile_definition("lab")
    fresh["jobCreationCodes"].append("NWChem")
    store.save_profile_definition("lab", fresh)
    stale["jobCreationCodes"].append("ORCA")
    try:
        store.save_profile_definition("lab", stale)
        refused = False
    except StoreError:
        refused = True
    codes = store.load_profile_definition("lab")["jobCreationCodes"]
    check(refused and codes == ["NWChem"], f"a stale profile save is refused ({codes})")

    # The TUI's profile screen re-reads the profile inside the lock and
    # removes an entry by what it is, not by a list index from earlier.
    update = getattr(store, "update_profile_definition", None)
    check(update is not None, "Store has update_profile_definition (reload, apply, save in one lock)")
    if update:
        update("lab", lambda profile: profile["jobCreationCodes"].append("ORCA"))
        codes = store.load_profile_definition("lab")["jobCreationCodes"]
        check(codes == ["NWChem", "ORCA"], f"update_profile_definition keeps the other change ({codes})")


def _fake_mailer(directory):
    log = directory / "mail-argv.json"
    script = directory / "sendmail"
    script.write_text(
        f"#!{sys.executable}\nimport json, sys\n"
        f"data = sys.stdin.buffer.read().decode('utf-8', 'replace')\n"
        f"with open({str(log)!r}, 'a') as f:\n"
        "    f.write(json.dumps({'argv': sys.argv[1:], 'stdin': data}) + '\\n')\n")
    script.chmod(0o755)
    return script, log


def _fake_ecce_home(home):
    bin_dir = home / "ecce-home" / "bin"
    bin_dir.mkdir(parents=True)
    adduser = bin_dir / "ecce-dataserver-adduser"
    adduser.write_text(
        "#!/bin/sh\ncat >/dev/null\n"
        "[ \"$1\" = --passwd ] && exit 0\n"
        "echo \"$2:x\" >> \"$ECCE_REALUSERHOME/.ECCE/dataserver/users\"\n")
    adduser.chmod(0o755)
    os.environ["ECCE_REALUSERHOME"] = str(home)
    return home / "ecce-home"


def case_recipient():
    home = make_home({"anna": ("", "anna")})
    admin = services.AdminService(home, _fake_ecce_home(home))
    admin.store.save_profile_definition("lab", empty_profile())
    mailer, log = _fake_mailer(home)
    os.environ["ECCE_SENDMAIL"] = str(mailer)
    os.environ["ECCE_TUI_FROM"] = "ecce@example.org"
    bad = ["root,student@uni.se", "student@uni.se;root", "Anna <student@uni.se>",
           "student@uni.se (root)", '"root"@uni.se', "a@b.se, c@d.se"]
    for address in bad:
        try:
            admin.update_user("anna", {"email": address, "groups": [], "profile": "lab"})
            refused = False
        except ValueError:
            refused = True
        check(refused, f"the dashboard refuses the email address {address!r}")
    db = admin.store.load()
    db["users"]["anna"] = {"email": "root,student@uni.se", "groups": [], "profile": "lab"}
    admin.store.save(db)
    try:
        admin.email_user_setup("anna", {"password": "secret1", "passwordAgain": "secret1",
                                        "clientLocation": "local"})
        refused = False
    except ValueError:
        refused = True
    check(refused and not log.exists(), "a stored two-recipient address is never handed to sendmail")

    admin.update_user("anna", {"email": "student@uni.se", "groups": [], "profile": "lab"})
    admin.email_user_setup("anna", {"password": "secret1", "passwordAgain": "secret1",
                                    "clientLocation": "local"})
    calls = [json.loads(line) for line in log.read_text().splitlines()] if log.exists() else []
    argv = calls[-1]["argv"] if calls else None
    check(argv == ["-oi", "--", "student@uni.se"],
          f"sendmail gets exactly one explicit recipient, not -t ({argv})")

    tui = _classic_tui(home)
    log.unlink(missing_ok=True)
    ok, _message = tui.email_user_credentials("anna", "root,student@uni.se", "secret1")
    check(not ok and not log.exists(), "the classic TUI refuses a two-recipient address")
    ok, message = tui.email_user_credentials("anna", "student@uni.se", "secret1")
    calls = [json.loads(line) for line in log.read_text().splitlines()] if log.exists() else []
    argv = calls[-1]["argv"] if calls else None
    check(ok and argv == ["-oi", "--", "student@uni.se"],
          f"the classic TUI also names the one recipient ({argv}, {message!r})")


def _bulk_admin(users=None):
    home = make_home(users or {})
    admin = services.AdminService(home, _fake_ecce_home(home))
    admin.store.save_profile_definition("lab", empty_profile())
    db = admin.store.load()
    db["groups"]["lab"] = {"profile": "lab", "fileAccess": "none"}
    admin.store.save(db)
    return home, admin


def _bulk(admin, csv_text):
    try:
        admin.bulk_import_users({"csv": csv_text, "groups": ["lab"], "sendEmail": False})
        return ""
    except ValueError as exc:
        return str(exc)


def case_bulk():
    home, admin = _bulk_admin()
    message = _bulk(admin, "username,password\nanna,pw1\nbert,pw2\necceadm,pw3\n")
    check("reserved" in message.lower() and admin.list_users() == [],
          f"a reserved name in row 3 creates nothing ({message!r}, {admin.list_users()})")
    message = _bulk(admin, "username,password\nanna,pw1\nAnna,pw2\n")
    check(message and admin.list_users() == [], f"names differing only in case are refused ({message!r})")

    home, admin = _bulk_admin({"carl": ("", "carl")})
    message = _bulk(admin, "username,password\nanna,pw1\nCARL,pw2\n")
    check(message and [u["username"] for u in admin.list_users()] == ["carl"],
          f"a name that exists in another case is refused ({message!r})")

    try:
        admin.create_user({"username": "bulk", "password": "secret1", "passwordAgain": "secret1",
                           "groups": ["lab"]})
        message = ""
    except ValueError as exc:
        message = str(exc)
    check("reserved" in message.lower(), f"'bulk' is a reserved username ({message!r})")

    home, admin = _bulk_admin()
    calls = []
    real_sync = services.sync_group_file_access

    def counting_sync(*args, **kwargs):
        calls.append(1)
        return real_sync(*args, **kwargs)

    services.sync_group_file_access = counting_sync
    try:
        message = _bulk(admin, "username,password\nanna,pw1\nbert,pw2\ncarl,pw3\n")
    finally:
        services.sync_group_file_access = real_sync
    names = [u["username"] for u in admin.list_users()]
    check(not message and names == ["anna", "bert", "carl"] and
          set(admin.store.load()["users"]) == {"anna", "bert", "carl"},
          f"a valid bulk import creates every account ({message!r}, {names})")
    check(len(calls) == 1, f"bulk import updates the Apache group files once ({len(calls)} times)")

    home, admin = _bulk_admin()
    statedir = home / ".ECCE" / "dataserver"
    (statedir / "logs").mkdir()
    (statedir / "logs" / "httpd.pid").write_text(f"{os.getpid()}\n")
    (statedir / "httpd.conf").write_text("LoadModule authz_user_module x/mod_authz_user.so\n")
    message = _bulk(admin, "username,password\nanna,pw1\n")
    check("restart" in message.lower() and admin.list_users() == [],
          f"an Apache without mod_authz_groupfile stops the import before any account ({message!r})")

    try:
        admin.deliver_bulk_user_emails("0" * 32)
        message = ""
    except ValueError as exc:
        message = str(exc)
    check("exist" in message.lower() and "password" in message.lower(),
          f"an expired email batch says the accounts exist and need a password ({message!r})")


def case_deleteprofile():
    home = make_home({})
    store = Store(home)
    store.save_profile_definition("lab", empty_profile())
    store.save_profile_definition("solo", empty_profile())
    db = store.load()
    db["users"]["anna"] = {"email": "", "groups": [], "profile": "solo"}
    db["groups"]["g"] = {"profile": "lab", "fileAccess": "none"}
    store.save(db)
    delete = getattr(services, "delete_profile", None)
    check(delete is not None, "services has delete_profile, shared by the TUI")
    if not delete:
        return
    for name, who in (("solo", "anna"), ("lab", "g")):
        try:
            delete(store, name)
            message = ""
        except ValueError as exc:
            message = str(exc)
        check(who in message and store.profile_path(name).is_file(),
              f"a profile still used by {who} is not deleted ({message!r})")
    db = store.load()
    db["users"]["anna"]["profile"] = ""
    db["groups"]["g"]["profile"] = ""
    db["profileCatalogs"]["solo"] = {"dataServers": [], "computeResources": []}
    store.save(db)
    delete(store, "solo")
    check(not store.profile_path("solo").exists() and "solo" not in store.load()["profileCatalogs"],
          "an unused profile and its catalog assignments are deleted together")


def case_dashsave():
    """The web dashboard's compute-resource save keeps what its form does not show."""
    from ecce_server_tui.profiles import VERSION, load_profile
    home = make_home({})
    admin = services.AdminService(home, _fake_ecce_home(home))
    admin.store.save_profile_definition("lab", empty_profile())
    source = home / "cluster-v4.json"
    source.write_text(json.dumps({
        "format": "ecce-configuration", "version": 4, "dataServers": [],
        "jobCreationCodes": ["NWChem"],
        "computeResources": [{
            "name": "Cluster", "host": "cluster.example.org", "processors": 64,
            "nodes": 2, "allocationAccounts": 0, "queueManager": "Slurm",
            "codes": [{"name": "NWChem", "program": "/opt/nwchem/bin/nwchem",
                       "moreSettings": [{"name": "gpu", "value": "1"}]}],
            "queues": [
                {"name": "gpu", "maxProcessors": 64, "maxGpus": 4,
                 "gpuTypes": "a100", "gpuRequest": "--gpus-per-node=$gpus"},
                {"name": "cpu", "maxProcessors": 128},
            ],
            "settings": [{"name": "shell", "value": "/bin/bash"}],
            "moreSettings": [{"name": "requestlines", "value": "#SBATCH --constraint=fat"}],
            "runDirectory": "/scratch/ecce",
        }],
    }))
    original = load_profile(source)["computeResources"][0]
    catalog = admin.store.load_catalog()
    item_id = admin.store.new_catalog_id()
    catalog["computeResources"][item_id] = original
    admin.store.save_catalog(catalog)
    db = admin.store.load()
    db["profileCatalogs"]["lab"] = {"dataServers": [], "computeResources": [item_id]}
    admin.store.save(db)

    # What app.js sends: the form's fields only; its code editor rebuilds
    # each code without moreSettings.
    shown = admin.get_compute_resource(item_id)
    values = {key: shown[key] for key in ("name", "host", "processors", "nodes",
                                          "allocationAccounts", "queueManager",
                                          "codes", "queues", "settings")}
    values["nodes"] = 3
    values["codes"] = [{k: v for k, v in code.items() if k != "moreSettings"}
                       for code in shown["codes"]]
    try:
        admin.save_compute_resource(values, item_id)
        error = ""
    except ValueError as exc:
        error = str(exc)
    if not check(not error, f"an unrelated edit saves ({error!r})"):
        return
    saved = admin.store.load_catalog()["computeResources"][item_id]
    check(saved["nodes"] == 3, "the edited field is saved")
    check(saved["allocationAccounts"] == 0,
          f"allocation accounts stay off ({saved['allocationAccounts']!r})")
    try:
        admin.save_compute_resource(dict(values, allocationAccounts=2), item_id)
        refused = False
    except ValueError:
        refused = True
    check(refused, "an allocation-accounts value other than true/false/0/1 is refused")
    check(saved.get("moreSettings") == original["moreSettings"],
          f"the resource's moreSettings survive ({saved.get('moreSettings')!r})")
    check(saved.get("runDirectory") == "/scratch/ecce",
          f"the run directory survives ({saved.get('runDirectory')!r})")
    check(saved["codes"][0].get("moreSettings") == [{"name": "gpu", "value": "1"}],
          f"a code's moreSettings survive ({saved['codes'][0].get('moreSettings')!r})")
    gpu, cpu = saved["queues"]
    check((gpu.get("maxGpus"), gpu.get("gpuTypes"), gpu.get("gpuRequest")) ==
          (4, "a100", "--gpus-per-node=$gpus"), f"the GPU queue keeps its GPU fields ({gpu!r})")
    check("maxGpus" not in cpu, f"a queue without GPUs gains no maxGpus (#1597) ({cpu!r})")
    check(saved["settings"] == original["settings"], "the machine settings survive")
    check(not {"vendor", "model", "processor"} & set(saved),
          f"no version-2 machine descriptors are written ({sorted(saved)!r})")
    client = admin.store.load_profile("lab")
    check(client["version"] == VERSION == 4, f"the client profile stays version 4 ({client['version']!r})")
    resource = client["computeResources"][0]
    check(resource.get("moreSettings") == original["moreSettings"] and
          resource.get("runDirectory") == "/scratch/ecce",
          "students' clients receive the moreSettings and run directory")


CASES = {"reserved": case_reserved, "shares": case_shares, "lock": case_lock,
         "adduser": case_adduser, "module": case_module, "lockinput": case_lockinput,
         "lockbusy": case_lockbusy, "profilestale": case_profilestale,
         "recipient": case_recipient, "bulk": case_bulk, "deleteprofile": case_deleteprofile,
         "dashsave": case_dashsave}

if __name__ == "__main__":
    if len(sys.argv) != 2 or sys.argv[1] not in CASES:
        sys.exit("usage: admin_access_test.py " + "|".join(CASES))
    CASES[sys.argv[1]]()
    if failures:
        print(f"{len(failures)} check(s) failed")
        sys.exit(1)
