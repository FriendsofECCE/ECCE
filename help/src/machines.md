# Machines

A calculation runs on a *machine*. A machine is the computer you are
sitting at, or a workstation or cluster that ECCE reaches over ssh. ECCE
needs to know three things about a machine: that it exists, where the
codes are installed on it, and (for a cluster) which queues it has.

## The Machine Browser

The Machine Browser lists the registered
machines. Select one and press a button under **Query** to run a command on
it over ECCE's login and show the output as text in the window.

| Button | What it runs |
|---|---|
| **Machine** | The queue manager's machine status (Slurm: `sinfo`). |
| **Disk Usage** | `df`. |
| **Process Status** | The processes on a workstation, or the queue on a cluster. |
| **Allocation** | The machine's project allocation and how much of it is used. |

**Allocation** runs the machine's **Allocation command** if one is set. If
not, Slurm machines use `sshare -l -U -u $USER` (your fair-share and usage).
The other queue managers have no default, so the button is greyed out. To
enable it, open **Machine settings...**, go to the **Connection** tab and fill
in **Allocation command** under **Allocation**. Sites with their own tool use
that: `projinfo` at HPC2N and other NAISS centres.

The check mark in the first column means that a login to the machine has
worked, or that it is this computer. Select a machine to read the state below:

- **Login worked**, with the date.
- **Settings saved, not tested yet**: press **Machine Status** to try a login.
- **Last login failed**, with the date and the reason.

Every login counts, also those of launches and job monitoring. Machines set up
with an earlier version of ECCE say that no login is recorded yet; the next
login fills this in.

A machine or queue added to the `MyMachines` and `Queues` files while ECCE
runs is found without a restart. A launch that names a queue on a machine for
which ECCE knows no scheduler is refused, because the job would run directly on
the machine: set the scheduler on the **Queues** tab of Register Machines.

## Your own computer: `localhost`

The machine `localhost` is registered for you. It means the computer ECCE
is running on. Jobs run directly there, with no batch system, and nothing
is sent over ssh.

At the first start ECCE copies a template to `~/.ECCE/CONFIG.localhost`.
It names the codes by their plain command names:

```
NWChem: nwchem
Gaussian-16: g16
Gaussian-09: g09
ORCA: orca
MOPAC: mopac
QuantumESPRESSO: pw.x
perlPath: /usr/bin/perl
```

ECCE finds each code through the `PATH` of the shell that runs the job. A
code installed from a distribution package, such as `sudo apt install
nwchem`, is already on the `PATH`, so nothing more is needed.

ECCE does not overwrite this file once it exists. If your administrator
has put a `CONFIG.localhost` in the site configuration
(`/opt/ecce/siteconfig`), ECCE uses that one and does not create yours.

### ECCE-QM needs nothing

ECCE-QM is the small Hartree-Fock and DFT program that comes with ECCE, for
molecules the size of the ones in a first chemistry course. It is always
offered on `localhost`: there is no line for it in `CONFIG.localhost` and
nothing to install.

### A code that is not on the `PATH`

If a code is installed in its own directory, replace the plain name with
the full path to the program:

1. Open `~/.ECCE/CONFIG.localhost` in a text editor.
2. Find the line that starts with the code's name, for example `ORCA:`.
3. Replace the value with the full path. For example:

   ```
   ORCA: /opt/orca/orca_6_1_1/orca
   ```
4. Save the file.

The Launcher offers a machine for a code when the machine's entry names the
code, or when its CONFIG file gives the path of that code. The next job you
launch uses the new path. A job fails with "Path for
<code> not found" if the code you run has no line in this file.

You can also set the path in the Machine Registration window, in the
**Program** field on the **Codes** tab (see below). It is saved in
`~/.ECCE/CONFIG.<name>`, the same file as above.

### A code that needs environment variables

Some codes need environment variables set before they run. Add them to the
same file in a block named after the code with `Environment` appended. Each
line is a variable name and its value; ECCE exports them in the job script
before starting the code, and appends to variables whose name contains
`PATH` instead of replacing them.

For Gaussian 16, ECCE already sets `GAUSS_EXEDIR` and `LD_LIBRARY_PATH` to
the directory of the `Gaussian-16:` path. It needs `g16root` in addition:

```
Gaussian-16: /opt/gaussian/g16/g16
Gaussian-16Environment {
  g16root /opt/gaussian
  GAUSS_SCRDIR /scratch
}
```

Further variables, such as a processor-specific setting a site uses for
Gaussian on AMD processors, go into the same block. No wrapper script is
needed.

## Machine Registration

Machine Registration is where you add a machine, set the code paths and
define its queues. Open it in any of these ways:

- In the Organizer, choose **Tools > Register Machines...**.
- In the Launcher, choose **Job > Register Machines...**.
- From a terminal, run `ecce -machine`. This opens only Machine
  Registration, without a session.

The list on the left shows every machine ECCE knows, with a column
**Registered by**: `site` for the machines supplied with the installation
(`localhost` and `dummy` among them; `server` when you work with a central
server) and `you` for the ones you added.
Site machines are shared by everyone who uses the installation. If you
select one and click **Save**, ECCE stores your own copy under the same
name, and your copy is used instead of the shared one. **Delete Machine**
removes your copy and brings the shared one back. The window's tabs are
described in [Register Machines](register-machines.md).

![Machine Registration](img/machine-registration.png)

<!-- capture: Machine Registration window, Machine tab, one cluster registered -->

### Register a cluster

1. Open Machine Registration.
2. Click **New Machine**.
3. On the **Machine** tab, enter the fully qualified host name in
   **Machine**, for example `login.hpc.example.edu`.
4. In **Name**, enter a short name for the list, for example `hpc`.
   **Machine** and **Name** are required.
5. Set **Processors** and **Nodes**.
6. On the **Codes** tab, select each code you use and enter the full path
   to it on that machine in **Program**, for example
   `/opt/nwchem/bin/nwchem`. Leave the codes you do not use empty.
7. Define the queues (next section).
8. Click **Save**.
9. Click **Close**.

ECCE connects to ssh machines with its own ssh library. It asks for the
password, the verification code or an unknown host key in dialogs, so you
do not need a terminal. If the machine needs a two-factor login that ECCE
cannot answer, use the `dummy` machine instead (see below).

A machine registered with **Use a single ssh connection** (Connection tab,
Advanced), or reached through a gateway host, costs one login, so a
verification code is asked once. ECCE keeps that login in a small
background program, `eccesshmaster`, and the Launcher, the job monitor and
the copies of the output files all use it. It ends five minutes after the
last ECCE program stopped using it; a running job keeps it in use. If it
ends while a job is running, for example because the network dropped, the
job shows Waiting with the message "ECCE's shared login ... has ended":
select the calculation and use **Run Mgmt > Reconnect Job Monitoring** to
log in again.

Code settings that are not paths, such as `module load` lines, go on the
**Job script** and **Codes** tabs; see [Register
Machines](register-machines.md). `GETTING_STARTED.md` describes the file
and the variables it can use.

### Queues

A queue is a batch queue on the cluster, with limits ECCE checks before a
job is submitted. You define queues on the **Queues** tab.

1. In **Queue manager**, choose the batch system of the cluster, for
   example Slurm or PBS. Choose Shell if the machine has none.
2. Tick **Allocation accounts used** if the cluster charges jobs to an
   account.
3. In **Name**, enter the name of the queue.
4. Set **min**, **max** and **default** for **Processors**, and **max**
   and **default** for **Wall time** (hours), **Memory** (GB) and
   **Scratch** (GB). 0 means no limit for a **max**.
5. Click **Add Queue**.
6. Repeat from step 3 for each further queue.
7. Click **Save**.

To change a queue, choose it in **Queues**, edit the fields and click
**Update Queue**. **Remove Queue** deletes the chosen queue and **Remove
All** deletes all of them. Queue changes stay in the list until you click
**Save**; nothing is written before that.

Your queue definitions are stored in `~/.ECCE/Queues` and in a file per
machine, `~/.ECCE/<name>.Q`. They are added to the queues defined for the
whole installation. You normally do not edit these files by hand.

### Allocation profiles

If you have more than one allocation on the same cluster, for example a
course allocation and a project allocation, each with its own account and
its own directories, give each one a profile. A profile holds an
**Account**, a **Run directory**, a **Scratch directory** and a default
queue. Profiles belong to a machine and to you; other users of the same
installation do not see them.

Profiles are made in Register Machines, not in the Launcher.

1. Open **Register Machines** on the **Machine** tab and select the
   machine. The **Run directory**, **Scratch directory** and **Account**
   boxes are the profile **Default**, so nothing changes if you have one
   allocation.
2. Under **Allocation profiles**, click **Add...**, enter a name (for
   example `Project`), the account, the directories and the queue, and
   click **OK**. **Edit...** changes the selected profile, **Delete**
   removes it. **Default** can be edited but not deleted. Adding, editing
   and deleting a profile take effect at once; they do not wait for
   **Save**.
3. Once a machine has more than one profile, a **Profile:** choice appears
   in the Launcher under the machine. Choosing a profile fills in its
   account, directories and queue. You can still change them before you
   launch; the change is kept in the profile that is chosen.

The Launcher opens on the profile you used last on that machine. A
calculation remembers the profile it was launched with and the account and
directories it used. When you open it in the Launcher again, for a rerun, it
opens on that profile. Reconnecting to a job, cleaning up its run
directory and opening a shell in it use the directories that calculation
was launched with, whichever profile you have chosen since.

Profiles are stored in `~/.ECCE/MachProfiles`. The machine settings in
`~/.ECCE/MachPrefs` are unchanged, and older ECCE versions ignore the new
file.

The Launcher block of the Organizer's calculation summary, and the Viewer's
**Calculation Summary**, show the **Allocation:** the job was submitted
under. A calculation launched before the account was recorded shows the
account of the machine's profile **Default**. How much
of an allocation is left is not part of the summary; the current figures
are in **Tools > Allocations...** (see
[Allocations](allocations.md)).

**Wall time:** the time limit set in the Launcher, compared with the job's
start date. While the job runs it shows what is left (for example
`1 h 20 min left of 4 h`), marked *nearly out* when less than a tenth is
left, and *limit reached* once the scheduler may stop the job at any
moment; while the job waits in the queue it shows the time requested, and
after the job has ended the time used. The figure is worked out when the
summary is drawn, so select the calculation again to update it.

## The `dummy` machine: submitting by hand

Some clusters cannot be reached by ECCE, for example because they require
two-factor authentication. The `dummy` machine is for these. ECCE never
contacts it. Launching on `dummy` creates the input file and the submit
script on your computer and stops.

1. Set up the calculation as usual.
2. In the Launcher, choose `dummy` in **Machine:**.
3. Click **Launch**.
4. ECCE reports "Input files generated in <directory>", and that it will
   not submit the job. Copy that directory to the cluster.
5. Submit the job there yourself.
6. When the job has finished, copy the output file back.
7. In the Organizer, choose **File > Import Calculation from Output
   File...** to bring the results into ECCE (see
   [Importing a calculation](importing-a-calculation.md)). ECCE creates a new
   calculation from the output; it is not attached to the calculation you
   launched on `dummy`.

## Job submission settings

Register Machines, Connection tab, under **Advanced > Job submission**.

By default ECCE does everything itself: it logs in to the machine, copies
the input and job script, submits the job, follows it, and copies the output
back. The Connection tab shows this as "How jobs reach this machine: ECCE
submits the job". Two settings change it for machines where that is not
possible. They exclude each other: ticking one disables the other. When
either is in effect, the line shows a warning symbol and the name of the
mode, and Advanced opens when you select the machine.

### Submit jobs interactively

**Use it when** the site does not allow automated submission, for example
because job submission must be done from an interactive login.

**ECCE does:** logs in, creates the run directory, and copies the input and
the job script into it.

**You do:** log in to the machine yourself, submit the job script from the
run directory with the scheduler's own command (for example `sbatch`), and,
when ECCE asks, type the job ID into the dialog. ECCE then follows the job
and copies the output back as usual.

**Setting:** `userSubmit: true` in `CONFIG.<machine>`.

### Don't submit; only make the files

**Use it when** ECCE cannot log in to the machine at all, for example when
the machine requires two-factor authentication.

**ECCE does:** writes the input and the job script on this computer and
stops. It never contacts the machine, and says which directory holds the
files.

**You do:** copy the files to the machine, submit the job there, and, once
it has finished, import the output with Organizer > File > Import
Calculation from Output File...

**Setting:** `noRemoteAccess: true` in `CONFIG.<machine>`. If both keys are
present, `noRemoteAccess` takes effect.

### Where the settings are stored

A change is stored in your own `~/.ECCE/CONFIG.<machine>`. A site can set
the same keys in `siteconfig/CONFIG.<machine>`; the tag next to the line
shows "from site" in that case. The undo button next to the tag removes
your setting and returns to the site's. Ticking neither box removes the
key (or, if the site sets one, writes `false` for it), which is the normal
mode.

## Remembering an ssh password

When ECCE asks for your password for a machine, the password dialog has a
box **Remember on this computer**. It appears only when your computer has a
password store that ECCE can use (the Keychain on macOS, the Credential
Manager on Windows, a keyring with `secret-tool` on Linux). Tick it and, after
the login works, ECCE keeps the password in that store and uses it the next
time the connection has to be opened again, without asking.

If the machine refuses a remembered password, ECCE removes it everywhere and
asks again. To remove one yourself, open **Preferences**, page **Advanced**,
list **Remembered ssh logins**, select the login and press **Forget**.

The box is not offered for a machine reached through another machine (a jump
host), and never for one-time passcodes.
