# Launch Selected

**Run Mgmt > Launch Selected...** in the Organizer submits several
calculations in one step, without opening the Launcher for each. It uses the
launch settings each calculation already stores (machine, queue, cores,
memory, wall time, run directory), unless another machine is chosen.

## Launching

1. Select the calculations in a project's table (with the Ctrl key held), or
   in the tree.
2. Choose **Run Mgmt > Launch Selected...**. The same item is in the
   **Run Control** submenu of a calculation's right-click menu.
3. The window lists each calculation with its **Machine**, **Queue**,
   **Cores** and **Wall time**, and a **Check**. A calculation that can be
   submitted shows **OK**. One that cannot is listed in grey, with the reason
   after **Skipped:**. Select a skipped calculation and choose **Open in
   Launcher** to set it up there.
4. Choose **Launch**. A progress window shows the calculation being
   submitted, and a result list follows.
   The Organizer stays usable while the batch launches. **Stop** in the
   progress window finishes the calculation being submitted and submits no
   more. The line above the result list counts the calculations submitted,
   failed, not run (after **Stop**) and skipped. Delete, Cut, Paste, Run Mgmt actions and Quit wait until it is done.

## Launch on

**Launch on:** at the top of the window is **As set up** by default: each
calculation is submitted to the machine it stores. Choosing a registered
machine submits all of them there instead. Where the machine has more than
one allocation profile, **Profile:** appears beside it (profiles are made in
**Tools > Register Machines...**).

For another machine, each calculation's stored settings are carried over
where they fit:

- Cores, nodes, memory and wall time are kept, and cut to the limits of the
  machine and its queue.
- A queue the machine does not have is replaced by the machine's default
  queue.
- The account, the run directory and the scratch directory are those of the
  chosen profile (**Default** when no profile is chosen).

The **Changed** column shows what differs from the stored settings, for
example `queue batch → normal; 48 → 12 cores`, before anything is
submitted. When a calculation is launched, the machine and settings used are
stored with it, as the Launcher stores them, so **Reconnect** and the
Launcher afterwards show where it ran.

## Memory per core

When the input asks for more memory per core than a node of the machine
gives, the launch shows a warning, for example: "ORCA asks for 4000 MB per
core (%maxcore); the nodes of KebnekaiseAMD give 2500 MB". ECCE reads what a
node gives from the machine's job script header (a line
`#SBATCH --mem-per-cpu=2500M`) or else from the memory limit of the queue,
shared by the cores. It compares the memory setting of ORCA (memory per
core), Gaussian 16 (memory of the job, divided by the cores) and NWChem
(memory per process). The job is still submitted. Lower **Memory** in the
Theory Details, or choose a machine or queue that gives more memory per core.

## Why a calculation is skipped

- **not ready**: the calculation is already submitted or finished.
- **no machine stored**, or **machine "..." is not registered here**.
- **code ... is not registered on ...**: the chosen machine does not offer the
  code of the calculation. Register the code for the machine under **Tools >
  Register Machines...**, or choose another machine.
- **no run directory stored**: with **As set up** the calculation has none;
  with a machine, its profile has none.
- **no user name for ...**: ECCE does not know your login name on that machine.
  Fill it in under **Tools > Register Machines...**.
- **no core count stored**, or **no queue stored**.
- **waits for ...**: an MD study task takes its starting structure from
  the task before it, which has not completed yet. Launch it after that task
  has finished. Launching it alone from its editor only warns, and
  **Launch anyway** goes ahead.

If the machine's settings file has a queue manager entry that replaces the
default submit header and leaves out lines the job needs (for Slurm
`--partition`, `--time` or `--account`), Launch warns and names them.
**Launch anyway** goes ahead.

A machine set to staged launches cannot be used here; launch from the
Launcher. A failed submit leaves the calculation **Ready**, with the reason
in the Progress box and the run log.

ECCE sends a submit command once. If it gets no answer (the queue is slow, the
connection ends, or the answer cannot be read), the job may still be in the
queue. For Slurm and LSF, ECCE
then asks the queue for jobs named `submit__<calculation>` in the calculation's
run directory. If it finds exactly one, it takes that job id and carries on as
if the submit had answered. ECCE says that the job is not in the queue only when
the queue has given two complete answers without it, some seconds apart, and the
run directory has no output from it. Otherwise the
calculation stays **Ready** with the message "submitted? check the queue" and
what ECCE saw, for example that the job has already started. The next Launch, from here, the Launcher or `ecce-launch`, warns that it may
already be in the queue. Launch anyway goes ahead.

## From the command line

With ECCE running, calculations prepared outside the window can be launched
from a terminal:

    ecce-launch [--accept-large-qm] [on=MACHINE] [profile=NAME] [queue=QUEUE] [wall=H:MM] [procs=N] <calculation folder or URL>...

The Organizer submits them in one batch, with the same rules as Launch
Selected, and its tree shows the change at once. `on=` and `profile=` act as
**Launch on** and **Profile** do. `queue=` and `wall=` replace the stored
queue and wall time (`wall=1:30` is an hour and a half; a stored form such as
`0 1:30` also works), with or without `on=`. `procs=N` sets the number of cores; it must lie within
the queue's processor limits, otherwise the calculation is refused with that
reason. A calculation with no stored core count (one made by `ecce-series` from
a template that was never launched) needs `procs=` or `on=`: `on=` then uses
the core count set for that machine in Machine Preferences, and a note says
so. A folder inside the data folder is turned
into the calculation's address; with a data server, give the address.

When a setting was filled in or dropped, a line `name: note: ...` says so
before the result, for example `no queue stored: using debug` when the
machine's default queue replaced an empty one, or `machine X does not pass a
time limit: wall time 1:00 h is not applied` when the machine entry lacks the
time-limit option (Register Machines, Time limit), so the job runs without a
limit. A note never stops the launch. The same text appears in the Changed
column of the Launch Selected dialog.

One line is printed for each calculation as soon as it is submitted, either
`name: job id N` or `name: not launched: reason` (for example, a calculation
that is already submitted). The command waits for as long as the batch goes
on, however many calculations it holds; it gives up (exit status 4) only when
nothing has happened for 10 minutes.

**Ctrl-C** stops the batch: the calculation being submitted is finished, no
more are submitted, and the command names the calculations that were submitted
and those that were not. Jobs already submitted keep running. Pressing Ctrl-C
a second time leaves at once; the calculations that have no answer yet are
named, and should be checked in the Organizer before they are launched again.

The exit status is 0 only when every calculation was launched.
Without a running ECCE session the command says `ECCE is not running: start
ECCE first` and launches nothing. While a Launch Selected batch is submitting,
it asks to be run again later.

### Moving a queued calculation to another machine

    ecce-launch --move on=MACHINE <calculation folder or URL>...

moves a Submitted calculation whose job is still waiting in the queue: the
queued job is cancelled, and the calculation is submitted again on `on=`
under the same name, with its inputs and run log. The log gets the line
`moved from A to B, job N cancelled`. Before anything is cancelled, ECCE asks
the machine's queue about the job. If the job has started, has left the
queue, or the queue cannot be asked, the line says so and nothing changes.
Only Slurm machines are supported. The new submit is the one `ecce-launch`
makes, so the same notes appear. One line is printed for each calculation,
`name: job id N` or `name: not moved: reason`; the exit status is 0 only when
all were moved.

### Terminating from the command line

    ecce-terminate [--reason "text"] <calculation folder or URL>...

cancels submitted, running or waiting calculations the way **Run Mgmt >
Terminate Selected** does, without asking for confirmation. Calculations in
other states are refused by name, with their state. The reason, if given, is
shown as the calculation's run status reason. One line is printed for each
calculation, either `name: terminated, job id N, ...` or `name: not
terminated: reason`. After the cancel, ECCE looks on the machine for
programs still running in the calculation's run directory and stops them
(first asking them to stop, then forcing them after ten seconds). The rest
of the line says what it found: `no process left in the run directory`,
what it had to stop, or what is `still running` there. A queued job that
ran on a compute node other than the machine ECCE logs in to cannot be
checked from there; the line says so, and the queue system ends the
processes it tracks. The same text is shown in the Organizer's message
bar for **Terminate Selected**. The exit status is 0 only when every
calculation was terminated and nothing was left running.
Paths, URLs and the message without a running ECCE session are as for
`ecce-launch`.

### Reconnecting from the command line

    ecce-reconnect <calculation folder or URL>...

reconnects calculations the way **Run Mgmt > Reconnect Selected** does,
without asking for confirmation. A machine that needs a password asks for it
in the Organizer window, as the menu item does. One line is printed for each
calculation, either `name: reconnected, job id N` or `name: not reconnected:
reason`, for example when the calculation's state cannot be reconnected; the
exit status is 0 only when every calculation was reconnected. Paths, URLs and
the message without a running ECCE session are as for `ecce-launch`.

    ecce-reconnect <calculation folder or URL> jobid=N

attaches a job that is already in the queue to a **Ready** calculation, then
reconnects it. Use it when `ecce-launch` printed `submitted?` because the
answer to the submit was lost and the job is in the queue: look up its id
there (the job name and run directory are in the `submitted?` line), and
give it as `jobid=`. It takes one calculation only and refuses any state
other than Ready, and a calculation ECCE never prepared a run directory for.

### Fetching files from the run directory

    ecce-fetch [--list] <calculation folder or URL> [pattern ...]

copies files from the calculation's run directory on its compute machine into
the calculation's stored outputs, for a job whose automatic copy-back missed
them, for example cube or PDOS files. It works for a finished calculation as
well as a running one. The patterns are file-name patterns such as `*.cube`,
relative to the run directory; without any, `*.cube *.cub *.pdos` are
fetched. A file already stored under the same name is replaced.

`--list` only lists the run directory and stores nothing. The login is the one
Reconnect uses, so a machine that needs a password asks for it in the
Organizer window. One line is printed for each file, `name: fetched (N
bytes)`, for a pattern that matched nothing `pattern: no file matched`, and
`name: not fetched: reason` when nothing could be fetched; the exit status is
0 when at least one file was fetched (or listed) and nothing was refused. Paths, URLs and the message
without a running ECCE session are as for `ecce-launch`.

### Putting files into the run directory and running a command there

    ecce-remote put [--force] [--to FOLDER] <calculation> <file> ...
    ecce-remote run [--force] [--timeout SECONDS] <calculation> -- <command> [arg ...]

`put` copies local files into the calculation's run directory on its compute
machine; `run` runs a command there and prints its output and error output
unchanged, with its exit code as the exit status (60 s time limit, 124 when it
is reached). Both use the login Reconnect uses and act only inside the run
directory: a path with `..`, an absolute path or a symbolic link that leads
out is refused. A file is not replaced, and a job that is still running is not
touched, unless you add `--force`. Each request is added to the calculation's
run log. Other refusals exit 65 with the reason on the error output.

The same on a machine registered in ECCE, not in a calculation:

    ecce-machine-put [--force] [--mkdir] <machine> <file> ... <directory>
    ecce-machine-run [--timeout SECONDS] <machine> <command> [arg ...]

(also `ecce-remote put --machine <machine> ...` and `ecce-remote run --machine
<machine> -- ...`). `ecce-machine-put` puts the files in the directory on the
machine, which must exist unless you add `--mkdir`; a file is replaced only
with `--force`. `ecce-machine-run` runs the command in your home directory
there. Both use the login ECCE already holds and each use is added to
`~/.ECCE/machine_remote.log`.

## Scripted large ECCE-QM launches

The stand-alone Launcher asks **Large ECCE-QM calculation** in a wx modal
dialog. Its `ECCE_LAUNCHER_SCRIPT` hook accepts `answer yes` after
`launch` (or `sizecheck`) to choose **Launch anyway**; `answer cancel`
keeps the calculation Ready. `answer ok` and `answer no` handle other
wx modal dialogs. Commands run in order, including while a dialog is open.

`ecce-launch --accept-large-qm CALCULATION` explicitly accepts the size
warning. The Organizer's batch submission already proceeds without this
question, including when the option is omitted. `ecce-launch --help` lists
the option. This does not change the calculation's resource settings.
