---
type: map
title: "Upgrade from 9.7.0, before the code packs, and going back: what is compared, what 9.7.0 cannot read"
area: codereg
section: "Code packs"
paths: ["tests/packs/old_97.py", "tests/packs/upgrade_97_test.py", "tests/apps/upgrade_97_test.py", "src/dsm/xml/CodeChoice.C", "data/client/config/ResourceDescriptor.xml"]
issues: [475]
---
`packs_upgrade_97` runs the scripts of 9.7.0 (from its commit) and of this tree,
laid out as an installer does, on the same input: every input generator and
`gensub`. **A changed input needs a line in `INTENDED`** with the reason; run
`upgrade_97_test.py --every 1` before a release (about 6100 pairs, 5 minutes),
the default is a sample. Job scripts use `DIVERGENCES` of
`tests/parsers/gensub_parity_test.py`. It also compares resource types, theories,
run types, property keys and the rows that a choice made in 9.7.0 covers.
`apps_upgrade_97` starts the programs; with `ECCE_TEST_OLD_HOME` and
`ECCE_TEST_OLD_WRAPPERS` (an installed 9.7.0) it also goes back.

**Do not take away** a run type or theory a stored calculation can have: the
editor replaces one that its list lacks by another (`CalcEd::setRuntype`).

**An older ECCE on newer data**, read from the sources of 9.7.0:
- A calculation of a code it lacks (LAMMPS, ECCE-MD, ECCE-PW) is shown as a plain
  document (`ResourceDescriptor::getResourceType`); it cannot be opened. So were
  the calculations of Gaussian 09 and 03 in 9.7.0; with their packs they open.
- A run type it lacks (NEB and NEB-CI of ORCA and CP2K, the two-ends search of
  ECCE-QM) becomes another run type in its editor, and saving stores that.
- New keys (`launch_gpus`, `launch_gputype`, `inputfacts`, `Codes.Offered`, the
  GPU lines of `<machine>.Q`) are ignored.
- `Organizer.ExampleSet` differs, so each change of version tops up `Examples`.

**What a user of 9.7 sees of LAMMPS.** The shipped `siteconfig/Machines` lists it
(`dummy`, `localhost`), so it is offered at once, also beside a choice made in
9.7 (it had no row then). Where an administrator edited that file, dpkg keeps
the old one and LAMMPS stays hidden until registered or ticked. This computer is
registered with what is on the PATH only when it is not in `MyMachines` yet, so
LAMMPS on it needs **Find**. No message says any of this but the help page.
