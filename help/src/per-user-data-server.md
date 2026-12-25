# Moving off the per-user data server

The per-user data server is deprecated in ECCE 9.7.1 and will be removed in
ECCE 9.9 (9.7 said 9.8). This is the data server that ECCE starts for you on your own
computer, in your own account (`~/.ECCE/dataserver`). From 9.9, ECCE keeps
your calculations either in a folder on this computer (local data, the
default for new users since 9.5) or on a central server that an
administrator runs for a group.

Nothing changes for a central server: the account that runs a server for
other users (set up with `ecce-remote-setup --server`) and the users who
connect to it with `ecce -remote` work as before.

## Do I use a per-user data server?

You do if ECCE asks for your data server login when it starts and the
**Server:** in the login window is `localhost`. ECCE then also shows a
message once, "The per-user data server is deprecated", and
`ecce-dataserver-start` prints a line about it at every start. Until 9.9 your
projects stay where they are and ECCE works as before.

## Before you move

- Wait until no job of yours is Submitted, Running or Waiting for Login. A
  job writes its results back to the place its calculation is stored.
  Calculations with such a job can be copied but not moved.
- Do not copy the files under `~/.ECCE/dataserver/htdocs` by hand. The data
  server keeps each calculation's settings and results as properties beside
  the files, and a plain file copy loses them. Copy with ECCE, as below.

## Moving the projects to a folder on this computer

1. Close all ECCE windows.
2. Start the data server on its own, so that ECCE can read from it: `ecce-dataserver-start`
3. Make ECCE keep your calculations in the folder on this computer from now
   on (by default `~/.ECCE-local`): `/opt/ecce/bin/ecce-first-start --apply local`
   (`/opt/ecce` is where the package installs ECCE). To try it for one
   session first, start with `ecce --local` instead.
4. Start ECCE with `ecce`. The Organizer shows **Local data**, empty.
5. Choose **Edit > Preferences**, tab **Data**, and click **Add Server...**
   in the box **Servers**. Choose the type **ECCE server (https)**, give a
   name, for example `Old data server`, and the address
   `http://localhost:8096`. Enter your data server user name under
   **Username**. **Test connection** checks that the server answers. Click
   **Add**. Plain
   `http://` is accepted only for an address on this computer.
6. In the Organizer, right-click **Old data server (ECCE server)** and choose
   **Connect**. Log in with your data server user name and password.
7. Select your projects in that tree, choose **Edit > Copy**, select
   **Local data** and choose **Edit > Paste**. Dragging the projects onto
   **Local data** does the same. See
   [Copying and moving between trees](installation.md#copying-and-moving-between-trees).
8. Open a few of the copied calculations and check that they show their
   results.
9. In **Edit > Preferences > Data**, select **Old data server** and click
   **Remove**. Then stop the data server: `ecce-dataserver-stop`

Keep `~/.ECCE/dataserver` until you are sure that everything was copied; it
can then be deleted. ECCE no longer starts the data server, because the
local data setting comes first.

## Moving the projects to a central server

1. Ask the administrator of the central server for an account, and set up
   this computer as one of its clients, as the administrator tells you
   (`ecce-remote-setup <server-host>`; see [Installation](installation.md)).
2. Close all ECCE windows and start the data server on its own: `ecce-dataserver-start`
3. Start ECCE on the central server with `ecce -remote` and log in there.
4. Add the per-user data server as in step 5 above (address
   `http://localhost:8096`), connect to it, and copy your projects into your
   home on the central server.
5. Check the copies, remove **Old data server** from the list and run
   `ecce-dataserver-stop`, as in steps 8 and 9 above.

## From a script

`ecce-copy` copies a project or a calculation to a folder in another tree,
given by its URL, once both trees are connected in the Organizer. Your
projects on the per-user data server have URLs of the form
`http://localhost:8096/Ecce/users/<user name>/<project>`. See
[Scripting and AI](scripting-and-ai.md).
