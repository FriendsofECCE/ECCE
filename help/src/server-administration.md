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
data server owner and open the full link it prints, of the form
`http://127.0.0.1:8765/#<token>`, in a browser running as that same account.
`--port` chooses another port. It shows server
status, users, groups, client profiles, and shared resource catalog summaries.
The web interface can create users
and groups, edit user email, group memberships and direct profiles, and set a
group's profile and file-access policy. It can also create and edit shared
data-server and compute-resource definitions, create client profiles, and
attach or remove shared catalog entries from profiles. User and group access
forms use selectors populated from the existing accounts, groups, and profiles.
Use **Email login + configuration** to send account details and a client profile.
The profile panel also lets you select job creation codes from the installed
ECCE code definitions.
Passwords are not returned or logged, and the dashboard does not expose
profile contents or private keys.

### Who can reach the dashboard

The dashboard listens on `127.0.0.1` only and answers only requests addressed
to `127.0.0.1:<port>`; use that address, not `localhost`, which a browser may
send to `::1`, where another local account could be listening. On Linux it
also refuses every connection opened by another Unix account, so students
with shell accounts on the server cannot use it even if they learn the token.
On a system without `/proc/net/tcp` that check is not available, and the
dashboard says so when it starts; there, anyone on the computer who has the
link can use it, so keep the link private.

The token is new each time `ecce-server-web` starts. The page reads it from
the link once and removes it from the address bar and history, so reloading
the page needs the printed link again; the Refresh button does not. Stop the
dashboard with Ctrl+C when you are done.

### Using the dashboard on a headless server

On a central server without a desktop, start `ecce-server-web` there in an SSH
session as the data server account, and forward the port from your own
computer, logging in as that same account:

```
ssh -L 8765:127.0.0.1:8765 ecceadmin@server.example.org
```

Then open the printed link in your local browser. Use the same port number on
both sides: the dashboard accepts only requests addressed to
`127.0.0.1:<the port it listens on>`, and the browser sends the local port.
Log in as the data server account, because the forwarded connection is opened
on the server by your SSH login and the dashboard refuses other accounts. If
8765 is taken on either computer, start the dashboard with `--port` and use
that number on both sides of `-L`.

If you tunnel in with your own account instead (the usual case on a central
server), start the dashboard with `--allow-user NAME`, where NAME is that
login:

```
ecce-server-web --allow-user alice
```

The option can be repeated or given a comma-separated list. The data server
account is always accepted, the startup output lists the accepted accounts,
and the token is still required. Every account you allow can use the
dashboard, including creating users, if it gets the token, so name only
administrators. An account name that does not exist stops the dashboard with
exit status 2.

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
users include their data-server username; passwords are never saved in a
configuration profile. In the web dashboard, **Email login + configuration**
sets a new password for a selected user and emails the login with the resolved
JSON client profile attached. This requires a local sendmail-compatible mailer.
Postfix can provide it; ECCE does not require or install Postfix. The mail goes
to the user's one saved address only (sendmail is given that address, not the
message headers), so an address must be a plain `name@example.org`.
The dashboard also has a **Bulk import CSV** panel. Paste CSV text with a
`username` heading; optional columns include `email`, `first name`, `last name`,
`groups`, `profile`, and `password`. Group and profile defaults can be set in
the panel. After accounts are created, the dashboard asks whether to email
login details and the resolved client configuration to users with email
addresses when **Email login and client configuration** is checked. This
option is on by default. When it is off, include a password for every CSV row;
no email confirmation is shown and no messages are sent. The panel can allow
rows without a password, but those accounts receive random passwords the users
do not know; an administrator will need to set their passwords later.

If no mailer is configured, install and start Postfix with
`sudo apt install postfix` (on RHEL, `sudo dnf install postfix`) and
`sudo systemctl enable --now postfix`. Your
site may also require a `relayhost` configuration for outbound mail. Set
`ECCE_SENDMAIL` to a sendmail-compatible executable path if it is not on the
dashboard's `PATH`; `ECCE_TUI_FROM` can set the sender address.

The TUI and the dashboard take turns through `admin/.lock` (`flock`) in the
data-server account's `~/.ECCE/dataserver/admin`. A change made meanwhile by
another administrator is refused rather than overwritten (reload and make it
again), and when the lock stays busy for a few seconds the request ends with
"Another administrator ... is saving a change". On an NFS home, `flock` works
between machines only when NFS locking (`lockd`) is available; it is
local-only with the `local_lock=all` mount option.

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
