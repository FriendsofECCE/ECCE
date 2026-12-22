---
type: rule
title: "The place of a code in ECCE's lists is its <ListPlace>, not a name in C++ (#475)"
area: codereg
section: "Code packs"
paths: ["include/dsm/ListPlace.H", "src/dsm/xml/ResourceType.C", "src/dsm/xml/ResourceDescriptor.C", "src/dsm/xml/CodeChoice.C", "src/apps/organizer/WorkflowSteps.C", "src/apps/organizer/CalcMgr.C", "src/apps/calced/CalcEd.C", "data/client/config/ResourceDescriptor.xml", "data/client/config/ResourceDescriptorRxn.xml", "packs/LAMMPS/resource.xml", "tests/packs/list_order_test.py"]
issues: [475]
---
In the code's `<ResourceType>` (both descriptors, or the pack's `resource.xml`):

    <ListPlace group="solids" order="10"/>                every list
    <ListPlace list="editor" group="solids" order="30"/>  this list only

Groups, in order: `folders`, `quantum`, `semiempirical`, `solids`, `md`,
`tools`. No `order`: the end of its group. No entry, or an unknown group: the
end of `quantum`. An entry for one list without a group comes before every
type that has no entry for that list.

| list | where | what it takes besides the place |
|------|-------|--------------------------------|
| `new` | New menus, workflow and study toolbars (`getOfferedContains`) | `<Contains>` of the container; a separator between groups |
| `editor` | code bar of the Calculation Editor | codes with an `.edml` and an `ecceCalculation` type; a heading per group |
| `workflow` | code buttons of a workflow, New in Another Code, New Calculation from a conformer | the table in `WorkflowSteps.C` (label, colour) |
| `preferences` | Preferences > Codes | the table in `CodeChoice.C` (text, core or experimental) |

The `list=` entries exist because the four lists had four different orders
when the names stood in C++, and nothing was to move. To give all lists one
order, delete them. A new code needs the plain entry only.

Register Machines is alphabetical, codes with a program first. Launcher (the
machines of one code) and the import dialog (one file) list no codes.
`<SortPriority>` is something else: the order of rows in the Organizer's tree.

A pack's `<ListPlace>` works like ECCE's own. `packs_list_order` compares the
orders with a stored list; it compiles `ListPlace.H` alone, so it does not see
whether a window uses it.
