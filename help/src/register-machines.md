# Register Machines

Register Machines is the window where you tell ECCE about the machines it
can run calculations on: the computer you are sitting at, a workstation,
or a cluster reached over ssh. For each machine you set where the codes
are installed, how ECCE connects, what the job script contains and which
queues exist. For the basics of adding a machine, see
[Machines](machines.md). This page covers the window's tabs, how its two
layers of settings work, and examples of common changes.

Open it in the Organizer with **Tools > Register Machines...**, in the
Launcher with **Job > Register Machines...**, with **Machine settings...** in the Launcher or the Machine Browser (which opens it on the selected machine), or from a terminal with
`ecce -machine`. The machine list is on the left. The tabs on the right
are:

| Tab | What it holds |
|---|---|
| **Machine** | **Machine** (the host name), **Name**, **Nodes** and **Processors**, and four values that are yours only: **Run directory**, **Scratch directory**, **Account** and **Username**. The Launcher starts from them. The first three are the profile **Default**; **Allocation profiles** adds, edits and deletes more of them (see [Allocation profiles](machines.md#allocation-profiles)). |
| **Connection** | The remote environment (**Shell**, which is bash unless you choose another, and the script run at login), the **Allocation command**, the login host, paths on the remote machine, and **How jobs reach this machine**. |
| **Codes** | One entry per code: **Modules** (environment modules loaded before the code runs), **Program** (the full path to the executable), **Environment variables**, **Command line**, and under **Advanced** commands run before and after the program and files to remove. |
| **Job script** | The request lines for the queue manager, and the commands run before and after the calculation. |
| **Queues** | **Queue manager**, **Allocation accounts used**, and each queue with its limits and defaults. |

The buttons at the bottom are **Help**, **Delete Machine**, **New
Machine**, **Close** and **Save**. A line below the tabs, "Saved in ...",
names the files that **Save** writes for the tab you are looking at.

## Two layers: site setting and user setting

Most settings exist in two layers.

- The **site setting** belongs to the installation. It is shared by
  everyone who uses it and you cannot change it from this window (in
  `ecce -admin` you can; see the last example).
- The **user setting** is your own. It is stored in your home directory
  and applies only to you. **A user setting replaces the site setting; it
  is not added to it.** If the site setting has three lines and you write
  one, the job script gets your one line.

A setting that is a single value, such as a path or the **Shell**, has a
small tag next to it:

| Tag | Meaning |
|---|---|
| **from site** | The value comes from the site. You have not set your own. |
| **your value** | The value is yours. It is stored in your file, and replaces the site's if there is one. |
| **not set** | No layer sets it. ECCE's built-in default applies. |

On a client of a central server the tag reads **from server** instead of
**from site**; see the last example.

A setting that is text, such as the request lines on the **Job script**
tab, shows the site setting in a grey, read-only box (**Site setting**,
with its source below it) and your own in an editable box below it
(**User setting (replaces the site setting)**).

Next to a setting there is a button with an undo arrow when you can go
back:

- Before you save, it puts back the value the setting had when you opened
  the machine or last saved.
- After you save a value of your own over a site setting, it removes your
  value, so the site setting applies again.

**Disable** (a checkbox on the text settings) writes `key: -`, which
means that neither the site setting nor a user setting is used. Use it to
turn off something the site sets, for example a request line that is wrong
for your account. Clear the checkbox to go back.

Changes are not written until you click **Save**; the window title shows
`*` while there are unsaved changes. The footer shows where each tab
saves:

| Tab | Saved in |
|---|---|
| Machine | `~/.ECCE/MyMachines` |
| Connection, Codes, Job script | `~/.ECCE/CONFIG.<name>` |
| Queues | `~/.ECCE/Queues` and `~/.ECCE/<name>.Q` |

`<name>` is the machine's **Name**. Under `ecce -admin` the same files are
in `$ECCE_HOME/siteconfig`, and the Machine tab saves to `Machines`.

Selecting a machine the site supplies shows a note that saving stores
your own copy and that deleting your copy brings the site one back.

## Add a line to the request lines

The site's request lines for your queue manager are usually right except
for one thing, for example a quality-of-service your account needs. You
add a line by copying the site's lines and adding to them.

1. Select the machine and open the **Job script** tab.
2. In the block **Request lines for Slurm** (the name follows the queue
   manager set on the **Queues** tab), click **Copy site setting**. The
   site's lines appear in the **User setting** box.
3. Click at the end of the last line and add a new line:
   `#SBATCH --qos=normal`
4. Click **Save**.

The footer confirms that the file is `~/.ECCE/CONFIG.<name>`. The tag next
to the block now reads **your value**. To return to the site's lines,
click the undo arrow.

### A one-line entry replaces the whole header

An entry for the queue manager in the machine's settings file (for example
`Slurm: #SBATCH --mem-per-cpu=2500M`) is the whole header, not a line added
to the site's. When the entry for Slurm has no `--partition`, `--time` or
`--account` line, **Save** says which are missing, and the Launcher says
the same before it submits. When **Allocation accounts used** is ticked and
the entry for another queue manager has no `$account`, the warning names
that instead. These are warnings only: **Launch anyway** goes ahead. Use
**Copy site setting** as above to keep the site's lines and add to them.

## A module is missing on some nodes

Clusters often have several kinds of nodes, and a module can be installed on
some of them only. When a module of the code (**Modules**, or a `module load`
line in the set-up lines) cannot be loaded and the program is not found
either, the job stops at once. The calculation becomes Incomplete, and the
Progress box says, for example: "The module gaussian/16.C.02 could not be
loaded on the node b-cn0001; choose other nodes or another module in Register
Machines".

What to do:

1. Log in to the cluster and type `module spider gaussian` (the name of your
   module). It lists the versions there are. The cluster's own pages say
   which nodes have them.
2. To use another version, type its name in **Modules** for the code and
   click **Save**.
3. To keep the version, send the jobs to nodes that have it: choose another
   queue in the Launcher, add the cluster's own request line for that kind of
   node on the **Job script** tab, or list the nodes to avoid in **Excluded
   nodes** (next section).
4. Launch the calculation again.

A job that finds its program although a module failed goes on as usual; the
end of its output then names the module, in case something else is missing.

## Keep jobs off some nodes

On a Slurm cluster, **Excluded nodes** on the **Job script** tab lists
compute nodes that jobs on this machine must not run on, for example nodes
that crash or are slow.

1. Select the machine and open the **Job script** tab.
2. Type the names in **Excluded nodes**, separated by commas. A range is
   written in square brackets: `b-cn[1706-1708],b-cn1801`.
3. Click **Save**.

Every job script for the machine then has the line
`#SBATCH --exclude=b-cn[1706-1708],b-cn1801`, together with any nodes the
request lines already exclude. The Launcher shows the list under the
machine's settings. **Save** refuses text that is not a list of node names.
If such text is in the settings file anyway, the job is submitted without
it, and a warning before the launch says so. The list is for the whole machine, not for one queue.

Slurm refuses every job that excludes a node it does not know ("Invalid node
name specified"). Take a name off the list when the node has been removed from
the cluster. **Test submission...** on the **Queues** tab shows whether Slurm
accepts the list, without starting a job.

For other queue managers the field is grey: they have no such request.

From a terminal:

    ecce-exclude-nodes <machine>
    ecce-exclude-nodes <machine> 'b-cn[1706-1708],b-cn1801'
    ecce-exclude-nodes <machine> --none

show, set and empty the list.

## Placeholders

A job script is written once but used for every job, so the request lines
contain *placeholders*: words that start with `$`, which ECCE replaces
when it submits the job. For example,

```
#SBATCH --time=$wallTime
```

becomes, for a two-hour job,

```
#SBATCH --time=02:00:00
```

A request line whose placeholder is empty is left out. Placeholders work
in the request lines, in the commands run before and after the program,
and in a command line. They do not work in environment variables.

To insert one:

1. Click in the text box where it belongs, at the position where it
   should go. This can be a box on the **Job script** tab or the
   **Command line** box on the **Codes** tab.
2. Click the link **Placeholders: $queue, $nodes, ...** above the boxes.
   The window **Placeholders** opens. Its last line, **Insert goes into**,
   names the box that will receive the word.
3. Select a placeholder in the list and click **Insert**, or double-click
   it.
4. Click **Close**, then **Save**.

You can also type a placeholder yourself. Frequently used ones are
`$queue`, `$nodes`, `$totalprocs`, `$ppn`, `$wallTime`, `$memory` and
`$scratchDir`; the window lists all of them with what each becomes.

## Program: the executable's full path

**Program** is the path of the file the job script runs, not the folder
that holds it. The line under the box shows an example for the selected
code: `/usr/bin/nwchem` for NWChem, `/opt/orca/<version>/orca` for ORCA,
`/opt/g16/g16` for Gaussian 16, `/usr/bin/pw.x` for Quantum ESPRESSO and
`MOPAC2016.exe` or `mopac` for MOPAC. ORCA needs the full path to run in
parallel. **Browse** opens a file dialog on this computer; for any other
machine it shows that machine's files over its connection instead.

**Find** asks the machine where the program is, in the way a shell does
(`command -v`): on this computer for `localhost`, over the machine's
connection for any other. A remote search runs the login setup from the
**Connection** tab first, so a program that needs `module load` is found
only if that command is in the setup. If several are found you choose one;
if none is found the box is left as it was. A path already in the box is
replaced only after you confirm.

A program of the right name can still be the wrong program: on some
Linux systems `orca` is the GNOME screen reader. ECCE looks inside the
file for a sign that it belongs to the code, without running it. **Find**
lists the programs with that sign first and marks the others "not
confirmed". **Check**, next to Find, does the same for the path in the
box and reports under it whether the file was found, looks like the code,
or was not found or is not executable on the machine. A wrapper script has
no such sign in it, so "does not look like" is expected for one. The result
is only a warning: you can save the path either way. Codes without a
known sign, such as GAMESS-US and the older Gaussian versions, are not checked.

Launch looks for the program again on the machine itself, before it makes
the input deck, and says so when it is not there ("Vina was not found at
/usr/bin/vina on niobium") or when the entry registers no program for the
code at all. It is a warning, not a block: **Launch anyway** submits as
set, for a machine whose own setup provides the program another way. A
code loaded with **Modules** is not looked for, since the module provides
it only once the job script runs, and a machine ECCE cannot reach says
"Could not look for ...".

## Add a code to a machine

Use this when a program was installed on a machine you have already
registered.

1. Select the machine, open the **Codes** tab and press **Add code...**.
2. Choose the code. The list has the codes with no program on this machine.
3. Press **Look for it**. ECCE searches the machine's PATH, the usual folders
   and its list of modules, for at most about 60 s. If it finds only a module,
   click the module: ECCE loads it and looks again. If you know the path, type
   it and press **Check** instead.
4. Read the answer. It says what was found, with the version if the program
   prints one, or what is missing. A path that could not be confirmed can still
   be added.
5. Press **Add**, then **Save**.

## Test a code on a machine

Select a saved machine, open the **Codes** tab, select a code and press
**Test job**. ECCE runs a small stored example of that code on the machine and
says in one sentence whether it finished or failed (with the last lines of its
output), or that it is still waiting in the queue. The button is grey for a
code with no stored example; its tip says so.

- ECCE must be running (start it with `ecce`): the job is launched by the
  Organizer, as any calculation is.
- Save first: the test uses the saved settings, not what is in the form.
- On a machine with a queue ECCE asks before it submits: 1 core, 10 minutes,
  the machine's default queue and account.
- The calculation is kept in the project **Machine_tests**, in a folder named
  after the code and the machine. Close the window at any time; the job goes on.

## Set the environment for Gaussian 16

Gaussian 16 needs `g16root` and a scratch directory before it starts. Set
them for this machine on the **Codes** tab.

1. Select the machine and open the **Codes** tab.
2. In the list, select **Gaussian-16**. Codes with a program path are
   marked with `*` and listed first.
3. In **Program**, enter the full path to the executable, for example
   `/opt/g16/g16`, if it is not set already. **Find** looks for it on the
   machine.
4. In **Environment variables**, click in the **User setting** box and
   enter one variable per line, as the name, a space and the value:

   ```
   g16root /opt
   GAUSS_SCRDIR /scratch
   ```
5. Click **Save**.

ECCE exports these in the job script before it starts the program. A name
that contains `PATH` is added to the end of what the variable already
holds; any other name replaces it. The settings are stored in
`~/.ECCE/CONFIG.<name>` in the block `Gaussian-16Environment`.

## Queue limits and defaults

The **Queues** tab describes each queue of the machine, so that the
Launcher can offer the right choices and check a request before it is
sent.

1. Open the **Queues** tab.
2. In **Queue manager**, choose the batch system, for example Slurm.
   Tick **Allocation accounts used** if jobs are charged to an account, and
   enter your **Account** on the **Machine** tab if you have one. It is kept for
   you only; the Launcher offers it, and **Preview job script...** and **Test submission...**
   use it. Some machines refuse a job that names no account.
3. Choose a queue in **Queues**, or type a new **Name**.
4. For each row, enter the limit in the field marked **max** (and
   **min** for **Processors**), and the value the Launcher should start
   with in the field marked **default**:

   | Row | Unit |
   |---|---|
   | **Processors** | number |
   | **Wall time** | hours (a fraction such as 0.5 is allowed) |
   | **Memory** | GB |
   | **Scratch** | GB |

   A **max** of 0 means no limit. A **default** of 0 means none; the
   Launcher then uses its own.

   **Request lines** holds extra lines for the job script of this queue
   only, one per line, for example `#SBATCH --constraint=zen4`. They are
   added to the script header after the generated lines, so one machine
   entry can serve queues that need different node types. A machine
   registered without the memory option still gets the **Memory** field in
   the Launcher when its queue manager is Slurm.

   **GPUs** describes the queue's GPUs. **max** is the most GPUs one job
   may request; 0 means the queue has none, and the Launcher then shows no
   **GPUs** field. **types** lists the GPU types a job may name, separated
   by spaces, as the scheduler spells them (on Kebnekaise: `v100 a40 a6000
   a100 l40s h100 mi100`). **GPU request** is the line the job script gets,
   with `{n}` for the count and `{type}` for the type; `{type}:` is left
   out when the Launcher asks for no particular type. Without a leading `#`
   the queue manager's directive is put in front (`#SBATCH` for Slurm).
   Empty means Slurm's `--gpus={type}:{n}`, so a Kebnekaise job asking for
   one H100 gets `#SBATCH --gpus=h100:1`. Another site may need, for example,
   `--gres=gpu:{type}:{n}`. A queue manager entry of your own that already
   uses `$gpus` gets no second line.
5. Click **Add Queue**. Repeat from step 3 for each further queue.
   **Remove Queue** deletes the chosen queue and **Remove All** deletes
   all of them.
6. Click **Save**. Queue changes are kept in the list until you do.

The limits are what the Launcher checks a request against, and the upper
bound of its fields (for **Scratch**, the **max** is the most a job may
request). The **default** fills a Launcher field only when you have not
used a value of your own for that machine and queue before; after that
the Launcher remembers what you used.

## Find the queues of a cluster

Instead of typing the queues, ask the machine's queue manager for them.
**Discover queues...** runs the manager's own listing command on the
machine (over ssh for a remote machine) and fills in each queue's limits.
It works for Slurm (`sinfo`), PBS (`qstat -Qf`), Grid Engine (`qconf -sql`
and `qconf -sq`), LSF (`bqueues -l`) and HTCondor (`condor_status`; a pool
has no queues, so it is offered as one queue called `pool`). For other
queue managers, enter the queues by hand.

1. Open the **Queues** tab and choose the **Queue manager**. If the scheduler's
   commands are not on the machine's default path, enter their directory on
   the **Connection** tab, in **Directory of sbatch, squeue, ...**. Discovery
   uses the value in the window now, saved or not.
2. Click **Discover queues...**. ECCE connects to the machine. The window
   **Discover queues** opens and names the command that ran.
3. Tick the queues to add. **Select All** and **Select None** change every row.
4. Click **Add Queues**. Each queue is added to the list, or, if it is in the
   list already, its limits are updated and its defaults are kept.
5. Choose a queue in **Queues** and check its fields. Enter the **default**
   values yourself; discovery leaves them empty.
6. Click **Save**.

The scheduler reports what it knows: **Processors** is the most one job can
use in that queue (for Slurm, all the processors of the partition), **Wall
time** is the time limit in hours (no limit is 0), and **Memory** is the
largest memory of one node, in GB. If the machine cannot be reached, or the
queue manager prints nothing, the window shows the message the machine gave
and adds nothing.

## Preview the job script

**Preview job script...** shows the job script ECCE would write for a code
and a queue, built from the window as it is now, with changes you have not
saved. Nothing is submitted and nothing is saved. Each line is labelled with
the tab that produced it, and coloured the same way.

1. Open the **Job script** tab, or the **Codes** tab with the code you are
   interested in selected, and click **Preview job script...**. A code needs a
   program path (**Codes > Program**) before it has a script.
2. Choose the **Code** and the **Queue**, and set **Nodes**, **Processors
   (total)**, **Wall time (hours)** and **Memory (GB)** to what a job would
   ask for. Choosing a queue fills in its defaults. **Account** starts as the
   **Account** of the **Machine** tab and can be changed here; a line that uses it, such as
   `#SBATCH --account=proj1`, shows in the script before anything is
   submitted. Click **Show Script**.
3. Read the script. The label at the start of each line is one of:

   | Label | Where the line comes from |
   |---|---|
   | `request` | **Job script > Request lines** |
   | `before` | **Job script > Commands run before the calculation** (or the code's own, under **Codes > Advanced**) |
   | `env` | **Codes > Environment variables** |
   | `command` | **Codes > Command line**; `built-in` means the box is empty and ECCE's own command is used |
   | `after` | **Job script > Commands run after the calculation** (or the code's own) |
   | `ECCE` | Written by ECCE, whatever the settings |

   After the label, `user` means your setting, `site` the site's (or the
   server's), and `built-in` ECCE's own text.
4. To change a line, edit the setting named by its label, then click **Show
   Script** again. **Copy Script** puts the script on the clipboard without the
   labels.

The run directory (`/path/to/run`) and the input and output names are
examples. A request line whose placeholder has no value, for example `$memory`
with **Memory (GB)** 0, is left out, as it is in a real job.

## Test a submission

**Test submission...** checks that the queue manager accepts the request
lines of a queue. It copies a small script to the machine, which holds this
machine's request lines for the queue and no calculation, and asks the
queue manager about it. It connects to the machine, so it is never done
unless you click **Run Test**.

| Queue manager | What is run |
|---|---|
| Slurm | `sbatch --test-only` |
| Grid Engine | `qsub -verify` |
| HTCondor | `condor_submit -dry-run` |
| PBS, LSF, Moab | no dry run exists: the script is submitted on hold (`qsub -h`, `bsub -H`, `msub -h`) and cancelled at once |

1. Open the **Queues** tab and click **Test submission...**.
2. Choose the **Queue**, and the processors, wall time and memory to ask for.
   **Account** starts as the **Account** of the **Machine** tab; enter the account here if
   the machine refuses jobs without one.
3. For PBS, LSF and Moab, tick the box that says the script is submitted on
   hold and cancelled. **Run Test** stays disabled until you do.
4. Click **Run Test**.
5. Read the result. The window shows the commands that ran, the queue
   manager's answer exactly as it printed it, and below it whether the script was accepted.
   A refusal gives the manager's reason, for example an unknown partition or
   a time limit above the queue's, or a missing account. If the test could
   not run at all, for example because the login failed, the window says so
   and shows what was tried. When the script is accepted the verdict says so;
   for PBS, LSF and Moab it gives the job number that was held and cancelled.

The test script is removed from the machine afterwards. If a held job could
not be cancelled, the window says so and gives the command to cancel it.

## Codes or Job script?

Both tabs put commands into the job script. The **Job script** tab applies
to every job on the machine, whatever the code. The **Codes** tab applies
to one code. The job script is written in this order:

```
#SBATCH ...              Job script: request lines
module load ...          Job script: commands before the calculation
export g16root=/opt ...  Codes: environment variables
g16 < input > output     Codes: program and command line
cp *.log ...             Job script: commands after the calculation
```

A code's own commands before and after the program (**Codes > Advanced**)
**replace** the machine-wide ones on the **Job script** tab for that code;
they are not added to them. For the other codes the machine-wide commands
still apply.

Put a command on the **Job script** tab if every code needs it, for
example `module load openmpi`. Put it on the **Codes** tab if only one
code does, for example the environment of Gaussian 16.

To load environment modules for one code only, enter their names, separated
by spaces, in **Modules** on the **Codes** tab. The job script runs `module
load` with them before that code's commands.

For GROMACS, **GPU program** and **GPU modules** on the **Codes** tab are
used in place of **Program** and **Modules** when a job asks for GPUs, since
a cluster's GPU (CUDA) build of GROMACS is usually a module of its own (on
Kebnekaise, `GCC/13.2.0 OpenMPI/4.1.6 GROMACS/2024.3-CUDA-12.4.0`). Empty
means the CPU program and modules are used for GPU jobs too.

For Quantum ESPRESSO, **Pseudopotential directory** on the **Codes** tab names
the folder on this machine that holds the pseudopotential (UPF) files. At
launch it replaces `pseudo_dir` in the input, while the file names are still
the ones chosen from your own library when the input was written. Before the
job is submitted, ECCE warns if any of those files is missing from the folder
on the machine; you can still launch. Left empty, the input is not changed.

Commands such as `module load` work in job scripts. Job scripts run under
`sh`, where the module system is not set up on its own, so ECCE sets it up
(Lmod or Environment Modules) before the first `module` or `ml` command.

## Advanced: edit file

On the **Job script** tab, **Advanced: edit file...** opens the machine's
whole settings file (`~/.ECCE/CONFIG.<name>`) as text. Use it when
something is not on the form: a setting that has no field, a comment you
want to keep, or several changes you prefer to make in one place. Its
settings are described in `GETTING_STARTED.md`.

1. Select the machine and open the **Job script** tab.
2. Click **Advanced: edit file...**. If the form has unsaved changes, ECCE
   asks you to save or discard them first, because the form and the file
   are never merged.
3. Edit the text.
4. Click **Check**. It reports unclosed blocks and names keys ECCE does
   not read, so a misspelled setting is found before it is lost.
5. Click **Save**. A file with an error, such as a block that is not
   closed, is not saved. The window then shows the form again with the
   new values.

Save the machine once before using this; a machine that has no settings
file yet has nothing to edit.

## Machines ECCE cannot submit to

Two settings on the **Connection** tab change how a job reaches the
machine: **Submit jobs interactively** (you submit the job script
yourself and give ECCE the job ID) and **Don't submit; only make the
files** (ECCE only writes the files, for example when the machine needs
two-factor authentication). Both are under **Advanced > Job submission**
and are described in
[Job submission settings](machines.md#job-submission-settings).

## On a central server

When ECCE runs against a central server (`ecce -remote`), the site
settings are the server's: the machine list and the CONFIG files the
administrator has registered. The window works the same way, with these
differences.

**What a user can change.** A user cannot change the server's settings.
Selecting a machine from the server shows a note that saving stores your
own copy. Your copies are files in `~/.ECCE` on your own computer, and
they replace the server's values for you only. The tag next to a setting
that comes from the server reads **from server**, and the undo arrow
removes your copy of that value. **Delete Machine** removes your copy of
a machine and brings the server's back.

**How an administrator changes the site settings.** On the server, run

```
sudo ecce -admin
```

This opens Register Machines on the files in `$ECCE_HOME/siteconfig`
without starting a session. It needs write access to that directory,
hence `sudo`. The labels change: the layers are **Default setting** and
**Site setting (replaces the default)**, and **Save** writes to
`siteconfig` and not to `~/.ECCE`. Each client fetches what changed the
next time it starts, after the login. If the server does not answer, the
list fetched before is used. Clients of an older server need
`sudo ecce-remote-setup <server-host>` after a change.

**What comes from the server.** The settings contain commands that run
under your account on the compute machines, so connect only to a server
whose administrator you trust. They apply only to the machines the server
lists. If you registered a machine under the same name but with another
address, it is your own machine and takes nothing from the server.
`localhost` is always your own computer.
