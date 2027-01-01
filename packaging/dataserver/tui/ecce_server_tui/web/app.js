const $ = (id) => document.getElementById(id);

// Read the token once and take it out of the address bar, history and
// session restore; reloading the page therefore needs the printed link again.
const TOKEN = window.location.hash.slice(1);
if (TOKEN) window.history.replaceState(null, "", window.location.pathname + window.location.search);

function dashboardToken() {
  if (!TOKEN) throw new Error("Open the dashboard link printed by ecce-server-web (the page forgets it when reloaded).");
  return TOKEN;
}

function cell(row, value) {
  const td = document.createElement("td");
  td.textContent = value === null || value === undefined || value === "" ? "—" : String(value);
  row.append(td);
}

function renderRows(target, items, columns, emptyText) {
  const body = $(target);
  body.replaceChildren();
  if (!items.length) {
    const row = document.createElement("tr");
    const td = document.createElement("td");
    td.colSpan = columns.length;
    td.className = "empty";
    td.textContent = emptyText;
    row.append(td);
    body.append(row);
    return;
  }
  for (const item of items) {
    const row = document.createElement("tr");
    for (const key of columns) {
      const value = Array.isArray(item[key]) ? item[key].join(", ") : item[key];
      cell(row, value);
    }
    body.append(row);
  }
}

function fillSelect(select, items, { emptyLabel = null, selected = [], multiple = false } = {}) {
  select.multiple = multiple;
  const options = [];
  if (emptyLabel !== null && !multiple) {
    const empty = document.createElement("option");
    empty.value = "";
    empty.textContent = emptyLabel;
    options.push(empty);
  }
  for (const item of items) {
    const option = document.createElement("option");
    option.value = typeof item === "string" ? item : item.name;
    option.textContent = option.value;
    option.selected = selected.includes(option.value);
    options.push(option);
  }
  select.replaceChildren(...options);
  if (!multiple && selected.length) select.value = selected[0];
}

function fillGroupChecks(container, groups, selected = []) {
  container.replaceChildren();
  if (!groups.length) {
    const empty = document.createElement("span");
    empty.className = "muted";
    empty.textContent = "No groups configured";
    container.append(empty);
    return;
  }
  for (const group of groups) {
    const label = document.createElement("label");
    const checkbox = document.createElement("input");
    checkbox.type = "checkbox";
    checkbox.name = "groups";
    checkbox.value = group.name;
    checkbox.checked = selected.includes(group.name);
    label.append(checkbox, document.createTextNode(group.name));
    container.append(label);
  }
}

// One request path for every API call: the server answers errors as JSON
// {"error": ...}; anything else (a proxy page, a dropped connection) is
// reported by its HTTP status instead of as a JSON parse error.
async function request(path, options = {}) {
  const token = dashboardToken();
  const headers = { Authorization: `Bearer ${token}` };
  const init = { cache: "no-store", headers };
  if (options.body !== undefined) {
    init.method = "POST";
    headers["Content-Type"] = "application/json";
    init.body = JSON.stringify(options.body);
    const maxBytes = path === "/api/users/bulk" ? 300 * 1024 : 32768;
    if (new TextEncoder().encode(init.body).length > maxBytes) {
      throw new Error(path === "/api/users/bulk"
        ? "The pasted CSV exceeds the 256 KiB import limit."
        : "This change is larger than the dashboard accepts (32 KiB).");
    }
  }
  let response;
  try {
    response = await fetch(path, init);
  } catch (error) {
    throw new Error("The dashboard server is not answering; is ecce-server-web still running?");
  }
  const text = await response.text();
  let body = null;
  try { body = text ? JSON.parse(text) : null; } catch (error) { body = null; }
  if (!response.ok) {
    const message = body && typeof body.error === "string" && body.error
      ? body.error : `${response.status} ${response.statusText}`.trim();
    throw new Error(response.status === 401 ? `${message} (the page forgets it when reloaded)` : message);
  }
  if (body === null) throw new Error(`${path}: the server sent no readable answer.`);
  return body;
}

const get = (path) => request(path);
const post = (path, values) => request(path, { body: values });
const createUser = (values) => post("/api/users", values);
const updateUser = (username, values) => post(`/api/users/${encodeURIComponent(username)}`, values);
const emailUserSetup = (username, values) => post(`/api/users/${encodeURIComponent(username)}/deliver`, values);
const saveGroup = (values, existingName = "") =>
  post(existingName ? `/api/groups/${encodeURIComponent(existingName)}` : "/api/groups", values);
const getComputeResource = (itemId) => get(`/api/catalog/compute-resources/${encodeURIComponent(itemId)}`);
function resourceCodeList() { return JSON.parse($("resource-form").elements.codes.value || "[]"); }
function setResourceCodeList(codes) {
  $("resource-form").elements.codes.value = JSON.stringify(codes, null, 2);
  const select = $("resource-code-choice");
  const selected = select.value;
  const names = [...new Set([...(window._ecceJobCodes || []), ...codes.map((code) => code.name)])]
    .sort((a, b) => a.localeCompare(b, undefined, { sensitivity: "base" }));
  select.replaceChildren(...names.map((name) => {
    const option = document.createElement("option"); option.value = name; option.textContent = name; return option;
  }));
  if (names.includes(selected)) select.value = selected;
  loadResourceCodeFields();
}
function loadResourceCodeFields() {
  const code = resourceCodeList().find((item) => item.name === $("resource-code-choice").value) || {};
  $("resource-code-program").value = code.program || "";
  $("resource-code-modules").value = (code.modules || []).join(" ");
  $("resource-code-setup").value = code.setup || "";
  $("resource-code-command").value = code.command || "";
  $("resource-code-environment").value = code.environment || "";
}
function resourceQueueList() { return JSON.parse($("resource-form").elements.queues.value || "[]"); }
function setResourceQueueList(queues) {
  $("resource-form").elements.queues.value = JSON.stringify(queues, null, 2);
  const select = $("resource-queue-choice");
  const selected = select.value;
  select.replaceChildren(...queues.map((queue) => {
    const option = document.createElement("option"); option.value = queue.name; option.textContent = queue.name; return option;
  }));
  if (queues.some((queue) => queue.name === selected)) select.value = selected;
  loadResourceQueueFields();
}
function loadResourceQueueFields() {
  const queue = resourceQueueList().find((item) => item.name === $("resource-queue-choice").value) || {};
  const fields = {
    "resource-queue-name": "name", "resource-queue-min-processors": "minProcessors",
    "resource-queue-max-processors": "maxProcessors", "resource-queue-default-processors": "defProcessors",
    "resource-queue-max-cpu": "maxCPU", "resource-queue-default-run": "defRun",
    "resource-queue-max-memory": "maxMemory", "resource-queue-default-memory": "defMemory",
    "resource-queue-min-scratch": "minScratch", "resource-queue-default-scratch": "defScratch",
    "resource-queue-memory-units": "memUnits", "resource-queue-max-gpus": "maxGpus",
    "resource-queue-gpu-types": "gpuTypes", "resource-queue-request-lines": "requestLines",
    "resource-queue-gpu-request": "gpuRequest",
  };
  for (const [id, key] of Object.entries(fields)) $(id).value = queue[key] ?? (id.includes("number") || id.includes("processors") || id.includes("cpu") || id.includes("memory") || id.includes("scratch") ? 0 : "");
}
const saveComputeResource = (values, itemId = "") => post(itemId
  ? `/api/catalog/compute-resources/${encodeURIComponent(itemId)}`
  : "/api/catalog/compute-resources", values);
const getDataServer = (itemId) => get(`/api/catalog/data-servers/${encodeURIComponent(itemId)}`);
const saveDataServer = (values, itemId = "") => post(itemId
  ? `/api/catalog/data-servers/${encodeURIComponent(itemId)}`
  : "/api/catalog/data-servers", values);

async function load() {
  $("error").textContent = "";
  $("notice").textContent = "";
  $("refresh").disabled = true;
  try {
    const [status, users, groups, profiles, dataServers, resources, jobCodes] = await Promise.all([
      get("/api/status"), get("/api/users"), get("/api/groups"), get("/api/profiles"),
      get("/api/catalog/data-servers"), get("/api/catalog/compute-resources"),
      get("/api/job-creation-codes"),
    ]);
    $("state").textContent = !status.ok ? "Status unavailable" : status.running ? "Running" : "Not running";
    $("listen").textContent = status.ok && status.listening.length ? `Listening: ${status.listening.join(" · ")}` : status.message;
    $("tls").textContent = status.tlsEnabled ? "TLS enabled" : "TLS disabled";
    $("tls").className = `badge ${status.tlsEnabled ? "on" : "off"}`;
    $("user-count").textContent = users.length;
    $("group-count").textContent = groups.length;
    $("profile-count").textContent = profiles.length;
    window._ecceGroups = groups;
    window._ecceUsers = users;
    window._ecceProfiles = profiles;
    window._ecceCatalog = { dataServers, computeResources: resources };
    window._ecceJobCodes = jobCodes;
    $("existing-usernames").replaceChildren(...users.map((user) => {
      const option = document.createElement("option");
      option.value = user.username;
      return option;
    }));
    fillGroupChecks($("new-user-groups"), groups);
    fillSelect($("new-user-profile"), profiles, { emptyLabel: "No direct profile" });
    fillSelect($("assign-user-choice"), users.map((user) => user.username));
    fillGroupChecks($("assign-user-groups"), groups);
    fillSelect($("assign-user-profile"), profiles, { emptyLabel: "Use group profiles" });
    fillSelect($("group-profile"), profiles, { emptyLabel: "No group profile" });
    renderRows("users", users, ["username", "email", "groups", "profile"], "No data-server users");
    renderRows("groups", groups, ["name", "profile", "members", "fileAccess"], "No groups configured");
    renderRows("profiles", profiles.map((profile) => (profile.error
      ? { ...profile, name: `${profile.name} — cannot be read: ${profile.error}`,
          dataServers: "", computeResources: "", codes: "" }
      : profile)), ["name", "dataServers", "computeResources", "codes"], "No client profiles");
    const profileChoice = $("profile-choice");
    const previousProfile = profileChoice.value;
    profileChoice.replaceChildren(...profiles.map((profile) => {
      const option = document.createElement("option");
      option.value = profile.name;
      option.textContent = profile.name;
      return option;
    }));
    if (profiles.some((profile) => profile.name === previousProfile)) profileChoice.value = previousProfile;
    refreshProfileControls().catch((error) => { $("profile-detail").textContent = error.message; });
    const renderCatalog = (target, entries) => {
      const list = $(target);
      list.replaceChildren();
      if (!entries.length) {
        const item = document.createElement("li");
        item.className = "empty";
        item.textContent = "None configured";
        list.append(item);
        return;
      }
      for (const entry of entries) {
        const item = document.createElement("li");
        const name = document.createElement("strong");
        name.textContent = entry.name;
        const detail = document.createElement("span");
        detail.textContent = `${entry.address} · ${entry.details}`;
        item.append(name, detail);
        list.append(item);
      }
    };
    renderCatalog("data-servers", dataServers);
    renderCatalog("compute-resources", resources);
    const serverChoice = $("server-choice");
    serverChoice.replaceChildren(...dataServers.map((server) => {
      const option = document.createElement("option");
      option.value = server.id;
      option.textContent = `${server.name} — ${server.address}`;
      return option;
    }));
    $("open-edit-server").disabled = dataServers.length === 0;
    const resourceChoice = $("resource-choice");
    resourceChoice.replaceChildren(...resources.map((resource) => {
      const option = document.createElement("option");
      option.value = resource.id;
      option.textContent = `${resource.name} — ${resource.address}`;
      return option;
    }));
    $("open-edit-resource").disabled = resources.length === 0;
  } catch (error) {
    $("error").textContent = `Could not load dashboard data: ${error.message}`;
  } finally {
    $("refresh").disabled = false;
  }
}

async function refreshProfileControls() {
  const name = $("profile-choice").value;
  const section = $("profile-section").value;
  const items = (window._ecceCatalog || {})[section] || [];
  const itemChoice = $("profile-item");
  const previousItem = itemChoice.value;
  const renderItems = (attachedIds = new Set()) => {
    itemChoice.replaceChildren(...items.map((item) => {
    const option = document.createElement("option");
    option.value = item.id;
    option.textContent = `${attachedIds.has(item.id) ? "✓ " : ""}${item.name}`;
    return option;
    }));
    if (items.some((item) => item.id === previousItem)) itemChoice.value = previousItem;
  };
  $("attach-profile-item").disabled = !name || !items.length;
  $("detach-profile-item").disabled = !name || !items.length;
  if (!name) {
    renderItems();
    $("profile-detail").textContent = "Create a profile to attach catalog entries.";
    $("profile-codes").replaceChildren();
    return;
  }
  const profile = await get(`/api/profiles/${encodeURIComponent(name)}`);
  const attachedIds = new Set((profile.attached[section] || []).map((item) => item.id));
  renderItems(attachedIds);
  const codeList = $("profile-codes");
  codeList.replaceChildren();
  const codes = [...new Set([...(window._ecceJobCodes || []), ...profile.codes])]
    .sort((left, right) => left.localeCompare(right, undefined, { sensitivity: "base" }));
  for (const code of codes) {
    const label = document.createElement("label");
    const checkbox = document.createElement("input");
    checkbox.type = "checkbox";
    checkbox.value = code;
    checkbox.checked = profile.codes.includes(code);
    label.append(checkbox, document.createTextNode(code));
    codeList.append(label);
  }
  const attached = profile.attached[section].map((item) => item.name);
  $("profile-detail").textContent = `Attached ${section === "dataServers" ? "data servers" : "compute resources"}: ${attached.join(", ") || "none"}. Profile also has ${profile.dataServers.length} data-server entries, ${profile.computeResources.length} compute-resource entries, and ${profile.codes.length} job creation codes.`;
}

$("refresh").addEventListener("click", load);
$("profile-choice").addEventListener("change", () => refreshProfileControls().catch((error) => { $("profile-detail").textContent = error.message; }));
$("profile-section").addEventListener("change", () => refreshProfileControls().catch((error) => { $("profile-detail").textContent = error.message; }));
$("open-add-profile").addEventListener("click", async () => {
  const name = window.prompt("New profile name (letters, numbers, period, underscore, hyphen):");
  if (!name) return;
  try { await post("/api/profiles", { name }); await load(); $("profile-choice").value = name; await refreshProfileControls(); $("notice").textContent = `Created profile ${name}.`; }
  catch (error) { $("error").textContent = error.message; }
});
$("attach-profile-item").addEventListener("click", async () => {
  try { await post(`/api/profiles/${encodeURIComponent($("profile-choice").value)}/catalog`, { section: $("profile-section").value, itemId: $("profile-item").value, attached: true }); await refreshProfileControls(); await load(); $("notice").textContent = "Catalog entry attached to profile."; }
  catch (error) { $("error").textContent = error.message; }
});
$("detach-profile-item").addEventListener("click", async () => {
  try { await post(`/api/profiles/${encodeURIComponent($("profile-choice").value)}/catalog`, { section: $("profile-section").value, itemId: $("profile-item").value, attached: false }); await refreshProfileControls(); await load(); $("notice").textContent = "Catalog entry removed from profile."; }
  catch (error) { $("error").textContent = error.message; }
});
$("save-profile-codes").addEventListener("click", async () => {
  const name = $("profile-choice").value;
  if (!name) return;
  const codes = [...$("profile-codes").querySelectorAll("input:checked")].map((input) => input.value);
  try { await post(`/api/profiles/${encodeURIComponent(name)}/codes`, { codes }); await load(); $("profile-choice").value = name; await refreshProfileControls(); $("notice").textContent = "Job creation codes saved to profile."; }
  catch (error) { $("error").textContent = error.message; }
});
const userDialog = $("add-user-dialog");
const bulkUsersDialog = $("bulk-users-dialog");
const assignDialog = $("assign-user-dialog");
const sendSetupDialog = $("send-setup-dialog");
const mailerHelpDialog = $("mailer-help-dialog");
const groupDialog = $("group-dialog");
const resourceDialog = $("resource-dialog");
const serverDialog = $("server-dialog");
$("open-add-user").addEventListener("click", () => userDialog.showModal());
$("open-bulk-users").addEventListener("click", () => {
  const form = $("bulk-users-form");
  form.reset();
  fillGroupChecks($("bulk-user-groups"), window._ecceGroups || [], []);
  fillSelect($("bulk-user-profile"), window._ecceProfiles || [], { emptyLabel: "Use group profiles" });
  $("bulk-users-error").textContent = "";
  bulkUsersDialog.showModal();
});
$("bulk-users-form").addEventListener("submit", async (event) => {
  event.preventDefault();
  const form = event.currentTarget;
  const data = new FormData(form);
  const button = $("submit-bulk-users");
  const groups = [...form.querySelectorAll('#bulk-user-groups input[name="groups"]:checked')]
    .map((input) => input.value);
  $("bulk-users-error").textContent = "";
  button.disabled = true;
  try {
    const result = await post("/api/users/bulk", {
      csv: String(data.get("csv") || ""),
      groups,
      profile: String(data.get("profile") || ""),
      clientLocation: String(data.get("clientLocation") || "remote"),
      sendEmail: form.elements.sendEmail.checked,
      allowNoPassword: form.elements.allowNoPassword.checked,
    });
    await load();
    bulkUsersDialog.close();
    const failures = result.failed || [];
    let delivered = [];
    let cancelled = "";
    if (form.elements.sendEmail.checked && result.emailRecipients && result.emailRecipients.length) {
      const names = result.emailRecipients.map((item) => `${item.username} <${item.email}>`).join(", ");
      const confirmed = window.confirm(
        `Created ${result.created.length} account(s). Send the login and client configuration email to ${names}?`);
      if (confirmed) {
        const delivery = await post(`/api/users/bulk/${encodeURIComponent(result.emailBatchId)}/deliver`, {});
        delivered = delivery.results || [];
        if (delivered.some((item) => item.status.includes("No sendmail-compatible mailer is configured."))) {
          mailerHelpDialog.showModal();
        }
      } else {
        await post(`/api/users/bulk/${encodeURIComponent(result.emailBatchId)}/cancel`, {});
        cancelled = "No email was sent. The accounts exist; a password the import generated is lost, so set it with Email login + configuration.";
      }
    }
    const sentCount = delivered.filter((item) => item.status === "sent").length;
    const deliveryErrors = delivered.filter((item) => item.status !== "sent")
      .map((item) => `${item.username}: ${item.status}`);
    const summary = `${result.created.length} user(s) created; ${sentCount} email(s) sent.`;
    $("notice").textContent = [summary, cancelled, ...failures, ...deliveryErrors].filter(Boolean).join(" ");
  } catch (error) {
    if (error.message === "No sendmail-compatible mailer is configured.") mailerHelpDialog.showModal();
    if (bulkUsersDialog.open) $("bulk-users-error").textContent = error.message;
    else $("error").textContent = error.message;
  } finally {
    button.disabled = false;
  }
});
$("open-assign-user").addEventListener("click", () => {
  const users = window._ecceUsers || [];
  if (!users.length) { $("error").textContent = "Create a user first."; return; }
  const choice = $("assign-user-choice");
  const updateForm = () => {
    const user = users.find((item) => item.username === choice.value);
    if (!user) return;
    $("assign-user-form").elements.email.value = user.email;
    fillGroupChecks($("assign-user-groups"), window._ecceGroups || [], user.groups);
    fillSelect($("assign-user-profile"), window._ecceProfiles || [], {
      emptyLabel: "Use group profiles", selected: user.profile ? [user.profile] : [],
    });
  };
  choice.onchange = updateForm;
  updateForm();
  $("assign-form-error").textContent = "";
  assignDialog.showModal();
});
$("open-send-setup").addEventListener("click", () => {
  const users = (window._ecceUsers || []).filter((user) => user.email);
  if (!users.length) {
    $("error").textContent = "Add an email address to a user before sending login and configuration.";
    return;
  }
  const choice = $("send-setup-user");
  choice.replaceChildren(...users.map((user) => {
    const option = document.createElement("option");
    option.value = user.username;
    option.textContent = `${user.username} — ${user.email}`;
    return option;
  }));
  $("send-setup-form").reset();
  $("send-setup-error").textContent = "";
  sendSetupDialog.showModal();
});
$("open-add-group").addEventListener("click", () => {
  $("group-dialog-title").textContent = "Add group";
  $("group-form").reset();
  $("group-form").elements.name.readOnly = false;
  fillSelect($("group-profile"), window._ecceProfiles || [], { emptyLabel: "No group profile" });
  $("group-choice-wrap").hidden = true;
  $("group-form").dataset.existingName = "";
  $("group-form-error").textContent = "";
  groupDialog.showModal();
});
$("open-edit-group").addEventListener("click", () => {
  const groups = window._ecceGroups || [];
  if (!groups.length) {
    $("error").textContent = "Create a group first.";
    return;
  }
  $("group-dialog-title").textContent = "Edit group";
  const form = $("group-form");
  const choice = $("group-choice");
  choice.replaceChildren(...groups.map((group) => {
    const option = document.createElement("option");
    option.value = group.name;
    option.textContent = group.name;
    return option;
  }));
  $("group-choice-wrap").hidden = false;
  form.elements.name.readOnly = true;
  const updateForm = () => {
    const group = groups.find((item) => item.name === choice.value);
    if (!group) return;
    form.elements.name.value = group.name;
    fillSelect($("group-profile"), window._ecceProfiles || [], {
      emptyLabel: "No group profile", selected: group.profile ? [group.profile] : [],
    });
    form.elements.fileAccess.value = group.fileAccess;
    form.dataset.existingName = group.name;
  };
  choice.onchange = updateForm;
  updateForm();
  $("group-form-error").textContent = "";
  groupDialog.showModal();
});
for (const id of ["close-add-user", "cancel-add-user"]) {
  $(id).addEventListener("click", () => userDialog.close());
}
for (const id of ["close-bulk-users", "cancel-bulk-users"]) {
  $(id).addEventListener("click", () => bulkUsersDialog.close());
}
for (const id of ["close-assign-user", "cancel-assign-user"]) {
  $(id).addEventListener("click", () => assignDialog.close());
}
for (const id of ["close-send-setup", "cancel-send-setup"]) {
  $(id).addEventListener("click", () => sendSetupDialog.close());
}
for (const id of ["close-mailer-help", "done-mailer-help"]) {
  $(id).addEventListener("click", () => mailerHelpDialog.close());
}
for (const id of ["close-group", "cancel-group"]) {
  $(id).addEventListener("click", () => groupDialog.close());
}
for (const id of ["close-resource", "cancel-resource"]) {
  $(id).addEventListener("click", () => resourceDialog.close());
}
for (const id of ["close-server", "cancel-server"]) {
  $(id).addEventListener("click", () => serverDialog.close());
}
$("add-user-form").addEventListener("submit", async (event) => {
  event.preventDefault();
  const form = event.currentTarget;
  const data = new FormData(form);
  const button = $("submit-add-user");
  $("user-form-error").textContent = "";
  if (data.get("password") !== data.get("passwordAgain")) {
    $("user-form-error").textContent = "Passwords do not match.";
    return;
  }
  button.disabled = true;
  try {
    const values = Object.fromEntries(data.entries());
    values.groups = [...form.querySelectorAll('input[name="groups"]:checked')].map((input) => input.value);
    const result = await createUser(values);
    form.reset();
    userDialog.close();
    await load();
    $("notice").textContent = `Created user ${result.username} with the selected groups and profile.`;
  } catch (error) {
    $("user-form-error").textContent = error.message;
  } finally {
    button.disabled = false;
  }
});
$("assign-user-form").addEventListener("submit", async (event) => {
  event.preventDefault();
  const form = event.currentTarget;
  const data = new FormData(form);
  const button = $("submit-assign-user");
  $("assign-form-error").textContent = "";
  button.disabled = true;
  try {
    const username = String(data.get("username") || "");
    const groups = [...form.querySelectorAll('input[name="groups"]:checked')].map((input) => input.value);
    const result = await updateUser(username, {
      email: String(data.get("email") || ""),
      groups,
      profile: String(data.get("profile") || ""),
    });
    assignDialog.close();
    await load();
    $("notice").textContent = `Updated access for ${result.username}. Use Email login + configuration to send the resolved client profile.`;
  } catch (error) {
    $("assign-form-error").textContent = error.message;
  } finally {
    button.disabled = false;
  }
});
$("send-setup-form").addEventListener("submit", async (event) => {
  event.preventDefault();
  const form = event.currentTarget;
  const data = new FormData(form);
  const button = $("submit-send-setup");
  $("send-setup-error").textContent = "";
  if (data.get("password") !== data.get("passwordAgain")) {
    $("send-setup-error").textContent = "Passwords do not match.";
    return;
  }
  button.disabled = true;
  try {
    const username = String(data.get("username") || "");
    const result = await emailUserSetup(username, {
      password: String(data.get("password") || ""),
      passwordAgain: String(data.get("passwordAgain") || ""),
      clientLocation: String(data.get("clientLocation") || "remote"),
    });
    form.reset();
    sendSetupDialog.close();
    $("notice").textContent = `Updated the password and emailed the login and client configuration to ${result.email}.`;
  } catch (error) {
    if (error.message === "No sendmail-compatible mailer is configured.") {
      form.elements.password.value = "";
      form.elements.passwordAgain.value = "";
      mailerHelpDialog.showModal();
    } else {
      $("send-setup-error").textContent = error.message;
    }
  } finally {
    button.disabled = false;
  }
});
$("group-form").addEventListener("submit", async (event) => {
  event.preventDefault();
  const form = event.currentTarget;
  const data = new FormData(form);
  const button = $("submit-group");
  $("group-form-error").textContent = "";
  button.disabled = true;
  try {
    const existingName = form.dataset.existingName || "";
    const group = await saveGroup({
      name: String(data.get("name") || ""),
      profile: String(data.get("profile") || ""),
      fileAccess: String(data.get("fileAccess") || "none"),
    }, existingName);
    groupDialog.close();
    await load();
    $("notice").textContent = `${existingName ? "Updated" : "Created"} group ${group.name}.`;
  } catch (error) {
    $("group-form-error").textContent = error.message;
  } finally {
    button.disabled = false;
  }
});
$("open-add-resource").addEventListener("click", () => {
  $("resource-form").reset();
  $("resource-form").dataset.itemId = "";
  setResourceCodeList([]);
  setResourceQueueList([]);
  $("resource-dialog-title").textContent = "Add compute resource";
  $("resource-form-error").textContent = "";
  resourceDialog.showModal();
});
$("open-edit-resource").addEventListener("click", async () => {
  const itemId = $("resource-choice").value;
  if (!itemId) return;
  const button = $("open-edit-resource");
  button.disabled = true;
  try {
    const entry = await getComputeResource(itemId);
    const form = $("resource-form");
    form.elements.name.value = entry.name;
    form.elements.host.value = entry.host;
    form.elements.processors.value = entry.processors;
    form.elements.nodes.value = entry.nodes;
    form.elements.queueManager.value = entry.queueManager;
    form.elements.allocationAccounts.checked = Boolean(entry.allocationAccounts);
    form.elements.codes.value = JSON.stringify(entry.codes, null, 2);
    form.elements.queues.value = JSON.stringify(entry.queues, null, 2);
    form.elements.settings.value = JSON.stringify(entry.settings, null, 2);
    setResourceCodeList(entry.codes);
    setResourceQueueList(entry.queues);
    form.dataset.itemId = itemId;
    $("resource-dialog-title").textContent = "Edit compute resource";
    $("resource-form-error").textContent = "";
    resourceDialog.showModal();
  } catch (error) {
    $("error").textContent = error.message;
  } finally {
    button.disabled = false;
  }
});
$("resource-code-choice").addEventListener("change", loadResourceCodeFields);
$("resource-code-save").addEventListener("click", () => {
  const name = $("resource-code-choice").value;
  if (!name) return;
  try {
    const codes = resourceCodeList();
    const code = { name, program: $("resource-code-program").value,
      modules: $("resource-code-modules").value.trim().split(/\s+/).filter(Boolean),
      setup: $("resource-code-setup").value, command: $("resource-code-command").value,
      environment: $("resource-code-environment").value };
    const index = codes.findIndex((item) => item.name === name);
    if (index < 0) codes.push(code); else codes[index] = code;
    setResourceCodeList(codes);
    $("resource-code-choice").value = name;
    loadResourceCodeFields();
  } catch (error) { $("resource-form-error").textContent = error.message; }
});
$("resource-code-remove").addEventListener("click", () => {
  try { setResourceCodeList(resourceCodeList().filter((code) => code.name !== $("resource-code-choice").value)); }
  catch (error) { $("resource-form-error").textContent = error.message; }
});
$("resource-queue-choice").addEventListener("change", loadResourceQueueFields);
$("resource-queue-save").addEventListener("click", () => {
  try {
    const queues = resourceQueueList();
    const fields = { name: $("resource-queue-name").value.trim(),
      minProcessors: Number($("resource-queue-min-processors").value || 0),
      maxProcessors: Number($("resource-queue-max-processors").value || 0),
      defProcessors: Number($("resource-queue-default-processors").value || 0),
      maxCPU: Number($("resource-queue-max-cpu").value || 0),
      defRun: Number($("resource-queue-default-run").value || 0),
      maxMemory: Number($("resource-queue-max-memory").value || 0),
      defMemory: Number($("resource-queue-default-memory").value || 0),
      minScratch: Number($("resource-queue-min-scratch").value || 0),
      defScratch: Number($("resource-queue-default-scratch").value || 0),
      memUnits: $("resource-queue-memory-units").value,
      requestLines: $("resource-queue-request-lines").value };
    // GPU fields only when given: a written maxGpus of 0 zeroes a client's GPUs (#1597).
    if ($("resource-queue-max-gpus").value.trim() !== "") Object.assign(fields, {
      maxGpus: Number($("resource-queue-max-gpus").value),
      gpuTypes: $("resource-queue-gpu-types").value,
      gpuRequest: $("resource-queue-gpu-request").value });
    if (!fields.name) throw new Error("Queue name is required.");
    const index = queues.findIndex((queue) => queue.name === fields.name);
    if (index < 0) queues.push(fields); else queues[index] = fields;
    setResourceQueueList(queues);
    $("resource-queue-choice").value = fields.name;
    loadResourceQueueFields();
  } catch (error) { $("resource-form-error").textContent = error.message; }
});
$("resource-queue-remove").addEventListener("click", () => {
  try { setResourceQueueList(resourceQueueList().filter((queue) => queue.name !== $("resource-queue-choice").value)); }
  catch (error) { $("resource-form-error").textContent = error.message; }
});
$("resource-form").addEventListener("submit", async (event) => {
  event.preventDefault();
  const form = event.currentTarget;
  const data = new FormData(form);
  const button = $("submit-resource");
  $("resource-form-error").textContent = "";
  const parseList = (field) => {
    const value = JSON.parse(String(data.get(field) || "[]"));
    if (!Array.isArray(value)) throw new Error(`${field} must be a JSON list.`);
    return value;
  };
  let codes;
  let queues;
  let settings;
  try {
    codes = parseList("codes");
    queues = parseList("queues");
    settings = parseList("settings");
  } catch (error) {
    $("resource-form-error").textContent = error.message;
    return;
  }
  button.disabled = true;
  try {
    const result = await saveComputeResource({
      name: String(data.get("name") || ""),
      host: String(data.get("host") || ""),
      processors: Number(data.get("processors")),
      nodes: Number(data.get("nodes") || 0),
      allocationAccounts: data.has("allocationAccounts"),
      queueManager: String(data.get("queueManager") || "None"),
      codes, queues, settings,
    }, form.dataset.itemId || "");
    resourceDialog.close();
    await load();
    $("notice").textContent = `Saved compute resource ${result.name}.`;
  } catch (error) {
    $("resource-form-error").textContent = error.message;
  } finally {
    button.disabled = false;
  }
});
$("open-add-server").addEventListener("click", () => {
  $("server-form").reset();
  $("server-form").dataset.itemId = "";
  $("server-dialog-title").textContent = "Add data server";
  $("server-form-error").textContent = "";
  serverDialog.showModal();
});
$("open-edit-server").addEventListener("click", async () => {
  const itemId = $("server-choice").value;
  if (!itemId) return;
  const button = $("open-edit-server");
  button.disabled = true;
  try {
    const entry = await getDataServer(itemId);
    const form = $("server-form");
    form.elements.name.value = entry.name;
    form.elements.url.value = entry.url;
    form.elements.tlsCertificatePem.value = entry.tlsCertificatePem;
    form.dataset.itemId = itemId;
    $("server-dialog-title").textContent = "Edit data server";
    $("server-form-error").textContent = "";
    serverDialog.showModal();
  } catch (error) {
    $("error").textContent = error.message;
  } finally {
    button.disabled = false;
  }
});
$("server-form").addEventListener("submit", async (event) => {
  event.preventDefault();
  const form = event.currentTarget;
  const data = new FormData(form);
  const button = $("submit-server");
  $("server-form-error").textContent = "";
  button.disabled = true;
  try {
    const result = await saveDataServer({
      name: String(data.get("name") || ""),
      url: String(data.get("url") || ""),
      tlsCertificatePem: String(data.get("tlsCertificatePem") || ""),
    }, form.dataset.itemId || "");
    serverDialog.close();
    await load();
    $("notice").textContent = `Saved data server ${result.name}.`;
  } catch (error) {
    $("server-form-error").textContent = error.message;
  } finally {
    button.disabled = false;
  }
});
load();
