---
type: rule
title: "The per-user data server is deprecated (9.7.1) and removed in 9.9; a central server's account is exempt"
area: services
section: "The two background services (\"the server\")"
paths: ["packaging/dataserver/ecce-dataserver-start", "src/apps/gateway/GatewayApp.C", "src/util/genutil/ServerList.C", "help/src/per-user-data-server.md", "tests/dataserver/deprecation_notice_test.py", "tests/apps/isolate.py", "packaging/dataserver/ecce-dataserver-notice", "src/apps/firststart/ecce-first-start.C", "tests/packaging/install_matrix.py"]
issues: [1455, 1460, 1465]
---
`ecce-dataserver-notice LISTEN TLS` (run by `ecce-dataserver-start` after
the apache/mod_dav checks, before the "already running" exit) warns on stderr
at every start and, once, publishes `~/.ECCE/dataserver-notice` (claimed by
a noclobber `dataserver-notice-shown`, written to a temp file and renamed, so
concurrent starts write one whole notice). It never blocks. Exempt, as not a
per-user server (#1465): `~/.ECCE/mosquitto.server`, an 8.x
`~/.ECCE/activemq/server` (carried to mosquitto.server only later, by
ecce-gateway-start), a non-loopback listen setting, TLS, and any install with
`siteconfig/SharedBroker`. Do not key it on `ECCE_REMOTE_SERVER` alone.

`GatewayApp::OnInit` shows the notice after `notifyReady()` and before the
splash and the Organizer request (shown later, the splash covered it and an
Organizer closed meanwhile left the hidden Gateway hanging in the dialog:
`checkSessionEnd` waits while any window is up). It skips it in a `-remote`
or local-data session and on a central server's account, and claims the file
by `rename` to `<name>.<pid>` before reading.

The notice is a modal dialog in the Gateway's OnInit, so a test whose
isolated home has a per-user data server would hang on it:
`isolate.apply` sets `ECCE_NO_DATASERVER_NOTICE=1` (log line kept, no
notice); `install_matrix.py` pre-creates the shown marker. A new harness that starts a gateway outside `isolate` needs it too.

Migration (help page) relies on `ServerList::check` accepting plain
`http://` to a loopback host, so `http://localhost:8096` can be added as an
ECCE server tree in a local or `-remote` session and copied out with
TreeCopy. Only `localhost`/`127.0.0.1` with an optional numeric port, no
user part: EcceURL and CIPCcsock cannot do a bracketed IPv6 host.
`ecce-first-start --test-server http://localhost:PORT` probes plain http. Hand-copying `htdocs` loses the mod_dav properties.
