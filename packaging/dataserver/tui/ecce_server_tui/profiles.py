"""Read, validate, merge, and write ECCE JSON client profiles."""

from __future__ import annotations

import json
import os
import re
import tempfile
from pathlib import Path
from typing import Any
from urllib.parse import urlsplit


FORMAT = "ecce-configuration"
VERSION = 3
PROFILE_SETTINGS = {
    "shell", "sourcefile", "allocationcommand", "frontendmachine",
    "frontendbypass", "perlpath", "pythonpath", "qmgrpath", "libpath", "xappspath",
    "noremoteaccess", "usersubmit", "singleconnect", "checkscratch",
    "issamedomain",
}
# Fields since revision 4 (JsonConfigurationProfile.H has the same lists).
# An older ECCE skips them, so the version stays 3.
MORE_SETTINGS = {"requestlines", "excludenodes", "setup", "wrapup", "condorallowtmp"}
MORE_CODE_SETTINGS = {"pseudodir", "gpu", "gpumodules", "_wrapup", "_loophole",
                      "filestoremove", "prelimfilestoremove"}
_QUEUE_NAME = re.compile(r"^[A-Za-z0-9_.-]+$")
_MACHINE_NAME = re.compile(r"[A-Za-z0-9_][A-Za-z0-9_.-]*")
_HOST = re.compile(r"[A-Za-z0-9_][A-Za-z0-9_.-]*|(?=[^:]*:)[0-9A-Fa-f:.]+")
# JsonConfigurationProfile.C (loopbackHost) decides when ECCE loads the file.
_LOOPBACK = re.compile(r"localhost(?:[46.]|$)|system$|ip6-|0*:|127\.|0\.", re.IGNORECASE)
_ENV_NAME = re.compile(r"^[A-Za-z_][A-Za-z0-9_]*$")
_SENSITIVE = re.compile(
    r"password|passwd|credential|token|secret|username|user=|--account|account=|(?:^|[^a-z])account(?:$|[^a-z])",
    re.IGNORECASE,
)


# The $account a job script fills in is nobody's.
_PLACEHOLDER = re.compile(r'(--account[= ]+|\baccount=)?"?\$(\{account\}|account\b)"?', re.IGNORECASE)


class ProfileError(ValueError):
    pass


# As shareable() in JsonConfigurationProfile.C, which also masks the shapes of
# SecretMask.C: a profile is given to many people.
_PROJECT = re.compile(
    r"^[ \t]*#(?:SBATCH[ \t](?:.*[ \t])?-A|BSUB[ \t](?:.*[ \t])?-P|"
    r"(?:PBS|MSUB|COBALT|\$)[ \t](?:.*[ \t])?-[AP])[ \t]*[^ \t\r\n]", re.MULTILINE)
_PERSON = re.compile(
    r"passphrase|private key|api_?key|group_list=|--project[= ]|--wckey[= ]|://[^/\s:]+:[^/\s]+@|"
    r"[a-z0-9_.+-]+@[a-z0-9-]+(?:\.[a-z0-9-]+)*\.[a-z]{2,}|"
    r"\.ssh/|\bid_(?:rsa|dsa|ecdsa|ed25519)|\.(?:pem|ppk|p12|pfx|key)\b", re.IGNORECASE)


def _sensitive(value: str) -> bool:
    text = _PLACEHOLDER.sub("", value)
    return bool(_SENSITIVE.search(text) or _PROJECT.search(text) or _PERSON.search(text))


def _more_settings(raw: Any, allowed: set[str], label: str) -> list[dict[str, str]]:
    """Optional settings; one of a newer ECCE is passed over."""
    if raw is None:
        return []
    if not isinstance(raw, list):
        raise ProfileError(f"{label} must be a list.")
    result: list[dict[str, str]] = []
    for item in raw:
        if not isinstance(item, dict):
            raise ProfileError(f"{label} contains an invalid setting.")
        key = _text(item.get("name"), label, nonempty=True)
        value = _text(item.get("value"), label, nonempty=True)
        if key.lower() not in allowed:
            continue
        if any(key.lower() == other["name"].lower() for other in result):
            raise ProfileError(f"{label} repeats '{key}'.")
        if _sensitive(value):
            raise ProfileError(f"{label}: '{key}' appears to contain account or credential data.")
        if ("\n" in value or "{" in value) and any(
                line.startswith("}") for line in value.splitlines()):
            raise ProfileError(f"{label}: '{key}' cannot be represented in a machine configuration file.")
        result.append({"name": key, "value": value})
    return result


def _text(value: Any, label: str, *, nonempty: bool = False) -> str:
    if not isinstance(value, str) or (nonempty and not value.strip()):
        raise ProfileError(f"{label} must be {'a non-empty ' if nonempty else 'a '}string.")
    if "\x00" in value:
        raise ProfileError(f"{label} contains a NUL byte.")
    return value


def _integer(value: Any, label: str, *, minimum: int = 0) -> int:
    if isinstance(value, bool) or not isinstance(value, int) or value < minimum:
        raise ProfileError(f"{label} must be an integer of at least {minimum}.")
    return value


def _string_list(value: Any, label: str) -> list[str]:
    if not isinstance(value, list):
        raise ProfileError(f"{label} must be a list.")
    result = [_text(item, label, nonempty=True) for item in value]
    if len(result) != len(set(result)):
        raise ProfileError(f"{label} contains duplicates.")
    return result


def _no_userinfo_url(url: str) -> None:
    try:
        parsed = urlsplit(url)
        port = parsed.port
    except ValueError as exc:
        raise ProfileError(f"The data server URL is invalid: {exc}") from exc
    if parsed.scheme != "https" or not parsed.hostname:
        raise ProfileError("A data server URL must be an https:// URL with a host name.")
    if parsed.username is not None or parsed.password is not None:
        raise ProfileError("A data server URL must not contain a username or password.")
    if port is not None and not 1 <= port <= 65535:
        raise ProfileError("A data server URL port must be from 1 to 65535.")


def normalize_profile(raw: Any) -> dict[str, Any]:
    """Validate and return only the documented, credential-free profile fields."""
    if not isinstance(raw, dict) or raw.get("format") != FORMAT:
        raise ProfileError("This is not an ECCE configuration profile.")
    version = raw.get("version")
    if isinstance(version, bool) or not isinstance(version, int) or version not in (1, 2, 3):
        raise ProfileError("This ECCE configuration profile version is unsupported.")

    servers = raw.get("dataServers")
    resources = raw.get("computeResources")
    if not isinstance(servers, list) or not isinstance(resources, list):
        raise ProfileError("The profile must contain dataServers and computeResources lists.")

    result: dict[str, Any] = {
        "format": FORMAT,
        "version": 1 if version == 1 else VERSION,
        "dataServers": [],
        "computeResources": [],
        "jobCreationCodes": _string_list(raw.get("jobCreationCodes"), "jobCreationCodes"),
    }
    if raw.get("revision") is not None:
        result["revision"] = _integer(raw["revision"], "Profile revision")
    server_names: set[str] = set()
    for entry in servers:
        if not isinstance(entry, dict):
            raise ProfileError("A data server entry must be an object.")
        name = _text(entry.get("name"), "Data server name", nonempty=True)
        url = _text(entry.get("url"), "Data server URL", nonempty=True)
        _no_userinfo_url(url)
        if name in server_names:
            raise ProfileError(f"The profile repeats data server '{name}'.")
        server_names.add(name)
        pem = _text(entry.get("tlsCertificatePem", ""), "TLS certificate")
        if "PRIVATE KEY" in pem:
            raise ProfileError("A client profile cannot contain a TLS private key.")
        username = _text(entry.get("username") if version >= 3 else entry.get("username", ""),
                         "Data server username")
        if username and not re.fullmatch(r"[A-Za-z0-9]+", username):
            raise ProfileError("A data server username may contain only letters and numbers.")
        result["dataServers"].append({
            "name": name,
            "url": url,
            "tlsCertificatePem": pem,
            "username": username,
        })

    resource_names: set[str] = set()
    for entry in resources:
        if not isinstance(entry, dict):
            raise ProfileError("A compute resource entry must be an object.")
        name = _text(entry.get("name"), "Compute resource name", nonempty=True)
        if not _MACHINE_NAME.fullmatch(name):
            raise ProfileError(f"Compute resource name '{name}' contains an unsupported character.")
        if name in resource_names:
            raise ProfileError(f"The profile repeats compute resource '{name}'.")
        resource_names.add(name)
        host = _text(entry.get("host"), "Compute resource host", nonempty=True)
        frontends = [str(s.get("value", "")) for s in entry.get("settings") or []
                     if isinstance(s, dict) and str(s.get("name", "")).lower() == "frontendmachine"]
        for address in [host] + frontends:
            if not _HOST.fullmatch(address):
                raise ProfileError(f"Compute resource '{name}' needs a plain host name or address.")
        if any(_LOOPBACK.match(address) for address in [name, host] + frontends):
            raise ProfileError(f"Compute resource '{name}' names the user's own computer.")
        vendor = _text(entry.get("vendor", ""), "Vendor")
        model = _text(entry.get("model", ""), "Model")
        processor = _text(entry.get("processor", ""), "Processor")
        queue_manager = ("None" if version == 1 else
                         _text(entry.get("queueManager"), "Queue manager", nonempty=True))
        for label, value in (("Vendor", vendor), ("Model", model),
                             ("Processor", processor), ("Queue manager", queue_manager)):
            if any(c in value for c in "\t\r\n"):
                raise ProfileError(f"{label} contains a line break.")

        codes = entry.get("codes")
        queues = entry.get("queues", [])
        settings = entry.get("settings", [])
        if not isinstance(codes, list) or not isinstance(queues, list) or not isinstance(settings, list):
            raise ProfileError(f"Compute resource '{name}' has an invalid codes, queues, or settings list.")
        clean_codes = []
        code_names: set[str] = set()
        for code in codes:
            if not isinstance(code, dict):
                raise ProfileError(f"Compute resource '{name}' contains an invalid code.")
            code_name = _text(code.get("name"), "Code name", nonempty=True)
            if any(c in code_name for c in ":{}, \t\r\n"):
                raise ProfileError(f"Code name '{code_name}' contains an unsupported character.")
            if code_name in code_names:
                raise ProfileError(f"Compute resource '{name}' repeats code '{code_name}'.")
            code_names.add(code_name)
            program = _text(code.get("program", ""), "Program path")
            if any(c in program for c in "\t\r\n"):
                raise ProfileError(f"Program path for '{code_name}' contains a line break.")
            if _sensitive(program):
                raise ProfileError(f"Program path for '{code_name}' appears to contain account or credential data.")
            modules = _string_list(code.get("modules", []), f"Modules for {code_name}")
            if any(any(c.isspace() for c in item) for item in modules):
                raise ProfileError(f"A module name for '{code_name}' contains whitespace.")
            setup = _text(code.get("setup", ""), f"Setup commands for {code_name}").strip()
            command = _text(code.get("command", ""), f"Command line for {code_name}").strip()
            environment = _text(code.get("environment", ""), f"Environment variables for {code_name}").strip()
            for label, value in (("Setup commands", setup), ("Command line", command),
                                 ("Environment variables", environment)):
                block_closes_early = ("\n" in value or "{" in value) and any(
                    line.startswith("}") for line in value.splitlines()
                )
                if value == "-" or block_closes_early:
                    raise ProfileError(f"{label} for '{code_name}' cannot be represented in a machine configuration file.")
                if _sensitive(value):
                    raise ProfileError(f"{label} for '{code_name}' appears to contain account or credential data.")
            for line in environment.splitlines():
                if not line.strip():
                    continue
                parts = line.strip().split(None, 1)
                if len(parts) != 2 or not _ENV_NAME.fullmatch(parts[0]):
                    raise ProfileError(
                        f"Environment variable for '{code_name}' must use the format NAME value."
                    )
            clean_codes.append({
                "name": code_name,
                "program": program,
                "modules": modules,
                "setup": setup,
                "command": command,
                "environment": environment,
            })
            more = _more_settings(code.get("moreSettings"), MORE_CODE_SETTINGS,
                                  f"Settings for {code_name}")
            if more:
                clean_codes[-1]["moreSettings"] = more

        if version == 1:
            result["computeResources"].append({
                "name": name, "host": host, "codes": clean_codes,
            })
            continue

        clean_queues = []
        queue_names: set[str] = set()
        for queue in queues:
            if not isinstance(queue, dict):
                raise ProfileError(f"Compute resource '{name}' contains an invalid queue.")
            queue_name = _text(queue.get("name"), "Queue name", nonempty=True)
            if not _QUEUE_NAME.fullmatch(queue_name):
                raise ProfileError(f"Queue name '{queue_name}' contains an unsupported character.")
            if queue_name in queue_names:
                raise ProfileError(f"Compute resource '{name}' repeats queue '{queue_name}'.")
            queue_names.add(queue_name)
            units = _text(queue.get("memUnits", ""), "Queue memory units")
            if any(c in units for c in ",|\t\r\n"):
                raise ProfileError(f"Queue '{queue_name}' has invalid memory units.")
            request_lines = _text(queue.get("requestLines", ""), "Queue request lines")
            safe_lines = [line for line in request_lines.splitlines() if not _sensitive(line)]
            clean_queues.append({
                "name": queue_name,
                "minProcessors": _integer(queue.get("minProcessors", 0), "Queue minimum processors"),
                "maxProcessors": _integer(queue.get("maxProcessors", 0), "Queue maximum processors"),
                "maxCPU": _integer(queue.get("maxCPU", 0), "Queue max CPU"),
                "maxMemory": _integer(queue.get("maxMemory", 0), "Queue max memory"),
                "minScratch": _integer(queue.get("minScratch", 0), "Queue minimum scratch"),
                "defProcessors": _integer(queue.get("defProcessors", 0), "Queue default processors"),
                "defRun": _integer(queue.get("defRun", 0), "Queue default run time"),
                "defMemory": _integer(queue.get("defMemory", 0), "Queue default memory"),
                "defScratch": _integer(queue.get("defScratch", 0), "Queue default scratch"),
                "memUnits": units,
                "requestLines": "\n".join(safe_lines),
            })
            if queue.get("maxGpus") is not None:
                gpu_types = _text(queue.get("gpuTypes", ""), "GPU types")
                gpu_request = _text(queue.get("gpuRequest", ""), "GPU request")
                if any(c in gpu_types for c in ",|\t\r\n") or "\n" in gpu_request or _sensitive(gpu_request):
                    raise ProfileError(f"Queue '{queue_name}' has invalid GPU settings.")
                clean_queues[-1].update({
                    "maxGpus": _integer(queue["maxGpus"], "Queue GPUs"),
                    "gpuTypes": gpu_types,
                    "gpuRequest": gpu_request,
                })

        clean_settings = []
        setting_names: set[str] = set()
        for setting in settings:
            if not isinstance(setting, dict):
                raise ProfileError(f"Compute resource '{name}' contains an invalid setting.")
            key = _text(setting.get("name"), "Machine setting name", nonempty=True)
            value = _text(setting.get("value"), "Machine setting value", nonempty=True)
            key_lower = key.lower()
            if key_lower not in PROFILE_SETTINGS:
                raise ProfileError(f"Machine setting '{key}' is not supported in client profiles.")
            if key_lower in setting_names:
                raise ProfileError(f"Compute resource '{name}' repeats setting '{key}'.")
            if "\r" in value or "\n" in value:
                raise ProfileError(f"Machine setting '{key}' contains a line break.")
            if _sensitive(value):
                raise ProfileError(f"Machine setting '{key}' appears to contain account or credential data.")
            setting_names.add(key_lower)
            clean_settings.append({"name": key, "value": value})

        if queue_manager == "None" and clean_queues:
            raise ProfileError(f"Compute resource '{name}' has queues but no queue manager.")
        if queue_manager != "None" and not clean_queues:
            raise ProfileError(f"Compute resource '{name}' needs at least one queue for {queue_manager}.")
        allocation_accounts = entry.get("allocationAccounts", False)
        if isinstance(allocation_accounts, bool):
            allocation_accounts = int(allocation_accounts)
        if allocation_accounts not in (0, 1):
            raise ProfileError("Allocation account setting must be true/false or 0/1.")
        result["computeResources"].append({
            "name": name,
            "host": host,
            "vendor": vendor or "Unspecified",
            "model": model or "Unspecified",
            "processor": processor or "Unspecified",
            "processors": _integer(entry.get("processors"), "Processor count", minimum=1),
            "nodes": _integer(entry.get("nodes", 0), "Node count"),
            "allocationAccounts": int(allocation_accounts),
            "queueManager": queue_manager,
            "codes": clean_codes,
            "queues": clean_queues,
            "settings": clean_settings,
        })
        more = _more_settings(entry.get("moreSettings"), MORE_SETTINGS,
                              f"Settings of '{name}'")
        if more:
            result["computeResources"][-1]["moreSettings"] = more
        run_directory = _text(entry.get("runDirectory", ""), "Run directory")
        if any(c in run_directory for c in "\t\r\n") or _sensitive(run_directory):
            raise ProfileError(f"The run directory of '{name}' is not valid.")
        if run_directory:
            result["computeResources"][-1]["runDirectory"] = run_directory
    return result


def load_profile(path: str | os.PathLike[str]) -> dict[str, Any]:
    file_path = Path(path)
    try:
        if file_path.stat().st_size > 8 * 1024 * 1024:
            raise ProfileError("The configuration profile is larger than 8 MB.")
        raw = json.loads(file_path.read_text(encoding="utf-8"))
    except ProfileError:
        raise
    except (OSError, UnicodeError, json.JSONDecodeError) as exc:
        raise ProfileError(f"Could not read the configuration profile: {exc}") from exc
    return normalize_profile(raw)


def save_profile(path: str | os.PathLike[str], profile: dict[str, Any]) -> None:
    normalized = normalize_profile(profile)
    destination = Path(path)
    destination.parent.mkdir(parents=True, exist_ok=True)
    fd, temporary = tempfile.mkstemp(prefix=f".{destination.name}.", dir=destination.parent)
    try:
        os.fchmod(fd, 0o600)
        with os.fdopen(fd, "w", encoding="utf-8") as stream:
            json.dump(normalized, stream, indent=2, ensure_ascii=False)
            stream.write("\n")
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(temporary, destination)
        os.chmod(destination.parent, 0o700)
    except Exception:
        try:
            os.unlink(temporary)
        except OSError:
            pass
        raise


def empty_profile() -> dict[str, Any]:
    return {
        "format": FORMAT,
        "version": VERSION,
        "dataServers": [],
        "computeResources": [],
        "jobCreationCodes": [],
    }


def combine_profiles(profiles: list[dict[str, Any]]) -> dict[str, Any]:
    """Combine group profiles, rejecting ambiguous definitions by name."""
    combined = empty_profile()
    servers: dict[str, dict[str, Any]] = {}
    resources: dict[str, dict[str, Any]] = {}
    codes: set[str] = set()
    normalized = [normalize_profile(raw) for raw in profiles]
    legacy_resources = any(p["version"] == 1 and p["computeResources"] for p in normalized)
    full_resources = any(p["version"] >= 2 and p["computeResources"] for p in normalized)
    if legacy_resources and full_resources:
        raise ProfileError("Version-1 code overrides cannot be combined with complete machine definitions.")
    if legacy_resources:
        combined["version"] = 1
    elif normalized and all("revision" in p for p in normalized):
        combined["revision"] = min(p["revision"] for p in normalized)
    for profile in normalized:
        for server in profile["dataServers"]:
            name = server["name"]
            if name in servers and servers[name] != server:
                raise ProfileError(f"Group profiles define data server '{name}' differently.")
            servers[name] = server
        for resource in profile["computeResources"]:
            name = resource["name"]
            if name in resources and resources[name] != resource:
                raise ProfileError(f"Group profiles define compute resource '{name}' differently.")
            resources[name] = resource
        codes.update(profile["jobCreationCodes"])
    combined["dataServers"] = list(servers.values())
    combined["computeResources"] = list(resources.values())
    combined["jobCreationCodes"] = sorted(codes)
    return normalize_profile(combined)
