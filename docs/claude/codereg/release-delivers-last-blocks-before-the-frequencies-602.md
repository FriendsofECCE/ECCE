---
type: map
title: "Release=<pattern>: a Frequency=last block is delivered before a long later stage (#602)"
area: codereg
paths: [scripts/eccejobmonitor, scripts/eccejobmonitor.pl, scripts/parsers/orca.desc, scripts/parsers/gaussian-16.desc, scripts/parsers/nwchem.desc, tests/parsers/monitor_release_test.py]
issues: [602]
---
When a live monitor reads a line matching an entry's `Release=`, the block
that `Frequency=` holds back is delivered at once, with a file position as its
bookmark. It stays buffered and is sent again at the end of the job, so the
end sends the same blocks in the same order as without the key. Import and
reparse ignore the key. All entries of one parse type take the same pattern.

- Inside an open block the delivery waits for that block's end. Gaussian's
  `[NULL1]` begins on the Release line itself and swallows the frequency step,
  so the release comes before the line is matched against `Begin`.
- ORCA prints the moments only after the response equations; they are released
  at `SCF HESSIAN`, the orbitals and charges at `OPTIMIZATION RUN DONE`.
- Gaussian's MO coefficients and orbital energies come from `fort.7` at the
  end of the job; `Release=` does nothing for a `File=` entry.
- NWChem's `ecce_print` trace ends the optimisation with `task_optimize%end%exit%`;
  everything its molecular orbital, occupation and symmetry entries hold is
  released there.
- ECCE-QM writes the optimised structure's results first (`write_text_output`
  with `more_follows`), then `progress freq` starts the frequencies and the
  release is on that line; `write_frequency_tail` adds the frequency blocks and
  a later `wall_seconds`.
