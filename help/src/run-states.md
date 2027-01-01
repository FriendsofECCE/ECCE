# Run states

Every calculation has a run state. The Organizer shows it as a coloured
symbol in the **State** column and, by name, in the calculation's summary.
This page says what each state means and how a calculation gets into it.

When a calculation is **Incomplete**, **Monitor Error**, **System Error** or
**Waiting for Login**, selecting it shows the reason in the message area at
the bottom of the Organizer.

## Before the job

- **Created**: the calculation exists but has no input file yet, so it cannot
  be launched. The summary's **Not ready** row in the Organizer and the first
  note in the Calculation Editor say why. Orange balls in the structure are open
  bonds: in the Builder, close them with **Add H**, or select the balls and
  delete them, then save.
- **Ready**: the input file has been made and the calculation can be
  launched. A Ready calculation whose launch failed shows the reason.
  Moving atoms in the Builder and saving keeps a calculation Ready: all
  theory and runtype details are kept and the input file is made again with
  the new coordinates. Adding, deleting or replacing an atom, or changing the
  charge or multiplicity, makes it Created again: the Builder says what
  changed, and the Calculation Editor then puts the runtype details back at
  their defaults, because they can number atoms (scan coordinates, frozen
  atoms). Check the geometry constraints and fragment definitions too. An
  input file edited by hand is not made again; the Calculation Editor asks
  whether to keep it.

## While the job is on the machine

- **Submitted**: the job is in the queue of the compute machine and has not
  started. For a Slurm job, the message area (when the calculation is
  selected) and the summary's **Queue state** row say why it waits, in plain
  words, for example "waiting: no free resources yet; estimated start Fri 30
  Oct 14:20". A reason such as "the requested node type does not exist"
  means the job will not start until it is changed. The line disappears
  when the job starts.
- **Running**: the job runs, and ECCE follows its output. If the job has
  ended and the calculation still says Running, ECCE could not write to the
  calculation's folder or data server (disk full, no write permission, server
  not reachable). It tries for a minute; after that the job is read again at
  the next login, or at once with **Run Mgmt > Reconnect Job Monitoring**
  (**Reconnect Selected...** for several calculations).
- **Running?**: the job was running when ECCE last heard from it, and the
  connection to the machine is lost for the moment.
- **Waiting for Login**: ECCE stopped following the job (ECCE was closed,
  or the login to the machine lapsed). The job itself may still be running
  or may have finished. At the next login ECCE takes it up again; **Run
  Mgmt > Reconnect Job Monitoring** does it at once (**Reconnect Selected...**
  for several). See
  [Reconnect Selected](reconnect-selected.md).

## After the job

- **Completed**: the code finished normally. The output and the results
  are stored with the calculation.
- **Imported**: the calculation was read from the output of a job that ran
  elsewhere, as are the example calculations. See
  [Importing a calculation](importing-a-calculation.md).
- **Killed**: the job was cancelled by a user, with **Run Mgmt > Terminate
  Calculation...** (also in the right-click menu of a calculation or of a
  study task such as a GROMACS Equilibrate) or with the queue system's own
  cancel command on the machine. With several calculations selected in a project's table, **Run
  Mgmt > Terminate Selected...** terminates those that are submitted or
  running and leaves the others as they are.
- **Incomplete**: the job ended without a complete result, and what it
  produced is kept: the output, the results read from it and the files
  copied back. The reason names the cause, for example:
  - the code stopped without converging;
  - the code ended with an error or a nonzero exit status;
  - the code exited normally but printed no normal-termination line;
  - the output file did not exist when the job ended;
  - results could not be saved in the calculation, for example because the
    disk is full. The reason names them. Free some space, then **Run Mgmt >
    Reconnect Job Monitoring** reads the job's files again; the job need not
    be run again;
  - the queue system ended the job: out of memory, wall time reached, node
    failure or preemption. The reason quotes the queue system's message
    from its error file (for Slurm, `slurm.err` in Outputs). For a CP2K
    hybrid functional ended for out of memory, the reason also quotes CP2K's
    own HFX memory estimate (set the memory per rank, or fewer ranks per
    node).

  Apart from results that could not be saved, an Incomplete calculation is
  not an ECCE or machine fault. Change the
  input (more memory, more time, a better starting geometry) and run again.
- **Monitor Error**: ECCE's own job monitoring stopped with an error that
  it could not recover from. The job on the machine may have finished normally. **Run Mgmt >
  Reconnect Job Monitoring** reads its output again.
- **System Error**: the job disappeared from the machine without leaving an
  output file or a status file, and nobody cancelled it, or the compute
  machine reported an empty status (often a full disk). **Run Mgmt > Force
  State to Failed** also sets this state by hand.

## Changing a state by hand

**Run Mgmt > Reset State** sets an ended calculation to completed,
incomplete, imported or killed, for example after checking an output by
eye. **Run Mgmt > Reset for Rerun** returns an ended calculation to
**Ready** with the same input; **Run Mgmt > Reset for Restart** returns it to
**Ready** so that the input can be edited for a restart.

The dates in the summary are those of the job itself: **Start Date** when
the job script started on the machine, **Comp. Date** when it ended,
including after a later Reconnect.

## State icons on the tabs

In the single window, the tab of a calculation's Calculation Editor and the
tab of its Viewer show the same icon as the Run States strip, in place of the
coloured dot, and it changes when the state changes, also while only the
Viewer is open. The Organizer, a Builder
tab without a calculation and the other tools keep their dots.
