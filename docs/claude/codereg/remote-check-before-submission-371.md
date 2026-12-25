---
type: map
title: "<RemoteCheck>: a code's own input check on the compute machine, asked for by its launchpp"
area: codereg
paths: [scripts/parsers/gromacs.remotecheck, scripts/parsers/gromacs.launchpp, scripts/gensub, src/comm/commxt/Launch.C, src/dsm/xml/JCode.C]
issues: [371]
---
`gromacs.launchpp` prints `ECCE-REMOTE-CHECK` when it could not check here.
Launch then passes the EDML's `<RemoteCheck>` script to gensub (`-k`), which
writes `ecce-check.sh` (modules, setup, environment of the job, then the
script), and `Launch::checkInputRemotely` runs it between `moveFiles` and
`doLaunch`. `nextOperation` skips the step when it was not asked for.

- The environment must come from gensub: `gmx` on a cluster is often only
  there after `module load`, so a plain `which` over ssh says "missing".
- `ECCE-CHECK-READY` is printed after the environment lines. Without it a
  set-up that ended the script would pass for a refused input.
- The time limit ends the process group (`timeout`, else perl, else python3);
  ending only the shell leaves the program running on the login node.
- The check may not change the run directory: the job script moves the
  `__SLASH__` files itself, so the check works on links in `ecce-check.d`.
  A program that writes to a link changes the file behind it, so no link may have a name the check writes; for pdb2gmx,
  which names files after the chains, only force fields and `*.dat` are linked. `ecce-check.sh` removes all
  `ecce-check.*` files itself in a trap, also when the connection ends (SIGPIPE at its first `echo`).
- `MDPrep::runLaunchStep` shows no launch warnings, neither these nor those
  of the local check.
- **A Prepare (#1146).** The job rewrites the PDB before pdb2gmx, so the check must not run on the file as it is:
  `gromacs.launchpp` writes the rewritten file as `ecce-check.in` (first line: what to run, with the options) and Launch
  sends it with `ecce-check.sh`. Menus (`-ter`, `-asp`, `-glu`) and the names of capped ends need the force field's
  residues, which are only on the machine: `gmx_caps.py` holds the job's shell lines for them (`shell_functions`,
  `shell_menus`), gensub puts the same text into the job and, at `@@PDB2GMX_MENUS@@`, into the check.
  pdb2gmx prints its error before the rest of its output (stderr is not buffered) and counts residues within a chain:
  `launchpp` (`refused`) cuts the message out and says the number of the file. `launchpp -c` (Verify) removes the file again.
