# NWChem MD parser fixtures

`md_dynamics.prp` and `md_energy.mdout` are NWChem 7.2.3 output
captured by `tests/launch/nwchem_md_walk_test.py --keep` on 2026-11-30.
The restart-history username is replaced with `test`; property data is unchanged.
The test uses the Structure Library's Cytidine, AMBER, SPC/E water, one
chloride ion and a 5 nm periodic box. It runs Prepare, 200 optimisation
steps, Energy and 500 dynamics steps with a 0.001 ps step, recording
properties every 100 steps. These settings exercise code paths; they
are not chemistry recommendations. The test contains the exact editor
commands and reports the generated input decks.

The `.prp` is replayed through the unmodified `nwchemmd.desc` header and
frame rules. The `.mdout` is the whole auxiliary file for its `File=` rule.
`nwchem_b_port_test.py` compares both with the original Perl, including the
`parseMD` file and every emitted property byte.

`h2o_freq_thermo_stray.nwout` is the existing `h2o_freq_thermo.nwout` plus
the literal bytes `c2 a0`, `Total Entropy = 999.999 cal/mol-K `, `ff`, `0a`.
The no-break space must prevent the entropy pattern from accepting that
decoy. The original Perl and Python must both emit the clean sibling's
values verbatim. Fixture provenance for the clean run is in the parent
fixtures README.
