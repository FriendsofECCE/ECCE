# Server administration

`ecce-server-tui` is part of the ECCE server package. Run
`ecce-server-tui` in a terminal as the account that owns the data server.
The Textual interface offers server control, users, groups and client
configuration profiles. A numbered menu is available when Textual is absent.

## Server and TLS

Use server control to view status, start or stop the data server. Generate a
certificate, then install the certificate and matching private key to enable
TLS for the data server and broker. Share only the public certificate with
clients. In Preferences > Data, clients can pin that certificate to the
server's HTTPS address; otherwise normal system trust and host checks apply.

`ecce-dataserver-cert-generate [--force]` creates a self-signed certificate and
key in the server account's `.ECCE/tls`. Existing files are kept unless you
supply `--force`. Generation alone does not enable TLS or restart services;
use the TUI's installation action or `ecce-remote-setup --server --tls`.

## Users and groups

Create users with alphanumeric account names, reset passwords, and assign
groups or user types. Groups can supply client profiles to their members.
Profiles delivered to users include their data-server username; passwords
are sent separately and are never saved in a configuration profile.

Removing an account revokes access and keeps its calculations by default.
The equivalent command is `ecce-dataserver-deluser USER --yes`.
Adding `--delete-data` also deletes that user's stored calculations.

## Client profiles

Create a profile or import one exported by Preferences > General >
**Save Configuration...**. Add servers and public certificates,
machines and queues, code paths and modules, setup commands, command lines
and environment variables (`NAME value` per line). Shared catalog resources
can be assigned to several profiles. Export or deliver the finished profile;
users open it with **Load Configuration...** on the same page, choose Merge or
Replace, and are asked for their own user name, project and run directory on
each machine; see [Preferences](organizer-menubar.md#preferences). Imported
servers connect only when requested.

Full profiles are written as format version 4. Both tools read versions 1-4.
Version 1 carries code overrides for existing machines and retains
that version; it cannot be combined with full machine definitions. Machine
vendor, model and processor descriptions are not included in profiles. Credentials
in code settings are rejected. Keep passwords, private keys and login names
of machines out of profiles.
