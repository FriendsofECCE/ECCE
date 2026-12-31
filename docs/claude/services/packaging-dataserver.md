---
type: map
title: "`packaging/dataserver/`"
area: services
section: "The two background services (\"the server\")"
paths: ["httpd.conf.ecce", "packaging/dataserver/"]
issues: []
---
**`packaging/dataserver/`** — per-user Apache 2.4 + `mod_dav` (config:
`httpd.conf.ecce`), the WebDAV "ECCE Server" — structure library,
basis-set library and saved calculation data, served from here, port 8096.
Help is not: each client opens its own install's pages (see
`help-is-served-from-the-clients-own-install.md`); the vendored Perl help CGIs
are gone.

The package also installs `ecce-change-password` under `$ECCE_HOME/server/cgi-bin`
and copies it into each server owner's `~/.ECCE/dataserver/cgi-bin`. Apache
exposes it only when TLS is configured, requires Basic authentication against
that data server's `users` file, and
the handler runs `ecce-dataserver-adduser --passwd REMOTE_USER` with the new
password on stdin. The old password is checked by Apache before the CGI runs.
`ecce-dataserver-start` refreshes this package-managed CGI on each invocation
so server package upgrades reach existing data-server directories.

The data-server TUI stores group membership and `fileAccess` policy in
`~/.ECCE/dataserver/admin/accounts.json`. For Apache WebDAV authorization it
generates `~/.ECCE/dataserver/groups` (outside `htdocs`) as an AuthGroupFile,
with separate generated read and write groups for each TUI group. Managed
user `.htaccess` files use `Require group` for those grants and retain
`Require user` entries for direct shares. The server startup script creates
the group file with private permissions if it does not exist; the TUI replaces
it atomically when membership or policy changes.
