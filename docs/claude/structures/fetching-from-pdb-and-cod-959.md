---
type: pitfall
title: "The COD drops connections and has no row limit; the PDB answers 'nothing' with 204 (#959)"
area: structures
paths:
  - scripts/ecce_fetch_structure.py
  - src/apps/builder/StructureFetchDialog.C
  - tests/fetch/fetch_test.py
issues: [959]
---
# Structures from the PDB and the COD

- **The COD closes about half of its connections** (reset, or no answer after
  the handshake; seen on several searches in a row). One failure says nothing
  about the network, so a request is tried four times within its time limit,
  and the first try gets only half of the time because some just hang.
- **The COD's `result?format=json` has no row limit** and a common word gives
  thousands of rows of 1 to 2 kB. The program stops reading when it has enough,
  so the total is not known (-1), and the cut-off JSON is read object by object.
- The COD wants the formula in Hill order with blanks (`C10 H10 Fe`); the PDB's
  chemical search wants it without. `--only` is `strictmin` = `strictmax`.
- **The PDB search answers "no hits" with HTTP 204 and no body**, not an empty
  list. Titles and citations come from a second request (`data.rcsb.org`).
- An assembly file (`1CRN-assembly1.cif`) names copied chains `A-2`;
  `MmcifIO` maps them to one-character chains.
- Source, citation and licence are comments at the top of the file, after a
  `#\#CIF_` line if there is one: that has to stay first.
- `ECCE_FETCH_SERVER=http://host:port` sends all requests there with the path
  unchanged; the tests use it, so they need no network.
- In the dialog the list goes through a file (`--out`), since a long answer
  fills the pipe and the program then never ends.
- `Builder::updateReadOnly` walks only the top level of each menu. An item in a
  submenu listed in `p_readOnlyDisabledIds` stays enabled unless named there.
