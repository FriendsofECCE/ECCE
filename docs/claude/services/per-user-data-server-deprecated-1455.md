---
type: rule
title: "The per-user data server is deprecated (9.7.1) and removed in 9.8; a central server's account is exempt"
area: services
section: "The two background services (\"the server\")"
paths: ["packaging/dataserver/ecce-dataserver-start", "src/apps/gateway/GatewayApp.C", "src/util/genutil/ServerList.C", "help/src/per-user-data-server.md", "tests/dataserver/deprecation_notice_test.py", "tests/apps/isolate.py"]
issues: [1455, 1460]
---
`ecce-dataserver-start` warns on stderr at every start and, once, writes
`~/.ECCE/dataserver-notice` (marker `dataserver-notice-shown`), which
`GatewayApp::OnInit` shows and deletes like the csh2sh notice. It never
blocks the start. The exemption is `~/.ECCE/mosquitto.server` (the
`ecce-remote-setup --server` mark), so a central server and the server
account's own `ecce` are untouched; do not key it on `ECCE_REMOTE_SERVER`,
which the server account's own session does not set.

The notice is a modal dialog in the Gateway's OnInit, so a test whose
isolated home has a per-user data server would hang on it:
`isolate.apply` sets `ECCE_NO_DATASERVER_NOTICE=1` (log line kept, no
notice). A new harness that starts a gateway outside `isolate` needs it too.

Migration (help page) relies on `ServerList::check` accepting plain
`http://` to a loopback host, so `http://localhost:8096` can be added as an
ECCE server tree in a local or `-remote` session and copied out with
TreeCopy. Hand-copying `htdocs` loses the mod_dav properties.
