---
type: map
title: "The Builder's Refine runs a quick optimiser a pack declares in its <CodeEntry>: stand-in filter, argv[0], discard on change, scratch folder (#1616)"
area: codereg
section: "Code packs"
paths: ["packs/ECCE-SE/resource.xml", "packs/ECCE-SE/pack.txt", "include/dsm/CodeEntry.H", "src/dsm/xml/ResourceDescriptor.C", "src/apps/builder/BuilderRefine.C", "src/apps/builder/MiniPerTab.C", "include/viz/RefineCmd.H", "src/viz/sgcommands/RefineCmd.C", "tests/apps/builder_refine_test.py"]
issues: [1616]
---
The Builder knows no code name. A pack's `<CodeEntry>` carries `quickOptimiser`
(a command line with the words `{xyz}` `{out}` `{charge}` `{uhf}`),
`quickOptimiserName` and `quickOptimiserMaxZ`; `ResourceDescriptor::getQuickOptimiser()`
gives the first one.

- **The declaration is in resource.xml, not pack.txt.** pack.txt is not
  installed; resource.xml reaches the runtime in both `ECCE_CODE_PACKS` modes
  (`config/<pack>.xml`, or `data/client/config/codes/ECCE-SE.xml`). Changing
  the attributes needs a bump of `version` in pack.txt, as for any change to a
  pack's files. `tests/packs/code_entry_test.py` pins the attribute names.
- **Only a type the project holds counts.** A type no container holds is the
  stand-in of a pack that is not installed (data/client/config/missing-packs);
  `getQuickOptimiser` uses the same "offered" filter as `getCodes`, or Refine
  would be enabled with no program behind it.
- **argv[0] goes through `Spawn::tool`**: `$ECCE_HOME/bin/<name>`, else the name
  on PATH. The template is split on whitespace and whole words are replaced, so
  there is no shell and no quoting; the program runs with the scratch folder as
  its working directory, started only with `ewxExecute`.
- **The result is discarded if the structure changed meanwhile** (atom count,
  any coordinate, any element or the charge: the Build tool changes H to Cl
  in place, coordinates kept): Refine runs in the background and the Builder stays usable,
  and coordinates from a different structure must never land on this one. The
  script line is `BUILDER: refine discarded ...`.
- **Scratch folder**: `refine-*` under `Ecce::realUserPrefPath()/tmp`, removed
  when done, stopped or failed, and by the Builder's destructor. A process
  still running then is killed and detached; `RefineProcess::OnTerminate` is
  overridden, so wx no longer deletes it and the detached process deletes itself.
- Exit status 0 and 2 (not converged) give a result; the last frame of out.xyz
  is read. One undo step: `RefineCmd` is a `FragCloneCmd`, so redo just sets the
  stored coordinates again.
