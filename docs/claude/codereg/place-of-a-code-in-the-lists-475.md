---
type: rule
title: "The place of a code in ECCE's lists is its <ListPlace>, not a name in C++ (#475)"
area: codereg
section: "Code packs"
paths: ["include/dsm/ListPlace.H", "include/dsm/CodeEntry.H", "src/dsm/xml/ResourceType.C", "src/dsm/xml/ResourceDescriptor.C", "src/dsm/xml/CodeChoice.C", "src/apps/organizer/WorkflowSteps.C", "src/apps/organizer/CalcMgr.C", "src/apps/calced/CalcEd.C", "data/client/config/ResourceDescriptor.xml", "data/client/config/ResourceDescriptorRxn.xml", "packs/LAMMPS/resource.xml", "tests/packs/list_order_test.py"]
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
| `workflow` | code buttons of a workflow, New in Another Code, New Calculation from a conformer | `ecceCalculation` types a workflow holds, without `noWorkflow` |
| `preferences` | Preferences > Codes | codes a project holds, without `noPreferences` |

The `list=` entries exist because the four lists had four different orders
when the names stood in C++, and nothing was to move. To give all lists one
order, delete them. A new code needs the plain entry only.

Register Machines is alphabetical, codes with a program first. Launcher (the
machines of one code) and the import dialog (one file) list no codes.
`<SortPriority>` is something else: the order of rows in the Organizer's tree.

A pack's `<ListPlace>` works like ECCE's own. `packs_list_order` compares the
orders with a stored list; it compiles `ListPlace.H` alone, so it does not see
whether a window uses it.

What the lists say about the code is the `<CodeEntry>` after it
(`include/dsm/CodeEntry.H`), every attribute optional:

    <CodeEntry label="Gaussian 16" short="G16" colour="#b35c00" state="core"
               text="One line for Preferences > Codes."/>

`label` is the name in Preferences, `title` the one in the editor and Register
Machines, `short` the one on workflow buttons. **`short` is also stored**: step
names and recipe files hold it, so changing it breaks recipes. Default for all
three: the `applicationType`. `state="experimental"` adds the word in
Preferences. `noWorkflow="why"` and `noPreferences="why"` keep a code out of a
list. An MD study is a session, so it is never a step.

A row in Preferences also means the code can be hidden (#1049). `Codes.Offered`
records which rows existed when the user chose; a later code follows the
default (shown when registered). A choice without that record had the codes
with a `<ListPlace list="preferences">`, so do not give LAMMPS or a new code
one. A code without `<CodeEntry>` is a pack installed by hand: shown until
unticked. Test: `packs_code_entry`.

A user of 9.4-9.7 with no choice gets one stored once at start
(`CodeChoice::upgradeOnce`, record `Codes.Upgraded`): the default plus the
9.7.0 rows (`data/client/config/CodeUpgrade`) registered on a machine. The
sign of an earlier setup is `Organizer.ExampleSet`, not MyMachines, which an
administrator or a test may write before the first start. Test:
`apps_upgrade_97`.

Preferences > Codes does not follow the ListPlace order on screen: it groups
the rows by the type's `<Category>` element (#1556, `CodeEntry::category`,
order in `CodeEntry::categoryRank`), alphabetical within a group. It is an
element, not a `<CodeEntry>` attribute, because a `<CodeEntry>` makes a code
hidden until registered; retired packs get `Older versions` from
`build_pack.fragment`, so their default stays as it was. `known()` keeps the
ListPlace order (`packs_list_order` checks it).
