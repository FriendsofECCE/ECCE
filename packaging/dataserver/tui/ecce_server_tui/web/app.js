const $ = (id) => document.getElementById(id);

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

async function get(path) {
  const token = window.location.hash.slice(1);
  if (!token) throw new Error("Open the dashboard link printed by ecce-server-web.");
  const response = await fetch(path, {
    cache: "no-store",
    headers: { Authorization: `Bearer ${token}` },
  });
  if (!response.ok) throw new Error(`${path}: HTTP ${response.status}`);
  return response.json();
}

async function post(path, values) {
  const token = window.location.hash.slice(1);
  if (!token) throw new Error("Open the dashboard link printed by ecce-server-web.");
  const response = await fetch(path, { method: "POST", cache: "no-store",
    headers: { Authorization: `Bearer ${token}`, "Content-Type": "application/json" },
    body: JSON.stringify(values) });
  const body = await response.json();
  if (!response.ok) throw new Error(body.error || `HTTP ${response.status}`);
  return body;
}

async function createUser(values) {
  const token = window.location.hash.slice(1);
  if (!token) throw new Error("Open the dashboard link printed by ecce-server-web.");
  const response = await fetch("/api/users", {
    method: "POST",
    cache: "no-store",
    headers: { Authorization: `Bearer ${token}`, "Content-Type": "application/json" },
    body: JSON.stringify(values),
  });
  const body = await response.json();
  if (!response.ok) throw new Error(body.error || `HTTP ${response.status}`);
  return body;
}

async function updateUser(username, values) {
  const token = window.location.hash.slice(1);
  if (!token) throw new Error("Open the dashboard link printed by ecce-server-web.");
  const response = await fetch(`/api/users/${encodeURIComponent(username)}`, {
    method: "POST",
    cache: "no-store",
    headers: { Authorization: `Bearer ${token}`, "Content-Type": "application/json" },
    body: JSON.stringify(values),
  });
  const body = await response.json();
  if (!response.ok) throw new Error(body.error || `HTTP ${response.status}`);
  return body;
}

async function saveGroup(values, existingName = "") {
  const token = window.location.hash.slice(1);
  if (!token) throw new Error("Open the dashboard link printed by ecce-server-web.");
  const path = existingName ? `/api/groups/${encodeURIComponent(existingName)}` : "/api/groups";
  const response = await fetch(path, {
    method: "POST",
    cache: "no-store",
    headers: { Authorization: `Bearer ${token}`, "Content-Type": "application/json" },
    body: JSON.stringify(values),
  });
  const body = await response.json();
  if (!response.ok) throw new Error(body.error || `HTTP ${response.status}`);
  return body;
}

async function getComputeResource(itemId) {
  return get(`/api/catalog/compute-resources/${encodeURIComponent(itemId)}`);
}

async function saveComputeResource(values, itemId = "") {
  const token = window.location.hash.slice(1);
  if (!token) throw new Error("Open the dashboard link printed by ecce-server-web.");
  const path = itemId
    ? `/api/catalog/compute-resources/${encodeURIComponent(itemId)}`
    : "/api/catalog/compute-resources";
  const response = await fetch(path, {
    method: "POST",
    cache: "no-store",
    headers: { Authorization: `Bearer ${token}`, "Content-Type": "application/json" },
    body: JSON.stringify(values),
  });
  const body = await response.json();
  if (!response.ok) throw new Error(body.error || `HTTP ${response.status}`);
  return body;
}

async function getDataServer(itemId) {
  return get(`/api/catalog/data-servers/${encodeURIComponent(itemId)}`);
}

async function saveDataServer(values, itemId = "") {
  const token = window.location.hash.slice(1);
  if (!token) throw new Error("Open the dashboard link printed by ecce-server-web.");
  const path = itemId
    ? `/api/catalog/data-servers/${encodeURIComponent(itemId)}`
    : "/api/catalog/data-servers";
  const response = await fetch(path, {
    method: "POST",
    cache: "no-store",
    headers: { Authorization: `Bearer ${token}`, "Content-Type": "application/json" },
    body: JSON.stringify(values),
  });
  const body = await response.json();
  if (!response.ok) throw new Error(body.error || `HTTP ${response.status}`);
  return body;
}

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
    $("state").textContent = status.running ? "Running" : "Not running";
    $("listen").textContent = status.listening.length ? `Listening: ${status.listening.join(" · ")}` : status.message;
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
    renderRows("profiles", profiles, ["name", "dataServers", "computeResources", "codes"], "No client profiles");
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
  itemChoice.replaceChildren(...items.map((item) => {
    const option = document.createElement("option");
    option.value = item.id;
    option.textContent = item.name;
    return option;
  }));
  $("attach-profile-item").disabled = !name || !items.length;
  $("detach-profile-item").disabled = !name || !items.length;
  if (!name) { $("profile-detail").textContent = "Create a profile to attach catalog entries."; $("profile-codes").replaceChildren(); return; }
  const profile = await get(`/api/profiles/${encodeURIComponent(name)}`);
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
const assignDialog = $("assign-user-dialog");
const groupDialog = $("group-dialog");
const resourceDialog = $("resource-dialog");
const serverDialog = $("server-dialog");
$("open-add-user").addEventListener("click", () => userDialog.showModal());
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
for (const id of ["close-assign-user", "cancel-assign-user"]) {
  $(id).addEventListener("click", () => assignDialog.close());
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
    $("notice").textContent = `Updated access for ${result.username}. Use the TUI to email a client profile.`;
  } catch (error) {
    $("assign-form-error").textContent = error.message;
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
    form.elements.vendor.value = entry.vendor;
    form.elements.model.value = entry.model;
    form.elements.processor.value = entry.processor;
    form.elements.processors.value = entry.processors;
    form.elements.nodes.value = entry.nodes;
    form.elements.queueManager.value = entry.queueManager;
    form.elements.allocationAccounts.checked = Boolean(entry.allocationAccounts);
    form.elements.codes.value = JSON.stringify(entry.codes, null, 2);
    form.elements.queues.value = JSON.stringify(entry.queues, null, 2);
    form.elements.settings.value = JSON.stringify(entry.settings, null, 2);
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
      vendor: String(data.get("vendor") || ""),
      model: String(data.get("model") || ""),
      processor: String(data.get("processor") || ""),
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
