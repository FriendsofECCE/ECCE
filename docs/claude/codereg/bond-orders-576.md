---
type: map
title: "Bond orders: BONDORDER is a table on TablePanel; ORCA and Gaussian 16 read the whole output for the distances"
area: codereg
section: "How a property gets from disk into the Properties menu"
paths: ["src/qm/charges.cpp", "src/xtb/gfn2.cpp", "scripts/parsers/eccese.desc", "tests/xtb/bond_orders_test.py", "scripts/parsers/bondorders.py", "scripts/parsers/orca.bondorder", "scripts/parsers/gaussian-16.bondorder", "scripts/parsers/ecceqm.parse", "src/apps/builder/TablePanel.C", "tests/parsers/bond_orders_test.py"]
issues: [576]
---
The printed Mayer tables have no coordinates, so ORCA and Gaussian 16 read the
whole output through a `File=` entry, parsed at the end of the job. The monitor
takes one entry per file and rejects the whole `.desc` on a second, so the key
shares the scan's entry and `<code>.wholeout` runs both scripts; add further
whole-output parsers there. TablePanel hides row labels; `BONDORDER` is on its
list of keys whose labels become a column. ECCE-SE writes ECCE-QM's block from its last single
point only (`Options::bondOrders`); `eccese.desc` needs its own copy of the entry. Keep the line numbers of `orca.desc`:
`orca_port_test.py` names its recorded cases by them.
