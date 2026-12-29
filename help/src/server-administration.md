# Server administration

`ecce-server-tui` is part of the ECCE server package. Run
`ecce-server-tui` in a terminal as the account that owns the data server.
The Textual interface offers server control, users, groups and client
configuration profiles. A numbered menu is available when Textual is absent.

## Server and TLS

Use server control to view status, start or stop the data server. Choosing
**Generate TLS certificate** creates the certificate and key, enables TLS for
the data server and broker, and restarts a running data server. Replacing an
existing pair requires confirmation. To use an existing pair, choose **Load
certificate/key and enable TLS**. Share only the public certificate with
clients. In Preferences > Data, clients can pin that certificate to the
server's HTTPS address; otherwise normal system trust and host checks apply.

`ecce-dataserver-cert-generate [--force]` creates a self-signed certificate and
key in the server account's `.ECCE/tls`. Existing files are kept unless you
supply `--force`. When run directly, this command only generates the pair;
enable TLS with `ecce-remote-setup --server --tls`.

For a browser-based overview and user management, run `ecce-server-web` as the
data server owner and open the full link it prints on that computer. The link
has a temporary access token and opens `http://127.0.0.1:8765/`. It shows server
status, users, groups, client profiles, and shared resource catalog summaries.
The listener is restricted to loopback. The web interface can create users
and groups, edit user email, group memberships and direct profiles, and set a
group's profile and file-access policy. It can also create and edit shared
data-server and compute-resource definitions, create client profiles, and
attach or remove shared catalog entries from profiles. User and group access
forms use selectors populated from the existing accounts, groups, and profiles.
Use the TUI to send a client configuration.
The profile panel also lets you select job creation codes from the installed
ECCE code definitions.
Passwords are not returned or logged, and the dashboard does not expose
profile contents or private keys.

## Users and groups

Create users with alphanumeric account names, reset passwords, and assign
groups or user types. Group membership and each group's file-access policy
are stored by the TUI and applied to WebDAV access through Apache's group
authorization file outside the document root. The TUI refreshes that file and
the affected per-user `.htaccess` rules when memberships or policies change.
Direct user shares remain supported. Group information is also used by the
Organizer's remote-server tree filter. It offers the
logged-in user's groups and shows member project folders only when that policy
allows reading. Restart the data server after installing an ECCE version with
the group lookup CGI so Apache loads its authenticated endpoint.
Groups can supply client profiles to their members. Profiles delivered to
users include their data-server username; passwords are sent separately and
are never saved in a configuration profile.

Removing an account revokes access and keeps its calculations by default.
The equivalent command is `ecce-dataserver-deluser USER --yes`.
Adding `--delete-data` also deletes that user's stored calculations.

## Client profiles

Create a profile or import one exported by Preferences > Data >
**Save Configuration...**. Add servers and public certificates, compute
resources and queues, code paths and modules, setup commands, command lines
and environment variables (`NAME value` per line). Shared catalog resources
can be assigned to several profiles. Export or deliver the finished profile;
clients use **Load Configuration...**, review the preview and choose whether
to replace existing entries. Imported servers connect only when requested.

Full profiles are written as format version 3. Both tools read versions 1,
2 and 3. Version 1 carries code overrides for existing machines and retains
that version; it cannot be combined with full machine definitions. Blank
vendor, model and processor descriptions become **Unspecified**. Credentials
in code settings are rejected. Keep passwords, private keys and compute
account credentials out of profiles.
