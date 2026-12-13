---
type: pitfall
title: "Client shell scripts run under macOS bash 3.2: an empty array is unbound under set -u"
area: services
paths: ["packaging/dataserver/ecce-remote-setup", "packaging/gateway/ecce-gateway-start"]
issues: [1385]
---
ECCE.app's scripts run with `/bin/bash`, which on macOS is bash 3.2. There,
`"${arr[@]}"` of an empty array aborts a `set -u` script with
"arr[@]: unbound variable" (bash 4.4 and later expand it to nothing). Linux CI
never sees this. `ecce-remote-setup` died this way on every plain-HTTP setup and
every `--system-ca` setup on macOS (its `CURL_TLS` is empty unless a pin exists).
In any script that can run on a client, write `${arr[@]+"${arr[@]}"}`, and
try it with `/bin/bash` on the Mac test bed.

The same script's broker trust: macOS keeps its CA list in `/etc/ssl/cert.pem`,
and its `/etc/ssl/certs` exists but is empty, so `capath=/etc/ssl/certs` trusts
nothing. `ecce-gateway-start` writes `cafile=/etc/ssl/cert.pem` on Darwin.
