---
type: map
title: "Bond orders: BONDORDER is a table on TablePanel; ORCA and Gaussian 16 read the whole output for the distances"
area: codereg
section: "How a property gets from disk into the Properties menu"
paths: ["src/qm/charges.cpp", "scripts/parsers/bondorders.py", "scripts/parsers/orca.bondorder", "scripts/parsers/gaussian-16.bondorder", "scripts/parsers/ecceqm.parse", "src/apps/builder/TablePanel.C", "tests/parsers/bond_orders_test.py"]
issues: [576]
---
The printed Mayer tables have no coordinates, so ORCA and Gaussian 16 have a
`File=` entry on the job output, parsed at the end of the job. TablePanel hides
row labels; `BONDORDER` is on its list of keys whose labels become a column.
New `.desc` entries of ORCA go at the end of the file: `orca_port_test.py`
names its recorded cases by the entry's line number.
