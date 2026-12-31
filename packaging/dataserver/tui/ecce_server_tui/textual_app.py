"""Textual interface for ECCE data-server administration."""

from __future__ import annotations

import json
import subprocess
import sys
from pathlib import Path
from typing import Any, Optional
from urllib.parse import urlsplit, urlunsplit

from textual import on
from textual.app import App, ComposeResult
from textual.containers import Container, Horizontal, Vertical, VerticalScroll
from textual.screen import ModalScreen, Screen
from textual.widgets import Button, Checkbox, DataTable, Footer, Header, Input, Label, Select, Static, TextArea

from . import app as backend
from .codes import available_codes as _available_codes
from .profiles import ProfileError, empty_profile, load_profile, normalize_profile, save_profile
from .services import AdminService, delete_profile
from .store import Store, StoreError


def _server_url_fields(url: str) -> tuple[str, str]:
    """Separate an existing URL port for the data-server editor."""
    try:
        parsed = urlsplit(url)
        port = parsed.port
    except ValueError:
        return url, ""
    if not parsed.netloc or not parsed.hostname:
        return url, str(port or "")
    userinfo, separator, _authority = parsed.netloc.rpartition("@")
    hostname = parsed.hostname
    if ":" in hostname:
        hostname = f"[{hostname}]"
    netloc = (userinfo + separator if separator else "") + hostname
    base_url = urlunsplit((parsed.scheme, netloc, parsed.path, parsed.query, parsed.fragment))
    return base_url, str(port or "")


def _server_url_with_port(url: str, port_text: str) -> str:
    """Ensure a data-server URL has the requested port or default 8443."""
    try:
        parsed = urlsplit(url)
        existing_port = parsed.port
    except ValueError as exc:
        raise ValueError(f"The data-server URL has an invalid port: {exc}") from exc
    if not parsed.netloc or not parsed.hostname:
        return url
    port_text = port_text.strip()
    if port_text:
        if not port_text.isdecimal():
            raise ValueError("The data-server port must be a number from 1 to 65535.")
        port = int(port_text)
    else:
        port = existing_port or 8443
    if not 1 <= port <= 65535:
        raise ValueError("The data-server port must be from 1 to 65535.")
    userinfo, separator, _authority = parsed.netloc.rpartition("@")
    hostname = parsed.hostname
    if ":" in hostname:
        hostname = f"[{hostname}]"
    netloc = (userinfo + separator if separator else "") + f"{hostname}:{port}"
    return urlunsplit((parsed.scheme, netloc, parsed.path, parsed.query, parsed.fragment))


def _guarded(screen: Screen, refresh: Any) -> None:
    """Run a screen's first load; a busy admin lock is a notice, not a crash."""
    try:
        refresh()
    except (OSError, ValueError, ProfileError, StoreError) as exc:
        screen.app.notify(str(exc), title="Could not load", severity="error")


class EntryDialog(ModalScreen[Optional[dict[str, str]]]):
    """A compact, keyboard-friendly form dialog."""

    BINDINGS = [("escape", "cancel", "Close form")]

    def __init__(self, title: str, fields: list[tuple[str, ...]],
                 text_fields: list[tuple[str, ...]] | None = None):
        super().__init__()
        self.title = title
        self.fields = fields
        self.text_fields = text_fields or []

    def compose(self) -> ComposeResult:
        with Container(id="dialog"):
            yield Label(self.title, classes="dialog-title")
            with VerticalScroll(id="form-scroll"):
                for field in self.fields:
                    field_id, label, placeholder = field[:3]
                    value = field[3] if len(field) > 3 else ""
                    yield Label(label, classes="field-label")
                    if len(field) > 4:
                        yield Select(field[4], value=value, prompt=placeholder,
                                     allow_blank=False, id=field_id)
                    else:
                        yield Input(value=value, placeholder=placeholder,
                                    password=field_id.startswith("password"), id=field_id)
                for field in self.text_fields:
                    field_id, label, placeholder = field[:3]
                    value = field[3] if len(field) > 3 else ""
                    yield Label(label, classes="field-label")
                    yield TextArea(text=value, placeholder=placeholder, id=field_id)
            with Horizontal(classes="actions"):
                yield Button("Cancel", id="cancel")
                yield Button("Save", variant="primary", id="save")

    @on(Button.Pressed)
    def button_pressed(self, event: Button.Pressed) -> None:
        if event.button.id == "cancel":
            self.dismiss(None)
        elif event.button.id == "save":
            values: dict[str, str] = {}
            for field in self.fields:
                field_id = field[0]
                if len(field) > 4:
                    selected = self.query_one(f"#{field_id}", Select).value
                    values[field_id] = "" if selected == "__group_profiles__" else str(selected)
                else:
                    values[field_id] = self.query_one(f"#{field_id}", Input).value.strip()
            values.update({field[0]: self.query_one(f"#{field[0]}", TextArea).text
                           for field in self.text_fields})
            self.dismiss(values)

    def action_cancel(self) -> None:
        self.dismiss(None)


class ConfirmDialog(ModalScreen[bool]):
    BINDINGS = [("escape", "cancel", "Cancel")]

    def __init__(self, message: str):
        super().__init__()
        self.message = message

    def compose(self) -> ComposeResult:
        with Container(id="confirm-dialog"):
            yield Static(self.message)
            with Horizontal(classes="actions"):
                yield Button("Cancel", id="cancel")
                yield Button("Confirm", variant="error", id="confirm")

    @on(Button.Pressed)
    def button_pressed(self, event: Button.Pressed) -> None:
        self.dismiss(event.button.id == "confirm")

    def action_cancel(self) -> None:
        self.dismiss(False)


class GroupPolicyDialog(ModalScreen[Optional[str]]):
    BINDINGS = [("escape", "cancel", "Cancel")]

    def compose(self) -> ComposeResult:
        with Container(id="dialog"):
            yield Label("Group file access", classes="dialog-title")
            yield Static("Choose what members can do in one another's data folders.")
            yield Button("No group file access", id="none")
            yield Button("Read files", id="read")
            yield Button("Read and write files", id="readwrite")
            yield Button("Cancel", id="cancel")

    @on(Button.Pressed)
    def choose(self, event: Button.Pressed) -> None:
        if event.button.id == "cancel":
            self.dismiss(None)
        elif event.button.id in {"none", "read", "readwrite"}:
            self.dismiss(event.button.id)

    def action_cancel(self) -> None:
        self.dismiss(None)


class CodeSelectionDialog(ModalScreen[Optional[list[dict[str, Any]]]]):
    """Choose compute codes and open each code's settings on demand."""

    BINDINGS = [("escape", "cancel", "Close selection")]

    def __init__(self, codes: list[str], old_codes: dict[str, dict[str, Any]]):
        super().__init__()
        self.codes = codes
        self.code_values = {name: dict(value) for name, value in old_codes.items()}
        self.configuring_code: str | None = None

    def compose(self) -> ComposeResult:
        with Container(id="dialog"):
            yield Label("Choose available codes", classes="dialog-title")
            yield Static("Select codes for this resource. Configure opens the settings for that program.")
            with VerticalScroll(id="form-scroll"):
                if not self.codes:
                    yield Static("No code definitions were found under ECCE_HOME/data/client/cap.")
                for index, code in enumerate(self.codes):
                    with Horizontal(classes="code-row"):
                        yield Checkbox(code, value=code in self.code_values, id=f"code-{index}")
                        yield Button("Configure", id=f"configure-{index}")
            with Horizontal(classes="actions"):
                yield Button("Cancel", id="cancel")
                yield Button("Done", variant="primary", id="done")

    @on(Button.Pressed)
    def button_pressed(self, event: Button.Pressed) -> None:
        if event.button.id == "cancel":
            self.dismiss(None)
        elif event.button.id == "done":
            self.dismiss([
                self.code_values.get(code, {
                    "name": code, "program": "", "modules": [],
                    "setup": "", "command": "", "environment": "",
                })
                for index, code in enumerate(self.codes)
                if self.query_one(f"#code-{index}", Checkbox).value
            ])
        elif event.button.id and event.button.id.startswith("configure-"):
            index = int(event.button.id.removeprefix("configure-"))
            code = self.codes[index]
            self.configuring_code = code
            self.query_one(f"#code-{index}", Checkbox).value = True
            self.app.push_screen(self._code_dialog(code), self.code_configured)

    def _code_dialog(self, code_name: str) -> EntryDialog:
        old_code = self.code_values.get(code_name, {})
        fields = [
            ("modules", "Modules (space separated)", "module/version", " ".join(old_code.get("modules", []))),
            ("program", "Executable location", "/path/to/program", old_code.get("program", "")),
        ]
        text_fields = [
            ("setup", "Commands to run before the program", "", old_code.get("setup", "")),
            ("command", "Command line", "", old_code.get("command", "")),
            ("environment", "Environment variables (one NAME value per line)", "", old_code.get("environment", "")),
        ]
        return EntryDialog(f"Configure {code_name}", fields, text_fields)

    def code_configured(self, values: dict[str, str] | None) -> None:
        if values is None or self.configuring_code is None:
            return
        code_name = self.configuring_code
        more = self.code_values.get(code_name, {}).get("moreSettings")
        self.code_values[code_name] = {
            "name": code_name,
            **({"moreSettings": more} if more else {}),
            "program": values["program"],
            "modules": values["modules"].split(),
            "setup": values["setup"].strip(),
            "command": values["command"].strip(),
            "environment": values["environment"].strip(),
        }
        self.configuring_code = None

    def action_cancel(self) -> None:
        self.dismiss(None)


class QueueSelectionDialog(ModalScreen[Optional[list[dict[str, Any]]]]):
    """Edit named queues with the same limits exposed by machine registration."""

    BINDINGS = [("escape", "cancel", "Close selection")]
    NUMBER_FIELDS = ("minProcessors", "maxProcessors", "defProcessors", "maxCPU",
                     "defRun", "maxMemory", "defMemory", "minScratch", "defScratch")
    # GPU fields only when given: a written maxGpus of 0 zeroes a client's GPUs (#1597).

    def __init__(self, queues: list[dict[str, Any]]):
        super().__init__()
        self.queues = [dict(queue) for queue in queues]

    def compose(self) -> ComposeResult:
        with Container(id="dialog"):
            yield Label("Configure queues", classes="dialog-title")
            yield Static("Choose a queue or enter a new name, then set its limits.")
            with VerticalScroll(id="form-scroll"):
                yield Label("Existing queue", classes="field-label")
                yield Select([(queue["name"], queue["name"]) for queue in self.queues],
                             prompt="New queue", allow_blank=True, id="queue-choice")
                for field, title in (("name", "Queue name"),
                                     ("minProcessors", "Minimum processors"),
                                     ("maxProcessors", "Maximum processors"),
                                     ("defProcessors", "Default processors"),
                                     ("maxCPU", "Maximum wall time (minutes)"),
                                     ("defRun", "Default wall time (minutes)"),
                                     ("maxMemory", "Maximum memory (MB)"),
                                     ("defMemory", "Default memory (MB)"),
                                     ("minScratch", "Minimum scratch (MB)"),
                                     ("defScratch", "Default scratch (MB)"),
                                     ("maxGpus", "Maximum GPUs"),
                                     ("gpuTypes", "GPU types (space separated)"),
                                     ("memUnits", "Memory units")):
                    yield Label(title, classes="field-label")
                    yield Input(id=f"queue-{field}")
                yield Label("Queue request lines", classes="field-label")
                yield TextArea(id="queue-requestLines")
                yield Label("GPU request", classes="field-label")
                yield Input(id="queue-gpuRequest")
            with Horizontal(classes="actions"):
                yield Button("Add or update queue", variant="primary", id="save-queue")
                yield Button("Remove queue", id="remove-queue")
                yield Button("Cancel", id="cancel")
                yield Button("Done", variant="primary", id="done")

    def on_mount(self) -> None:
        self._load_queue("")

    def _load_queue(self, name: str) -> None:
        value = next((queue for queue in self.queues if queue["name"] == name), {})
        self.query_one("#queue-name", Input).value = value.get("name", "")
        for field in self.NUMBER_FIELDS:
            self.query_one(f"#queue-{field}", Input).value = str(value.get(field, 0))
        self.query_one("#queue-memUnits", Input).value = value.get("memUnits", "")
        self.query_one("#queue-requestLines", TextArea).text = value.get("requestLines", "")
        self.query_one("#queue-gpuRequest", Input).value = value.get("gpuRequest", "")
        gpus = value.get("maxGpus")
        self.query_one("#queue-maxGpus", Input).value = "" if gpus is None else str(gpus)
        self.query_one("#queue-gpuTypes", Input).value = value.get("gpuTypes", "")

    @on(Select.Changed, "#queue-choice")
    def selected_queue(self, event: Select.Changed) -> None:
        self._load_queue(str(event.value or ""))

    @on(Button.Pressed)
    def button_pressed(self, event: Button.Pressed) -> None:
        if event.button.id == "cancel":
            self.dismiss(None)
        elif event.button.id == "done":
            self.dismiss(self.queues)
        elif event.button.id == "remove-queue":
            name = str(self.query_one("#queue-choice", Select).value or "")
            if name:
                self.queues = [queue for queue in self.queues if queue["name"] != name]
                self.query_one("#queue-choice", Select).set_options(
                    [(queue["name"], queue["name"]) for queue in self.queues])
                self.query_one("#queue-choice", Select).value = Select.BLANK
                self._load_queue("")
        elif event.button.id == "save-queue":
            self.save_queue()

    def save_queue(self) -> None:
        name = self.query_one("#queue-name", Input).value.strip()
        if not name:
            self.app.notify("Queue name is required.", severity="error")
            return
        try:
            queue = {"name": name,
                     **{field: int(self.query_one(f"#queue-{field}", Input).value or "0")
                        for field in self.NUMBER_FIELDS},
                     "memUnits": self.query_one("#queue-memUnits", Input).value,
                     "requestLines": self.query_one("#queue-requestLines", TextArea).text}
            gpus = self.query_one("#queue-maxGpus", Input).value.strip()
            if gpus:
                queue.update({"maxGpus": int(gpus),
                              "gpuTypes": self.query_one("#queue-gpuTypes", Input).value,
                              "gpuRequest": self.query_one("#queue-gpuRequest", Input).value})
            index = next((index for index, existing in enumerate(self.queues)
                          if existing["name"] == name), None)
            if index is None:
                self.queues.append(queue)
            else:
                self.queues[index] = queue
            self.queues.sort(key=lambda item: item["name"].casefold())
            choice = self.query_one("#queue-choice", Select)
            choice.set_options([(item["name"], item["name"]) for item in self.queues])
            choice.value = name
        except ValueError:
            self.app.notify("Queue limits must be whole numbers.", severity="error")

    def action_cancel(self) -> None:
        self.dismiss(None)


class ComputeResourceSectionsDialog(ModalScreen[Optional[str]]):
    """Choose which part of a compute definition to edit."""

    BINDINGS = [("escape", "cancel", "Cancel")]

    def compose(self) -> ComposeResult:
        with Container(id="dialog"):
            yield Label("Configure compute resource", classes="dialog-title")
            yield Static("Choose a section to edit. Changes are saved together.")
            yield Button("Resource details", id="details")
            yield Button("Codes", id="codes")
            yield Button("Queues", id="queues")
            yield Button("Free JSON entry", id="json")
            with Horizontal(classes="actions"):
                yield Button("Cancel", id="cancel")
                yield Button("Save resource", variant="primary", id="save")

    @on(Button.Pressed)
    def button_pressed(self, event: Button.Pressed) -> None:
        self.dismiss(event.button.id if event.button.id != "cancel" else None)

    def action_cancel(self) -> None:
        self.dismiss(None)


class JobCreationCodeSelectionDialog(ModalScreen[Optional[list[str]]]):
    """Choose job creation codes for a client configuration profile."""

    BINDINGS = [("escape", "cancel", "Close selection")]

    def __init__(self, codes: list[str], selected_codes: list[str]):
        super().__init__()
        self.codes = codes
        self.selected_codes = set(selected_codes)

    def compose(self) -> ComposeResult:
        with Container(id="dialog"):
            yield Label("Choose job creation codes", classes="dialog-title")
            yield Static("Select the codes users can choose when creating calculations.")
            with VerticalScroll(id="form-scroll"):
                if not self.codes:
                    yield Static("No code definitions were found under ECCE_HOME/data/client/cap.")
                for index, code in enumerate(self.codes):
                    with Horizontal(classes="code-row"):
                        yield Checkbox(code, value=code in self.selected_codes,
                                       id=f"job-code-{index}")
            with Horizontal(classes="actions"):
                yield Button("Cancel", id="cancel")
                yield Button("Done", variant="primary", id="done")

    @on(Button.Pressed)
    def button_pressed(self, event: Button.Pressed) -> None:
        if event.button.id == "cancel":
            self.dismiss(None)
        elif event.button.id == "done":
            self.dismiss([
                code for index, code in enumerate(self.codes)
                if self.query_one(f"#job-code-{index}", Checkbox).value
            ])

    def action_cancel(self) -> None:
        self.dismiss(None)


class DataServerDefinitionDialog(ModalScreen[Optional[dict[str, str]]]):
    """Edit a data-server catalog item and its optional public TLS pin."""

    BINDINGS = [("escape", "cancel", "Close form")]

    def __init__(self, old: dict[str, Any] | None = None):
        super().__init__()
        self.old = old or {}
        self.url_value, self.port_value = _server_url_fields(self.old.get("url", ""))
        self.certificate_pem = self.old.get("tlsCertificatePem", "")
        self.dialog_title = "Edit data-server definition" if old else "New data-server definition"

    def compose(self) -> ComposeResult:
        with Container(id="dialog"):
            yield Label(self.dialog_title, classes="dialog-title")
            yield Label("Display name", classes="field-label")
            yield Input(value=self.old.get("name", ""), placeholder="Main data server", id="name")
            yield Label("Client URL", classes="field-label")
            yield Input(value=self.url_value, placeholder="https://server.example.org/Ecce", id="url")
            yield Label("Port (defaults to 8443)", classes="field-label")
            yield Input(value=self.port_value, placeholder="8443", id="port")
            yield Label("Optional TLS certificate pin", classes="field-label")
            yield Static("Only the public certificate is attached to client profiles. The private key stays on the server.")
            yield Static(self._certificate_status(), id="certificate-status", classes="status-panel")
            with Horizontal(classes="actions"):
                yield Button("Load certificate", id="load-certificate")
                yield Button("Generate certificate", id="generate-certificate")
                yield Button("Clear pin", id="clear-certificate")
            with Horizontal(classes="actions"):
                yield Button("Load certificate/key and enable TLS here", id="enable-tls")
            with Horizontal(classes="actions"):
                yield Button("Cancel", id="cancel")
                yield Button("Save", variant="primary", id="save")

    def _certificate_status(self) -> str:
        return "Public certificate pin is attached." if self.certificate_pem else (
            "No certificate pin; clients will use the system certificate store.")

    @on(Button.Pressed)
    def button_pressed(self, event: Button.Pressed) -> None:
        action = event.button.id
        if action == "cancel":
            self.dismiss(None)
        elif action == "save":
            try:
                url = _server_url_with_port(
                    self.query_one("#url", Input).value.strip(),
                    self.query_one("#port", Input).value,
                )
                self.dismiss({
                    "name": self.query_one("#name", Input).value.strip(),
                    "url": url,
                    "pem": self.certificate_pem,
                })
            except ValueError as exc:
                self.app.notify(str(exc), title="Invalid data-server port", severity="error")
        elif action == "load-certificate":
            self.app.push_screen(EntryDialog("Load a public TLS certificate", [
                ("path", "Certificate PEM file", "~/server.pem")]), self.load_certificate)
        elif action == "generate-certificate":
            self.app.push_screen(ConfirmDialog(
                "Generate a TLS certificate and private key for this data-server definition? Existing files are preserved. TLS will not be enabled."),
                self.generate_certificate)
        elif action == "enable-tls":
            self.app.push_screen(EntryDialog("Load a certificate/key pair and enable local TLS", [
                ("cert", "Certificate PEM file", "~/server.pem"),
                ("key", "Matching private key file", "~/server.key")]), self.confirm_tls)
        elif action == "clear-certificate":
            self.certificate_pem = ""
            self.query_one("#certificate-status", Static).update(self._certificate_status())

    def load_certificate(self, values: dict[str, str] | None) -> bool:
        if not values:
            return False
        path = Path(values["path"]).expanduser()
        try:
            result = subprocess.run(["openssl", "x509", "-in", str(path), "-noout", "-checkend", "0"],
                                    stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                    timeout=15, check=False)
            if result.returncode:
                detail = result.stderr.decode("utf-8", errors="replace").strip()
                raise ValueError(f"The certificate is invalid or expired. {detail}")
            pem = path.read_text(encoding="utf-8")
            if "PRIVATE KEY" in pem:
                raise ValueError("Load the public certificate only; private keys must not go in a client profile.")
            self.certificate_pem = pem
            self.query_one("#certificate-status", Static).update(f"Loaded public certificate from {path}.")
            return True
        except (OSError, UnicodeError, subprocess.TimeoutExpired, ValueError) as exc:
            self.app.notify(str(exc), title="Could not load certificate", severity="error")
            return False

    def confirm_tls(self, values: dict[str, str] | None) -> None:
        if not values:
            return
        cert = str(Path(values["cert"]).expanduser())
        key = str(Path(values["key"]).expanduser())
        try:
            check = subprocess.run(["openssl", "x509", "-in", cert, "-noout", "-checkend", "0"],
                                   stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                   timeout=15, check=False)
        except (OSError, subprocess.TimeoutExpired) as exc:
            self.app.notify(f"Could not validate certificate with openssl: {exc}", severity="error")
            return
        if check.returncode:
            detail = check.stderr.decode("utf-8", errors="replace").strip()
            self.app.notify("Certificate is invalid or expired. " + detail, severity="error")
            return
        self.app.push_screen(ConfirmDialog(
            "Install this certificate/key pair and enable TLS for the local data server and broker?"),
            lambda confirmed: self.install_tls(cert, key, confirmed))

    def install_tls(self, cert: str, key: str, confirmed: bool) -> None:
        if not confirmed:
            return
        code, output = self.app.backend._command(
            "ecce-remote-setup", "--server", "--tls", "--cert", cert, "--key", key)
        if code:
            self.app.notify(output or "TLS setup failed.", title="Could not enable TLS", severity="error")
            return
        if self.load_certificate({"path": cert}):
            self.app.notify("TLS enabled for the local server and broker; the public certificate is attached here.")
        else:
            self.app.notify("TLS is enabled locally. Load the public certificate pin into this definition separately.",
                            severity="warning")

    def generate_certificate(self, confirmed: bool) -> None:
        if not confirmed:
            return
        code, output = self.app.backend._command("ecce-dataserver-cert-generate")
        if code:
            if "--force to replace" in output:
                self.app.push_screen(ConfirmDialog(
                    "A certificate or key already exists. Replace the existing certificate and private key?"),
                    lambda replace: self.replace_certificate(replace))
                return
            self.app.notify(output or "Certificate generation failed.", title="Could not generate certificate", severity="error")
            return
        self.attach_generated_certificate()

    def replace_certificate(self, confirmed: bool) -> None:
        if not confirmed:
            return
        code, output = self.app.backend._command("ecce-dataserver-cert-generate", "--force")
        if code:
            self.app.notify(output or "Certificate generation failed.", title="Could not generate certificate", severity="error")
            return
        self.attach_generated_certificate()

    def attach_generated_certificate(self) -> None:
        cert = self.app.backend.home / ".ECCE" / "tls" / "server.pem"
        try:
            pem = cert.read_text(encoding="utf-8")
        except OSError as exc:
            self.app.notify(f"Generated certificate could not be read from {cert}: {exc}", severity="error")
            return
        self.certificate_pem = pem
        self.query_one("#certificate-status", Static).update(f"Generated and attached public certificate from {cert}.")
        self.app.notify("Certificate generated and attached to this data-server definition. TLS still needs to be enabled.")

    def action_cancel(self) -> None:
        self.dismiss(None)


class HomeScreen(Screen):
    def compose(self) -> ComposeResult:
        yield Header()
        with VerticalScroll(id="home"):
            yield Static("ECCE  /  DATA SERVER", classes="eyebrow")
            yield Label("Server administration", classes="hero")
            yield Static("Configure the resources and client profiles people receive when they join.",
                         classes="subtitle")
            with Vertical(classes="home-cards"):
                with Vertical(classes="home-card"):
                    yield Static("01  CONFIGURATION", classes="eyebrow")
                    yield Label("Client profiles", classes="card-title")
                    yield Static("Build data-server and compute-resource configurations, then assign them by user type.")
                    yield Button("Open profiles", variant="primary", id="profiles")
                with Vertical(classes="home-card"):
                    yield Static("02  SERVER", classes="eyebrow")
                    yield Label("Data server", classes="card-title")
                    yield Static("Check status, start or stop the service, and set up TLS.")
                    yield Button("Server controls", id="server")
                with Vertical(classes="home-card"):
                    yield Static("03  ACCESS", classes="eyebrow")
                    yield Label("Users & groups", classes="card-title")
                    yield Static("Create accounts, set email addresses, and assign configuration groups.")
                    yield Button("User and group setup", id="access")
            yield Button("Manage shared resource catalog", id="catalog")
            yield Static("↑↓ move   Enter select   Esc back   Ctrl+C quit", classes="hint")
        yield Footer()

    @on(Button.Pressed)
    def open_section(self, event: Button.Pressed) -> None:
        if event.button.id == "profiles":
            self.app.push_screen(ProfilesScreen())
        elif event.button.id == "server":
            self.app.push_screen(ServerScreen())
        elif event.button.id == "access":
            self.app.push_screen(AccessScreen())
        elif event.button.id == "catalog":
            self.app.push_screen(CatalogScreen("dataServers"))


class ProfilesScreen(Screen):
    BINDINGS = [("escape", "app.pop_screen", "Back")]

    def compose(self) -> ComposeResult:
        yield Header()
        with Vertical(id="workspace"):
            yield Static("CONFIGURATION  /  PROFILES", classes="eyebrow")
            yield Label("Client profiles", classes="page-title")
            yield Static("Each profile can be assigned to a group and delivered to its members.", classes="subtitle")
            yield DataTable(id="profiles-table", cursor_type="row")
            with Horizontal(classes="toolbar"):
                yield Button("New profile", variant="primary", id="new")
                yield Button("Import JSON", id="import")
                yield Button("Open selected", id="open")
                yield Button("Export selected", id="export")
                yield Button("Delete", variant="error", id="delete")
                yield Button("Shared catalog", id="catalog")
                yield Button("Back", id="back")
            yield Static("A client profile contains no passwords or private keys.", classes="hint")
        yield Footer()

    def on_mount(self) -> None:
        table = self.query_one("#profiles-table", DataTable)
        table.add_columns("Profile", "Data servers", "Compute resources", "Codes")
        _guarded(self, self.refresh_profiles)

    def refresh_profiles(self) -> None:
        table = self.query_one("#profiles-table", DataTable)
        table.clear()
        for profile in self.app.service.list_profiles():
            if profile["error"]:
                table.add_row(profile["name"], "Invalid", "—", profile["error"], key=profile["name"])
            else:
                table.add_row(profile["name"], str(profile["dataServers"]),
                              str(profile["computeResources"]), str(profile["codes"]),
                              key=profile["name"])

    def selected_name(self) -> str | None:
        table = self.query_one("#profiles-table", DataTable)
        if table.row_count == 0:
            return None
        return str(table.get_row_at(table.cursor_row)[0])

    @on(Button.Pressed)
    def action(self, event: Button.Pressed) -> None:
        action = event.button.id
        if action == "back":
            self.app.pop_screen()
        elif action == "new":
            self.app.push_screen(EntryDialog("Create a profile", [
                ("name", "Profile name", "e.g. research-team")]), self.create_profile)
        elif action == "import":
            self.app.push_screen(EntryDialog("Import a client profile", [
                ("path", "Path to JSON profile", "~/Downloads/ecce-configuration.json"),
                ("name", "Save in the server as", "e.g. research-team")]), self.import_profile)
        elif action == "open":
            name = self.selected_name()
            if name:
                try:
                    self.app.push_screen(ProfileDetailScreen(name))
                except (OSError, ProfileError, StoreError) as exc:
                    self.app.notify(str(exc), title="Could not open profile", severity="error")
            else:
                self.app.notify("Create or import a profile first.", severity="warning")
        elif action == "export":
            name = self.selected_name()
            if name:
                self.app.push_screen(EntryDialog("Export profile", [
                    ("path", "Output JSON path", f"{name}.json")]),
                    lambda values: self.export_profile(name, values))
        elif action == "delete":
            name = self.selected_name()
            if name:
                self.app.push_screen(ConfirmDialog(f"Delete the profile '{name}'?"),
                                     lambda confirmed: self.delete_profile(name, confirmed))
        elif action == "catalog":
            self.app.push_screen(CatalogScreen("dataServers"))

    def create_profile(self, values: dict[str, str] | None) -> None:
        if not values:
            return
        try:
            name = self.app.store.safe_name(values["name"])
            destination = self.app.store.profile_path(name)
            with self.app.store.lock():
                if destination.exists():
                    raise ValueError(f"Profile '{name}' already exists.")
                self.app.store.save_profile_definition(name, empty_profile())
            self.refresh_profiles()
            self.app.push_screen(ProfileDetailScreen(name))
        except (ValueError, OSError, ProfileError, StoreError) as exc:
            self.app.notify(str(exc), title="Could not create profile", severity="error")

    def import_profile(self, values: dict[str, str] | None) -> None:
        if not values:
            return
        try:
            name = self.app.store.safe_name(values["name"])
            destination = self.app.store.profile_path(name)
            source = Path(values["path"]).expanduser()
            imported = load_profile(source)
            with self.app.store.lock():
                if destination.exists():
                    self.app.notify(f"Profile '{name}' already exists. Delete it or choose another name.", severity="warning")
                    return
                self.app.store.save_profile_definition(name, imported)
            self.refresh_profiles()
            self.app.notify(f"Imported {source} as '{name}'.")
        except (ValueError, OSError, ProfileError, StoreError) as exc:
            self.app.notify(str(exc), title="Could not import profile", severity="error")

    def export_profile(self, name: str, values: dict[str, str] | None) -> None:
        if not values:
            return
        try:
            save_profile(Path(values["path"]).expanduser(), self.app.store.load_profile(name))
            self.app.notify(f"Exported profile to {values['path']}.")
        except (ValueError, OSError, ProfileError, StoreError) as exc:
            self.app.notify(str(exc), title="Could not export profile", severity="error")

    def delete_profile(self, name: str, confirmed: bool) -> None:
        if not confirmed:
            return
        try:
            delete_profile(self.app.store, name)
            self.refresh_profiles()
            self.app.notify(f"Deleted profile '{name}'.")
        except (OSError, ValueError, StoreError) as exc:
            self.app.notify(str(exc), title="Could not delete profile", severity="error")


class ProfileDetailScreen(Screen):
    BINDINGS = [("escape", "app.pop_screen", "Back")]

    def __init__(self, profile_name: str):
        super().__init__()
        self.profile_name = profile_name
        self.section = "servers"
        self.profile: dict[str, Any] = {}
        self.visible_entries: list[tuple[str, int | str, dict[str, Any]]] = []

    def compose(self) -> ComposeResult:
        yield Header()
        with Vertical(id="workspace"):
            yield Static("CONFIGURATION  /  PROFILE EDITOR", classes="eyebrow")
            yield Label(self.profile_name, classes="page-title")
            yield Static("Choose a section, then add or remove entries. Changes are saved as you go.", classes="subtitle")
            with Horizontal(classes="section-tabs"):
                yield Button("Data servers", id="section-servers")
                yield Button("Compute resources", id="section-resources")
                yield Button("Job creation codes", id="section-codes")
            yield DataTable(id="entries-table", cursor_type="row")
            with Horizontal(classes="toolbar"):
                yield Button("Add entry", variant="primary", id="add")
                yield Button("Remove selected", variant="error", id="remove")
                yield Button("Back to profiles", id="back")
        yield Footer()

    def on_mount(self) -> None:
        self.query_one("#entries-table", DataTable).add_columns("Name", "Details")
        _guarded(self, self.refresh_profile_entries)

    def refresh_profile_entries(self) -> None:
        self.profile = self.app.store.load_profile_definition(self.profile_name)
        # Resolve once here for validation; retain the direct profile separately
        # so catalog entries stay references instead of becoming copies.
        self.app.store.load_profile(self.profile_name)
        db = self.app.store.load()
        catalog = self.app.store.load_catalog()
        assignments = db["profileCatalogs"].get(self.profile_name, {})
        table = self.query_one("#entries-table", DataTable)
        table.clear()
        self.visible_entries = []
        if self.section == "servers":
            section = "dataServers"
            for index, entry in enumerate(self.profile[section]):
                table.add_row(entry["name"], entry["url"], key=f"profile-{index}")
                self.visible_entries.append(("profile", index, entry))
        elif self.section == "resources":
            section = "computeResources"
            for index, entry in enumerate(self.profile[section]):
                detail = f"{entry['host']}  ·  {len(entry['codes'])} codes  ·  {len(entry['queues'])} queues"
                table.add_row(entry["name"], detail, key=f"profile-{index}")
                self.visible_entries.append(("profile", index, entry))
        else:
            for index, name in enumerate(self.profile["jobCreationCodes"]):
                table.add_row(name, "Available for calculation creation", key=str(index))
                self.visible_entries.append(("profile", index, {"name": name}))
        if self.section in {"servers", "resources"}:
            section = "dataServers" if self.section == "servers" else "computeResources"
            for item_id in assignments.get(section, []):
                entry = catalog[section][item_id]
                detail = entry["url"] if section == "dataServers" else (
                    f"{entry['host']}  ·  {len(entry['codes'])} codes  ·  {len(entry['queues'])} queues")
                table.add_row(entry["name"], detail, key=f"catalog-{item_id}")
                self.visible_entries.append(("catalog", item_id, entry))
        for button_id in ("section-servers", "section-resources", "section-codes"):
            self.query_one(f"#{button_id}", Button).variant = "primary" if button_id.endswith(self.section) else "default"
        self.query_one("#add", Button).label = "Select codes" if self.section == "codes" else "Add entry"

    @on(Button.Pressed)
    def action(self, event: Button.Pressed) -> None:
        action = event.button.id or ""
        if action.startswith("section-"):
            self.section = action.removeprefix("section-")
            try:
                self.refresh_profile_entries()
            except (OSError, ProfileError, StoreError) as exc:
                self.app.notify(str(exc), severity="error")
        elif action == "back":
            self.app.pop_screen()
        elif action == "add":
            self.add_entry()
        elif action == "remove":
            self.remove_entry()

    def add_entry(self) -> None:
        if self.section == "servers":
            section = "dataServers"
        elif self.section == "resources":
            section = "computeResources"
        else:
            codes = _available_codes(self.app.backend.ecce_home)
            codes.extend(sorted(set(self.profile["jobCreationCodes"]) - set(codes),
                                key=str.casefold))
            self.app.push_screen(
                JobCreationCodeSelectionDialog(codes, self.profile["jobCreationCodes"]),
                self.save_job_creation_codes)
            return
        self.app.push_screen(CatalogScreen(section, select_mode=True), self.attach_catalog_item)

    def attach_catalog_item(self, item_id: str | None) -> None:
        if not item_id:
            return
        section = "dataServers" if self.section == "servers" else "computeResources"
        try:
            with self.app.store.lock():
                item = self.app.store.load_catalog()[section][item_id]
                effective = self.app.store.load_profile(self.profile_name)
                if any(existing["name"].casefold() == item["name"].casefold()
                       for existing in effective[section]):
                    self.app.notify("This profile already contains a resource with that name.", severity="warning")
                    return
                db = self.app.store.load()
                assignments = db["profileCatalogs"].setdefault(
                    self.profile_name, {"dataServers": [], "computeResources": []})
                refs = assignments.setdefault(section, [])
                if item_id in refs:
                    self.app.notify("That catalog item is already assigned to this profile.", severity="warning")
                    return
                refs.append(item_id)
                self.app.store.save(db)
            self.refresh_profile_entries()
            self.app.notify("Shared catalog item assigned to this profile.")
        except (OSError, ValueError, ProfileError, StoreError) as exc:
            self.app.notify(str(exc), title="Could not assign catalog item", severity="error")

    def save_job_creation_codes(self, selected: list[str] | None) -> None:
        if selected is None:
            return
        # Apply only what the administrator added or removed in the dialog, so
        # a code changed meanwhile by another administrator is kept.
        shown = set(self.profile["jobCreationCodes"])
        chosen = set(selected)

        def change(profile: dict[str, Any]) -> None:
            codes = (set(profile["jobCreationCodes"]) - (shown - chosen)) | (chosen - shown)
            profile["jobCreationCodes"] = sorted(codes, key=str.casefold)

        try:
            self.save(change)
        except (OSError, ValueError, ProfileError, StoreError) as exc:
            self.app.notify(str(exc), title="Could not add code", severity="error")

    def save(self, change: Any) -> None:
        """Re-read the profile, apply change and save, inside one lock."""
        try:
            self.app.store.update_profile_definition(self.profile_name, change)
        finally:
            self.refresh_profile_entries()
        self.app.notify("Profile saved.")

    def remove_entry(self) -> None:
        table = self.query_one("#entries-table", DataTable)
        if table.row_count == 0:
            self.app.notify("There are no entries to remove.", severity="warning")
            return
        row_index = table.cursor_row
        entry_name = str(table.get_row_at(row_index)[0])
        self.app.push_screen(ConfirmDialog(f"Remove '{entry_name}' from this profile?"),
                             lambda confirmed: self.confirm_remove(row_index, confirmed))

    def confirm_remove(self, row_index: int, confirmed: bool) -> None:
        if not confirmed:
            return
        try:
            source, item_id, entry = self.visible_entries[row_index]
            if source == "catalog":
                with self.app.store.lock():
                    db = self.app.store.load()
                    section = "dataServers" if self.section == "servers" else "computeResources"
                    refs = db["profileCatalogs"].get(self.profile_name, {}).get(section, [])
                    refs.remove(item_id)
                    self.app.store.save(db)
                self.refresh_profile_entries()
                self.app.notify("Removed shared catalog item from this profile.")
            else:
                collection = {"servers": "dataServers", "resources": "computeResources", "codes": "jobCreationCodes"}[self.section]
                target = entry["name"] if collection == "jobCreationCodes" else entry

                # Remove the entry the administrator saw, not whatever now
                # sits at that index of a list another administrator changed.
                def change(profile: dict[str, Any]) -> None:
                    if target not in profile[collection]:
                        raise ValueError(f"'{entry['name']}' was changed or removed meanwhile by "
                                         "another administrator; the list has been reloaded.")
                    profile[collection].remove(target)

                self.save(change)
        except (OSError, ValueError, ProfileError, StoreError) as exc:
            self.app.notify(str(exc), title="Could not remove entry", severity="error")


class CatalogScreen(Screen):
    """Reusable data-server and compute-resource definitions."""

    BINDINGS = [("escape", "back", "Back")]

    def __init__(self, section: str = "dataServers", *, select_mode: bool = False):
        super().__init__()
        self.section = section
        self.select_mode = select_mode
        self.item_ids: list[str] = []

    def compose(self) -> ComposeResult:
        yield Header()
        with Vertical(id="workspace"):
            yield Static("SHARED CONFIGURATION  /  RESOURCE CATALOG", classes="eyebrow")
            yield Label("Reusable resources", classes="page-title")
            yield Static("Define each server or compute resource once, then attach it to any number of profiles.", classes="subtitle")
            with Horizontal(classes="section-tabs"):
                yield Button("Data servers", id="catalog-servers")
                yield Button("Compute resources", id="catalog-resources")
            yield DataTable(id="catalog-table", cursor_type="row")
            with Horizontal(classes="toolbar"):
                yield Button("New definition", variant="primary", id="new")
                yield Button("Edit selected", id="edit")
                yield Button("Delete selected", variant="error", id="delete")
                yield Button("Use selected", variant="primary", id="use")
                yield Button("Back", id="back")
        yield Footer()

    def on_mount(self) -> None:
        self.query_one("#catalog-table", DataTable).add_columns("Name", "Address / host", "Details")
        self.query_one("#use", Button).display = self.select_mode
        _guarded(self, self.refresh_catalog)

    def refresh_catalog(self) -> None:
        section = self.section
        table = self.query_one("#catalog-table", DataTable)
        table.clear()
        self.item_ids = []
        for entry in self.app.service.list_catalog(section):
            table.add_row(entry["name"], entry["address"], entry["details"], key=entry["id"])
            self.item_ids.append(entry["id"])
        for button_id in ("catalog-servers", "catalog-resources"):
            self.query_one(f"#{button_id}", Button).variant = (
                "primary" if button_id.endswith("servers") == (section == "dataServers") else "default")

    def selected_id(self) -> str | None:
        table = self.query_one("#catalog-table", DataTable)
        return self.item_ids[table.cursor_row] if table.row_count else None

    @on(Button.Pressed)
    def action(self, event: Button.Pressed) -> None:
        action = event.button.id
        if action == "back":
            self.action_back()
        elif action == "catalog-servers":
            self.section = "dataServers"
            self.refresh_catalog()
        elif action == "catalog-resources":
            self.section = "computeResources"
            self.refresh_catalog()
        elif action == "new":
            self.edit_item(None)
        elif action == "edit":
            item_id = self.selected_id()
            if item_id:
                self.edit_item(item_id)
            else:
                self.app.notify("Select a catalog entry first.", severity="warning")
        elif action == "delete":
            item_id = self.selected_id()
            if item_id:
                entry = self.app.store.load_catalog()[self.section][item_id]
                self.app.push_screen(ConfirmDialog(f"Delete '{entry['name']}' from the shared catalog?"),
                                     lambda confirmed: self.delete_item(item_id, confirmed))
            else:
                self.app.notify("Select a catalog entry first.", severity="warning")
        elif action == "use":
            item_id = self.selected_id()
            if item_id:
                self.dismiss(item_id)
            else:
                self.app.notify("Select a catalog entry first.", severity="warning")

    def action_back(self) -> None:
        if self.select_mode:
            self.dismiss(None)
        else:
            self.app.pop_screen()

    def edit_item(self, item_id: str | None) -> None:
        catalog = self.app.store.load_catalog()
        old = catalog[self.section].get(item_id, {}) if item_id else {}
        if self.section == "dataServers":
            self.app.push_screen(DataServerDefinitionDialog(old),
                                 lambda values: self.save_item(item_id, values, old))
        else:
            self.compute_edit = {
                "name": old.get("name", ""), "host": old.get("host", ""),
                "processors": str(old.get("processors", 1)),
                "nodes": str(old.get("nodes", 0)),
                "allocation": str(bool(old.get("allocationAccounts", False))).lower(),
                "queue_manager": self._queue_manager_choice(old.get("queueManager", "None")),
                "codes": [dict(code) for code in old.get("codes", [])],
                "queues": [dict(queue) for queue in old.get("queues", [])],
                "settings": json.dumps(old.get("settings", []), indent=2),
            }
            self.app.push_screen(ComputeResourceSectionsDialog(),
                                 lambda choice: self.compute_section_chosen(item_id, old, choice))

    @staticmethod
    def _queue_manager_choice(value: Any) -> str:
        choices = ("None", "Slurm", "PBS", "LSF", "SGE", "LoadLeveler")
        if isinstance(value, str):
            return next((choice for choice in choices if choice.casefold() == value.casefold()), "None")
        return "None"

    def compute_section_chosen(self, item_id: str | None, old: dict[str, Any],
                               choice: str | None) -> None:
        if choice is None:
            return
        if choice == "save":
            values = dict(self.compute_edit)
            values["codes"] = json.dumps(values["codes"])
            values["queues"] = json.dumps(values["queues"])
            self.save_item(item_id, values, old)
        elif choice == "details":
            self.edit_compute_details(item_id, old)
        elif choice == "codes":
            old_codes = {code["name"]: code for code in self.compute_edit["codes"]}
            available_codes = self.available_codes()
            available_codes.extend(sorted(set(old_codes) - set(available_codes)))
            self.app.push_screen(
                CodeSelectionDialog(available_codes, old_codes),
                lambda selected: self.compute_codes_selected(item_id, old, selected))
        elif choice == "queues":
            self.app.push_screen(
                QueueSelectionDialog(self.compute_edit["queues"]),
                lambda queues: self.compute_queues_selected(item_id, old, queues))
        elif choice == "json":
            self.app.push_screen(EntryDialog("Free JSON entry", [], [
                ("codes", "Codes JSON list", "[]", json.dumps(self.compute_edit["codes"], indent=2)),
                ("queues", "Queues JSON list", "[]", json.dumps(self.compute_edit["queues"], indent=2)),
                ("settings", "Machine settings JSON list", "[]", self.compute_edit["settings"]),
            ]), lambda values: self.compute_json_saved(item_id, old, values))

    def _return_to_compute_sections(self, item_id: str | None, old: dict[str, Any]) -> None:
        self.app.push_screen(ComputeResourceSectionsDialog(),
                             lambda choice: self.compute_section_chosen(item_id, old, choice))

    def compute_codes_selected(self, item_id: str | None, old: dict[str, Any],
                               selected: list[dict[str, Any]] | None) -> None:
        if selected is None:
            self._return_to_compute_sections(item_id, old)
            return
        self.compute_edit["codes"] = selected
        self._return_to_compute_sections(item_id, old)

    def compute_queues_selected(self, item_id: str | None, old: dict[str, Any],
                                queues: list[dict[str, Any]] | None) -> None:
        if queues is None:
            self._return_to_compute_sections(item_id, old)
            return
        self.compute_edit["queues"] = queues
        self._return_to_compute_sections(item_id, old)

    def compute_json_saved(self, item_id: str | None, old: dict[str, Any],
                           values: dict[str, str] | None) -> None:
        if values is None:
            self._return_to_compute_sections(item_id, old)
            return
        try:
            self.compute_edit["codes"] = json.loads(values["codes"] or "[]")
            self.compute_edit["queues"] = json.loads(values["queues"] or "[]")
            self.compute_edit["settings"] = values["settings"]
            self._return_to_compute_sections(item_id, old)
        except (json.JSONDecodeError, TypeError) as exc:
            self.app.notify(f"Invalid resource JSON: {exc}", severity="error")
            self._return_to_compute_sections(item_id, old)

    def available_codes(self) -> list[str]:
        return _available_codes(self.app.backend.ecce_home)

    def edit_compute_details(self, item_id: str | None, old: dict[str, Any]) -> None:
        fields = [
            ("name", "Registration name", "Cluster", self.compute_edit["name"]),
            ("host", "Host or SSH alias", "cluster.example.org", self.compute_edit["host"]),
            ("processors", "Processors per node", "64", self.compute_edit["processors"]),
            ("nodes", "Nodes", "1", self.compute_edit["nodes"]),
            ("allocation", "Allocation accounts: true or false", "false", self.compute_edit["allocation"]),
            ("queue_manager", "Queue manager", "Choose queue manager", self.compute_edit["queue_manager"],
             [(manager, manager) for manager in ("None", "Slurm", "PBS", "LSF", "SGE", "LoadLeveler")]),
        ]
        self.app.push_screen(
            EntryDialog("Edit compute details", fields, [
                ("settings", "Machine settings JSON list", "[]", self.compute_edit["settings"])]),
            lambda values: self.compute_details_saved(item_id, old, values))

    def compute_details_saved(self, item_id: str | None, old: dict[str, Any],
                              values: dict[str, str] | None) -> None:
        if values is None:
            self._return_to_compute_sections(item_id, old)
            return
        self.compute_edit.update(values)
        self._return_to_compute_sections(item_id, old)

    def save_item(self, item_id: str | None, values: dict[str, str] | None,
                  old: dict[str, Any]) -> None:
        if not values:
            return
        try:
            if self.section == "dataServers":
                pem = values.get("pem", old.get("tlsCertificatePem", ""))
                entry = {"name": values["name"], "url": values["url"], "tlsCertificatePem": pem}
                candidate = {"format": "ecce-configuration", "version": 2,
                             "dataServers": [entry], "computeResources": [], "jobCreationCodes": []}
            else:
                self.app.service.save_compute_resource({
                    "name": values["name"], "host": values["host"],
                    "processors": int(values["processors"]), "nodes": int(values["nodes"] or "0"),
                    "allocationAccounts": values["allocation"].lower() in {"true", "1", "yes"},
                    "queueManager": values["queue_manager"] or "None",
                    "codes": json.loads(values["codes"] or "[]"),
                    "queues": json.loads(values["queues"] or "[]"),
                    "settings": json.loads(values["settings"] or "[]"),
                }, item_id or "")
                self.refresh_catalog()
                self.app.notify("Shared catalog definition saved. Profiles using it will see this update.")
                return
            entry = normalize_profile(candidate)[self.section][0]
            with self.app.store.lock():
                catalog = self.app.store.load_catalog()
                for other_id, other in catalog[self.section].items():
                    if other_id != item_id and other["name"].casefold() == entry["name"].casefold():
                        raise ValueError(f"A {self.section} catalog entry named '{entry['name']}' already exists.")
                if item_id:
                    db = self.app.store.load()
                    for profile_name, refs in db["profileCatalogs"].items():
                        if item_id not in refs.get(self.section, []):
                            continue
                        embedded = self.app.store.load_profile_definition(profile_name)[self.section]
                        other_names = {value["name"].casefold() for value in embedded}
                        other_names.update(
                            catalog[self.section][other_ref]["name"].casefold()
                            for other_ref in refs.get(self.section, []) if other_ref != item_id)
                        if entry["name"].casefold() in other_names:
                            raise ValueError(
                                f"'{entry['name']}' would duplicate a resource in profile '{profile_name}'.")
                item_id = item_id or self.app.store.new_catalog_id()
                catalog[self.section][item_id] = entry
                self.app.store.save_catalog(catalog)
            self.refresh_catalog()
            self.app.notify("Shared catalog definition saved. Profiles using it will see this update.")
        except (OSError, ValueError, KeyError, TypeError, ProfileError, StoreError) as exc:
            self.app.notify(str(exc), title="Could not save catalog definition", severity="error")

    def delete_item(self, item_id: str, confirmed: bool) -> None:
        if not confirmed:
            return
        try:
            with self.app.store.lock():
                db = self.app.store.load()
                assigned = [profile for profile, refs in db["profileCatalogs"].items()
                            if item_id in refs.get(self.section, [])]
                if assigned:
                    self.app.notify("Remove this item from profiles first: " + ", ".join(sorted(assigned)), severity="warning")
                    return
                catalog = self.app.store.load_catalog()
                del catalog[self.section][item_id]
                self.app.store.save_catalog(catalog)
        except (KeyError, StoreError) as exc:
            self.app.notify(str(exc), title="Could not delete catalog definition", severity="error")
            return
        self.refresh_catalog()
        self.app.notify("Deleted shared catalog definition.")


class ServerScreen(Screen):
    BINDINGS = [("escape", "app.pop_screen", "Back")]

    def compose(self) -> ComposeResult:
        yield Header()
        with Vertical(id="workspace"):
            yield Static("SERVER  /  SERVICE CONTROL", classes="eyebrow")
            yield Label("Data server", classes="page-title")
            yield Static("Commands run as the account that owns this data server.", classes="subtitle")
            yield Static("Generate a certificate here, or load a certificate/key pair to enable TLS for the data server and broker.", classes="hint")
            yield Static("Loading status…", id="status", classes="status-panel")
            with Horizontal(classes="toolbar"):
                yield Button("Refresh status", id="status-button")
                yield Button("Start", variant="primary", id="start")
                yield Button("Stop", variant="error", id="stop")
            with Horizontal(classes="toolbar"):
                yield Button("Generate TLS certificate", id="generate-certificate")
                yield Button("Load certificate/key and enable TLS", id="enable-tls")
                yield Button("Back", id="back")
        yield Footer()

    def on_mount(self) -> None:
        self.refresh_status()

    def run_command(self, name: str, *args: str) -> tuple[int, str]:
        return self.app.backend._command(name, *args)

    def refresh_status(self) -> None:
        status = self.app.service.get_status()
        self.query_one("#status", Static).update(status["message"])

    @on(Button.Pressed)
    def action(self, event: Button.Pressed) -> None:
        action = event.button.id
        if action == "back":
            self.app.pop_screen()
        elif action == "status-button":
            self.refresh_status()
        elif action in {"start", "stop"}:
            if action == "stop":
                self.app.push_screen(ConfirmDialog("Stop the ECCE data server?"),
                                     lambda confirmed: self.execute("ecce-dataserver-stop", (), confirmed))
            else:
                self.execute("ecce-dataserver-start", (), True)
        elif action == "generate-certificate":
            self.app.push_screen(ConfirmDialog(
                "Generate a TLS certificate and private key, enable TLS, and restart the data server if it is running? Existing files are preserved."),
                self.generate_certificate)
        elif action == "enable-tls":
            self.app.push_screen(EntryDialog("Load a certificate/key pair and enable TLS", [
                ("cert", "Certificate PEM file", "~/server.pem"),
                ("key", "Matching private key file", "~/server.key")]), self.confirm_tls)

    def confirm_tls(self, values: dict[str, str] | None) -> None:
        if not values:
            return
        cert = str(Path(values["cert"]).expanduser())
        key = str(Path(values["key"]).expanduser())
        try:
            check = subprocess.run(
                ["openssl", "x509", "-in", cert, "-noout", "-checkend", "0"],
                stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                timeout=15, check=False,
            )
        except (OSError, subprocess.TimeoutExpired) as exc:
            self.app.notify(f"Could not validate certificate with openssl: {exc}", severity="error")
            return
        if check.returncode:
            detail = check.stderr.decode("utf-8", errors="replace").strip()
            self.app.notify("Certificate is invalid or expired. " + detail, severity="error")
            return
        self.app.push_screen(ConfirmDialog(
            "Install this certificate/key pair and enable TLS for the data server and broker?"),
            lambda confirmed: self.install_tls(cert, key, confirmed))

    def install_tls(self, cert: str, key: str, confirmed: bool) -> None:
        if confirmed:
            self.execute("ecce-remote-setup", ("--server", "--tls", "--cert", cert, "--key", key), True)

    def generate_certificate(self, confirmed: bool) -> None:
        if not confirmed:
            return
        code, output = self.app.backend.commands.generate_tls()
        if code and "--force to replace" in output:
            self.app.push_screen(ConfirmDialog(
                "A certificate or key already exists. Replace it, enable TLS, and restart the data server if it is running?"),
                self.replace_certificate)
            return
        self.app.notify(output or ("TLS enabled." if code == 0
                                   else "Certificate generation failed."),
                        severity="information" if code == 0 else "error", timeout=8)
        self.refresh_status()

    def replace_certificate(self, confirmed: bool) -> None:
        if confirmed:
            code, output = self.app.backend.commands.generate_tls(force=True)
            self.app.notify(output or ("TLS enabled." if code == 0 else "TLS setup failed."),
                            severity="information" if code == 0 else "error", timeout=8)
            self.refresh_status()

    def execute(self, command: str, args: tuple[str, ...], confirmed: bool) -> None:
        if not confirmed:
            return
        code, output = self.run_command(command, *args)
        self.app.notify(output or ("Command completed." if code == 0 else "Command failed."),
                        severity="information" if code == 0 else "error", timeout=8)
        self.refresh_status()


class AccessScreen(Screen):
    BINDINGS = [("escape", "app.pop_screen", "Back")]

    def compose(self) -> ComposeResult:
        yield Header()
        with Vertical(id="workspace"):
            yield Static("ACCESS  /  USERS AND GROUPS", classes="eyebrow")
            yield Label("User and group setup", classes="page-title")
            yield Static("Create accounts, set contact details, assign groups, and map each group to a client profile.", classes="subtitle")
            with Horizontal(classes="section-tabs"):
                yield Button("Open user management", variant="primary", id="users-tab")
                yield Button("Open group management", id="groups-tab")
            with Horizontal(classes="home-cards"):
                with Vertical(classes="home-card"):
                    yield Label("Users", classes="card-title")
                    yield Static("Manage data-server logins, email addresses, and group membership.")
                    yield Button("Manage users", variant="primary", id="users")
                with Vertical(classes="home-card"):
                    yield Label("Groups / user types", classes="card-title")
                    yield Static("Create user types and choose the client profile each one receives.")
                    yield Button("Manage groups", id="groups")
            yield Button("Back", id="back")
        yield Footer()

    @on(Button.Pressed)
    def action(self, event: Button.Pressed) -> None:
        if event.button.id == "back":
            self.app.pop_screen()
        elif event.button.id in {"users", "users-tab"}:
            self.app.push_screen(UsersScreen())
        elif event.button.id in {"groups", "groups-tab"}:
            self.app.push_screen(GroupsScreen())


class UsersScreen(Screen):
    BINDINGS = [("escape", "app.pop_screen", "Back")]

    def compose(self) -> ComposeResult:
        yield Header()
        with Vertical(id="workspace"):
            yield Static("ACCESS  /  USERS", classes="eyebrow")
            with Horizontal(classes="section-tabs"):
                yield Button("Users", variant="primary", id="manage-users-tab")
                yield Button("Groups / user types", id="manage-groups-tab")
            yield Label("Data-server users", classes="page-title")
            yield Static("A user can use a profile assigned directly or combine the profiles assigned to their groups.", classes="subtitle")
            yield DataTable(id="users-table", cursor_type="row")
            with Horizontal(classes="toolbar"):
                yield Button("Add user", variant="primary", id="add")
                yield Button("Bulk import CSV", id="import-csv")
                yield Button("Edit user / profile", id="edit")
                yield Button("Email configuration", id="send-profile")
            with Horizontal(classes="toolbar"):
                yield Button("Change selected user's password", variant="primary", id="password")
                yield Button("Delete account", variant="error", id="delete")
                yield Button("Back", id="back")
        yield Footer()

    def on_mount(self) -> None:
        self.query_one("#users-table", DataTable).add_columns("Username", "Email", "Groups", "Client profile")
        _guarded(self, self.refresh_users)

    def refresh_users(self) -> None:
        table = self.query_one("#users-table", DataTable)
        table.clear()
        for user in self.app.service.list_users():
            table.add_row(user["username"], user["email"] or "—",
                          ", ".join(user["groups"]) or "—", user["profile"] or "—",
                          key=user["username"])

    def selected_user(self) -> str | None:
        table = self.query_one("#users-table", DataTable)
        return str(table.get_row_at(table.cursor_row)[0]) if table.row_count else None

    @on(Button.Pressed)
    def action(self, event: Button.Pressed) -> None:
        action = event.button.id
        if action == "back":
            self.app.pop_screen()
        elif action == "manage-groups-tab":
            self.app.pop_screen()
            self.app.push_screen(GroupsScreen())
        elif action == "add":
            profile_options = [("Use assigned group profile(s)", "__group_profiles__")]
            profile_options.extend((profile, profile) for profile in sorted(
                p.stem for p in self.app.store.profiles_dir.glob("*.json")))
            self.app.push_screen(EntryDialog("Create data-server user", [
                ("username", "Username (letters and numbers)", "jsmith"),
                ("first", "First name", "Jordan"), ("last", "Last name", "Smith"),
                ("email", "Email address", "jsmith@example.org"),
                ("groups", "Groups (comma separated)", "research"),
                ("profile", "Client configuration profile", "Choose a profile", "__group_profiles__",
                 profile_options),
                ("client", "Client location: local or remote", "remote", "remote"),
                ("password", "Initial password", "Enter password"),
                ("password_again", "Repeat password", "Repeat password")]), self.create_user)
        elif action == "import-csv":
            groups = ", ".join(sorted(self.app.store.load()["groups"]))
            profiles = ", ".join(sorted(p.stem for p in self.app.store.profiles_dir.glob("*.json")))
            self.app.push_screen(EntryDialog("Bulk import CSV (username/email required; group(s)/profile optional)", [
                ("path", "CSV file path", "/path/to/users.csv"),
                ("groups", "Default groups (CSV group/groups column overrides)", groups),
                ("profile", f"Default profile (CSV profile column overrides; available: {profiles or 'none'})", "Optional; blank uses group profiles"),
                ("client", "Client location: local or remote", "remote", "remote")]),
                self.import_csv_users)
        elif action == "edit":
            username = self.selected_user()
            if username:
                record = self.app.store.load()["users"].get(username, {})
                profiles = ", ".join(sorted(p.stem for p in self.app.store.profiles_dir.glob("*.json")))
                profile_options = [("Use assigned group profile(s)", "__group_profiles__")]
                profile_options.extend((profile, profile) for profile in sorted(
                    p.stem for p in self.app.store.profiles_dir.glob("*.json")))
                current_profile = record.get("profile", "") or "__group_profiles__"
                if current_profile != "__group_profiles__" and current_profile not in {
                        option[1] for option in profile_options}:
                    profile_options.append((f"{current_profile} (unavailable)", current_profile))
                self.app.push_screen(EntryDialog("Update user details", [
                    ("email", "Email address", "jsmith@example.org", record.get("email", "")),
                    ("groups", "Groups (comma separated)", "research, teaching",
                     ",".join(record.get("groups", []))),
                    ("profile", f"Client configuration profile (available: {profiles or 'none'})",
                     "Choose a profile", current_profile, profile_options),
                    ("client", "Client location: local or remote", "remote", "remote")]),
                    lambda values: self.update_user(username, values))
        elif action == "password":
            username = self.selected_user()
            if username:
                self.app.push_screen(EntryDialog(f"Change password for {username}", [
                    ("password", "New password", "Enter password"),
                    ("password_again", "Repeat password", "Repeat password")]),
                    lambda values: self.change_password(username, values))
        elif action == "send-profile":
            username = self.selected_user()
            if username:
                self.email_user_profile(username)
        elif action == "delete":
            username = self.selected_user()
            if username:
                self.app.push_screen(ConfirmDialog(
                    f"Revoke the data-server login for '{username}'? Their stored data will be kept."),
                    lambda confirmed: self.delete_user(username, confirmed))

    def _group_names(self, value: str) -> list[str]:
        names = list(dict.fromkeys(part.strip() for part in value.split(",") if part.strip()))
        db = self.app.store.load()
        missing = sorted(set(names) - set(db["groups"]))
        if missing:
            raise ValueError("Create these groups first: " + ", ".join(missing))
        return names

    def import_csv_users(self, values: dict[str, str] | None) -> None:
        if not values:
            return
        try:
            results = self.app.backend.import_users_csv(
                values["path"], values["groups"], values["profile"], values["client"])
            self.refresh_users()
            for result in results:
                print(result)
            created = sum(1 for result in results if result.endswith("configuration email attempted separately"))
            self.app.notify(f"CSV import finished: {created} users created. Check terminal output for separate email delivery results.")
        except (OSError, ValueError, StoreError, ProfileError) as exc:
            self.app.notify(str(exc), title="Could not import users", severity="error")

    def _profile_name(self, value: str) -> str:
        name = value.strip()
        if not name:
            return ""
        path = self.app.store.profile_path(name)
        if not path.is_file():
            raise ValueError(f"No profile named '{name}'.")
        self.app.store.load_profile(name)
        return name

    def create_user(self, values: dict[str, str] | None) -> None:
        if not values:
            return
        try:
            username = self.app.store.safe_name(values["username"])
            if not username.isalnum():
                raise ValueError("ECCE usernames must contain letters and numbers only.")
            if username in self.app.backend._server_accounts():
                raise ValueError(f"Data-server account '{username}' already exists.")
            email = self.app.backend._email(values["email"])
            groups = self._group_names(values["groups"])
            profile_name = self._profile_name(values.get("profile", ""))
            client = values["client"].strip().lower()
            if client not in {"local", "remote"}:
                raise ValueError("Client location must be local or remote.")
            if values["password"] != values["password_again"] or not values["password"]:
                raise ValueError("Enter the same non-empty password twice.")
            if email and (groups or profile_name):
                record = {"email": email, "groups": groups, "profile": profile_name}
                client_profile = self.app.backend._user_profile(record)
                self.app.backend._validate_client_location(client_profile, client[0])
            code, output = self.app.backend._command(
                "ecce-dataserver-adduser", "--stdin", username,
                values["first"].strip() or username, values["last"].strip() or username,
                input_text=values["password"] + "\n")
            if code:
                raise ValueError(output or "Account creation failed.")
            record = {"email": email, "groups": groups, "profile": profile_name}
            db = self.app.store.load()
            db["users"][username] = record
            self.app.backend._sync_group_file_access(db)
            self.app.store.save(db)
            self.refresh_users()
            if email and (groups or profile_name):
                self.app.backend.deliver_user_profile(username, record, client[0])
            self.app.notify(f"Created user '{username}'.")
        except (OSError, ValueError, StoreError, ProfileError) as exc:
            self.app.notify(str(exc), title="Could not create user", severity="error")

    def update_user(self, username: str, values: dict[str, str] | None) -> None:
        if not values:
            return
        try:
            record = self.app.store.load()["users"].get(username)
            if record is None:
                raise ValueError(f"No managed details for '{username}'.")
            record["email"] = self.app.backend._email(values["email"])
            record["groups"] = self._group_names(values["groups"])
            record["profile"] = self._profile_name(values.get("profile", ""))
            db = self.app.store.load()
            db["users"][username] = record
            if record["email"] and (record["groups"] or record["profile"]):
                location = values["client"].strip().lower()
                if location not in {"local", "remote"}:
                    raise ValueError("Client location must be local or remote.")
                profile = self.app.backend._user_profile(record, db)
                self.app.backend._validate_client_location(profile, location[0])
            self.app.backend._sync_group_file_access(db)
            self.app.store.save(db)
            self.refresh_users()
            if record["email"] and (record["groups"] or record["profile"]):
                self.app.push_screen(ConfirmDialog(f"Email the updated configuration to {record['email']}?"),
                                     lambda confirmed: self.deliver_update(username, record, location[0], confirmed))
                return
            self.app.notify(f"Updated '{username}'.")
        except (OSError, ValueError, StoreError, ProfileError) as exc:
            self.app.notify(str(exc), title="Could not update user", severity="error")

    def deliver_update(self, username: str, record: dict[str, Any], location: str,
                       confirmed: bool) -> None:
        if confirmed:
            self.app.backend.deliver_user_profile(username, record, location)
            self.app.notify(f"Configuration delivery attempted for '{username}'.")

    def email_user_profile(self, username: str) -> None:
        try:
            db = self.app.store.load()
            record = db["users"].get(username)
            if record is None:
                raise ValueError(f"No managed details for '{username}'.")
            if not record.get("email"):
                raise ValueError(f"Add an email address for '{username}' first.")
            profile = self.app.backend._user_profile(record, db)
            self.app.push_screen(EntryDialog(f"Email configuration to {username}", [
                ("client", "Client location: local or remote", "remote", "remote")]),
                lambda values: self.confirm_profile_email(username, record, profile, values))
        except (OSError, ValueError, StoreError, ProfileError) as exc:
            self.app.notify(str(exc), title="Could not prepare configuration email", severity="error")

    def confirm_profile_email(self, username: str, record: dict[str, Any],
                              profile: dict[str, Any],
                              values: dict[str, str] | None) -> None:
        if not values:
            return
        location = values["client"].strip().lower()
        if location not in {"local", "remote"}:
            self.app.notify("Client location must be local or remote.", severity="error")
            return
        try:
            self.app.backend._validate_client_location(profile, location[0])
        except ValueError as exc:
            self.app.notify(str(exc), severity="error")
            return
        self.app.push_screen(
            ConfirmDialog(f"Email the configuration and username '{username}' to {record['email']}?"),
            lambda confirmed: self.deliver_update(username, record, location[0], confirmed)
        )

    def change_password(self, username: str, values: dict[str, str] | None) -> None:
        if not values:
            return
        if not values["password"] or values["password"] != values["password_again"]:
            self.app.notify("Enter the same non-empty password twice.", severity="error")
            return
        code, output = self.app.backend._command("ecce-dataserver-adduser", "--passwd", username,
                                                input_text=values["password"] + "\n")
        self.app.notify(output or ("Password changed." if code == 0 else "Password change failed."),
                        severity="information" if code == 0 else "error")

    def delete_user(self, username: str, confirmed: bool) -> None:
        if not confirmed:
            return
        code, output = self.app.backend._command("ecce-dataserver-deluser", username, "--yes")
        if code:
            self.app.notify(output or "Account removal failed.", severity="error")
            return
        db = self.app.store.load()
        if username in db["users"]:
            db["users"][username]["groups"] = []
            self.app.backend._sync_group_file_access(db)
        db["users"].pop(username, None)
        self.app.store.save(db)
        try:
            (self.app.store.root / "users" / f"{username}.json").unlink()
        except FileNotFoundError:
            pass
        self.refresh_users()
        self.app.notify(f"Revoked '{username}'. Stored data was kept.")


class GroupsScreen(Screen):
    BINDINGS = [("escape", "app.pop_screen", "Back")]

    def compose(self) -> ComposeResult:
        yield Header()
        with Vertical(id="workspace"):
            yield Static("ACCESS  /  GROUPS", classes="eyebrow")
            with Horizontal(classes="section-tabs"):
                yield Button("User management", id="manage-users-tab")
                yield Button("Groups / user types", variant="primary", id="manage-groups-tab")
            yield Label("Groups and user types", classes="page-title")
            yield Static("Manage memberships, client profiles, and file-access privileges for each group.", classes="subtitle")
            yield DataTable(id="groups-table", cursor_type="row")
            with Horizontal(classes="toolbar"):
                yield Button("Create group", variant="primary", id="create")
                yield Button("View / edit members", id="members")
            with Horizontal(classes="toolbar"):
                yield Button("Assign profile", id="assign")
                yield Button("Edit privileges", id="policy")
                yield Button("Delete group", variant="error", id="delete")
                yield Button("Back", id="back")
        yield Footer()

    def on_mount(self) -> None:
        self.query_one("#groups-table", DataTable).add_columns("Group", "Client profile", "Members", "Member file access")
        _guarded(self, self.refresh_groups)

    def refresh_groups(self) -> None:
        table = self.query_one("#groups-table", DataTable)
        table.clear()
        policies = {"none": "None", "read": "Read", "readwrite": "Read/write"}
        for group in self.app.service.list_groups():
            policy = policies.get(group["fileAccess"], "None")
            table.add_row(group["name"], group["profile"] or "Unassigned",
                          str(group["members"]), policy, key=group["name"])

    def selected_group(self) -> str | None:
        table = self.query_one("#groups-table", DataTable)
        return str(table.get_row_at(table.cursor_row)[0]) if table.row_count else None

    @on(Button.Pressed)
    def action(self, event: Button.Pressed) -> None:
        action = event.button.id
        if action == "back":
            self.app.pop_screen()
        elif action == "manage-users-tab":
            self.app.pop_screen()
            self.app.push_screen(UsersScreen())
        elif action == "create":
            self.app.push_screen(EntryDialog("Create group / user type", [
                ("name", "Group name", "research")]), self.create_group)
        elif action == "assign":
            name = self.selected_group()
            if name:
                profiles = ", ".join(sorted(p.stem for p in self.app.store.profiles_dir.glob("*.json")))
                self.app.push_screen(EntryDialog("Assign a client profile", [
                    ("profile", f"Profile name (available: {profiles or 'none'})", "research-team")]),
                    lambda values: self.assign_profile(name, values))
        elif action == "policy":
            name = self.selected_group()
            if name:
                self.app.push_screen(GroupPolicyDialog(),
                                     lambda policy: self.set_file_access(name, policy))
        elif action == "members":
            name = self.selected_group()
            if name:
                self.app.push_screen(GroupMembersScreen(name))
        elif action == "delete":
            name = self.selected_group()
            if name:
                self.app.push_screen(ConfirmDialog(f"Delete group '{name}'? It must have no members."),
                                     lambda confirmed: self.delete_group(name, confirmed))

    def create_group(self, values: dict[str, str] | None) -> None:
        if not values:
            return
        try:
            name = self.app.store.safe_name(values["name"])
            db = self.app.store.load()
            if name in db["groups"]:
                raise ValueError(f"Group '{name}' already exists.")
            db["groups"][name] = {"profile": "", "fileAccess": "none"}
            self.app.store.save(db)
            self.refresh_groups()
            self.app.notify(f"Created group '{name}'.")
        except (ValueError, StoreError) as exc:
            self.app.notify(str(exc), title="Could not create group", severity="error")

    def set_file_access(self, name: str, policy: str | None) -> None:
        if not policy:
            return
        try:
            db = self.app.store.load()
            if name not in db["groups"]:
                raise ValueError(f"No group named '{name}'.")
            db["groups"][name]["fileAccess"] = policy
            self.app.backend._sync_group_file_access(db)
            self.app.store.save(db)
            self.refresh_groups()
            label = {"none": "no group file access", "read": "read access",
                     "readwrite": "read and write access"}[policy]
            self.app.notify(f"Set '{name}' to {label} for members' data folders.")
        except (OSError, ValueError, StoreError) as exc:
            self.app.notify(str(exc), title="Could not update group file access", severity="error")

    def assign_profile(self, name: str, values: dict[str, str] | None) -> None:
        if not values:
            return
        profile = values["profile"].strip()
        try:
            db = self.app.store.load()
            path = self.app.store.profile_path(profile)
            if not path.is_file():
                raise ValueError(f"No profile named '{profile}'.")
            self.app.store.load_profile(profile)
            db["groups"][name]["profile"] = profile
            self.app.store.save(db)
            self.refresh_groups()
            self.app.notify(f"Group '{name}' now uses profile '{profile}'. Resend profiles from the user screen when ready.")
        except (ValueError, OSError, StoreError, ProfileError) as exc:
            self.app.notify(str(exc), title="Could not assign profile", severity="error")

    def delete_group(self, name: str, confirmed: bool) -> None:
        if not confirmed:
            return
        db = self.app.store.load()
        members = [user for user, record in db["users"].items() if name in record.get("groups", [])]
        if members:
            self.app.notify("Remove the group from these users first: " + ", ".join(sorted(members)), severity="warning")
            return
        del db["groups"][name]
        self.app.store.save(db)
        self.refresh_groups()
        self.app.notify(f"Deleted group '{name}'.")


class GroupMembersScreen(Screen):
    BINDINGS = [("escape", "app.pop_screen", "Back")]

    def __init__(self, group_name: str):
        super().__init__()
        self.group_name = group_name

    def compose(self) -> ComposeResult:
        yield Header()
        with Vertical(id="workspace"):
            yield Static("ACCESS  /  GROUPS  /  MEMBERS", classes="eyebrow")
            yield Label(f"Members of {self.group_name}", classes="page-title")
            yield Static("Select an account to add it to or remove it from this group.", classes="subtitle")
            yield DataTable(id="members-table", cursor_type="row")
            with Horizontal(classes="toolbar"):
                yield Button("Add selected user", variant="primary", id="add-member")
                yield Button("Remove selected user", variant="error", id="remove-member")
                yield Button("Back to groups", id="back")
        yield Footer()

    def on_mount(self) -> None:
        self.query_one("#members-table", DataTable).add_columns("Username", "Email", "Membership")
        _guarded(self, self.refresh_members)

    def refresh_members(self) -> None:
        db = self.app.store.load()
        table = self.query_one("#members-table", DataTable)
        table.clear()
        for username in sorted(self.app.backend._server_accounts()):
            record = db["users"].get(username, {})
            assigned = self.group_name in record.get("groups", [])
            table.add_row(username, record.get("email") or "—",
                          "Member" if assigned else "Not a member", key=username)

    def selected_user(self) -> str | None:
        table = self.query_one("#members-table", DataTable)
        return str(table.get_row_at(table.cursor_row)[0]) if table.row_count else None

    @on(Button.Pressed)
    def action(self, event: Button.Pressed) -> None:
        if event.button.id == "back":
            self.app.pop_screen()
        elif event.button.id == "add-member":
            self.update_membership(add=True)
        elif event.button.id == "remove-member":
            self.update_membership(add=False)

    def update_membership(self, *, add: bool) -> None:
        username = self.selected_user()
        if not username:
            self.app.notify("Select a user first.", severity="warning")
            return
        try:
            db = self.app.store.load()
            if self.group_name not in db["groups"]:
                raise ValueError(f"No group named '{self.group_name}'.")
            record = db["users"].setdefault(
                username, {"email": "", "groups": [], "profile": ""})
            memberships = record.setdefault("groups", [])
            if add:
                if self.group_name in memberships:
                    self.app.notify(f"'{username}' is already a member of '{self.group_name}'.", severity="warning")
                    return
                memberships.append(self.group_name)
            else:
                if self.group_name not in memberships:
                    self.app.notify(f"'{username}' is not a member of '{self.group_name}'.", severity="warning")
                    return
                memberships.remove(self.group_name)
            self.app.backend._sync_group_file_access(db)
            self.app.store.save(db)
            self.refresh_members()
            self.app.notify(f"Updated '{username}' in group '{self.group_name}'.")
        except (OSError, ValueError, StoreError) as exc:
            self.app.notify(str(exc), title="Could not update group members", severity="error")


class ServerAdminApp(App):
    TITLE = "ECCE Server Admin"
    SUB_TITLE = "Data server and client configuration"
    CSS = """
    Screen { background: #101a2a; color: #e7edf7; }
    Header { background: #13243a; color: #e7edf7; }
    Footer { background: #13243a; }
    #home, #workspace { width: 100%; height: 1fr; padding: 2 4; }
    #home { align-horizontal: center; }
    .eyebrow { color: #63d4c6; text-style: bold; margin-bottom: 1; }
    .hero { color: #f1f5fb; text-style: bold; text-align: center; width: 100%; height: auto; margin: 0 0 1 0; }
    .page-title { color: #f1f5fb; text-style: bold; height: auto; margin-bottom: 1; }
    .subtitle { color: #a9b7ca; margin-bottom: 2; }
    .home-cards { width: 100%; max-width: 76; height: auto; }
    .home-card { width: 100%; height: auto; min-height: 8; border: round #2d4563; background: #17263b; padding: 1 2; margin: 0 0 1 0; }
    .home-card Button { width: 100%; }
    .card-title { color: #f1f5fb; text-style: bold; margin-bottom: 1; }
    .hint { color: #8293aa; margin-top: 1; }
    .toolbar, .section-tabs { height: auto; margin-top: 1; }
    .toolbar Button, .section-tabs Button { margin-right: 1; }
    .code-row { height: auto; align-vertical: middle; }
    .code-row Checkbox { width: 1fr; }
    #profiles-table, #entries-table { height: 1fr; min-height: 8; border: round #2d4563; }
    .status-panel { border: round #2d4563; background: #17263b; padding: 2; height: auto; min-height: 7; margin: 1 0 2 0; }
    #dialog, #confirm-dialog { width: 76; max-width: 92%; max-height: 90%; border: round #63d4c6; background: #17263b; padding: 1 2; }
    #dialog { height: auto; }
    #form-scroll { height: 1fr; max-height: 34; }
    .dialog-title { color: #f1f5fb; text-style: bold; margin-bottom: 1; }
    .field-label { color: #a9b7ca; margin-top: 1; }
    Input, TextArea { margin-bottom: 1; }
    TextArea { height: 8; }
    .actions { height: auto; align-horizontal: right; margin-top: 1; }
    .actions Button { margin-left: 1; }
    """

    BINDINGS = [("q", "quit", "Quit")]

    def __init__(self) -> None:
        super().__init__()
        self.backend = backend.ServerTUI()
        self.store: Store = self.backend.store
        self.service = AdminService(self.backend.home, self.backend.ecce_home)

    def on_mount(self) -> None:
        self.push_screen(HomeScreen())


def run_textual() -> int:
    try:
        ServerAdminApp().run()
    except (RuntimeError, StoreError) as exc:
        print(f"ecce-server-tui: {exc}", file=sys.stderr)
        return 1
    return 0
