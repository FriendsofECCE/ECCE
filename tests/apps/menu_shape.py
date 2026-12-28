"""What the Organizer's right-click menus must look like (the menu redesign).

Hook answers are "ok|path|path..." with ">" inside a submenu and "~" before a
disabled path (treecontextmenu, tablecontextmenu); the tests compare the
exact paths, not substrings.
"""

FUKUI = "Fukui Calculations (N±1)"

# One calculation, tree and table alike.  Site Screening Results, Open the
# Original and the workflows to move into appear only where they apply.
CALC = [
    "Duplicate",
    "Duplicate with Final Geometry",
    "Follow-up Calculations",
    "Follow-up Calculations>Start from Final Orbitals",
    "Follow-up Calculations>" + FUKUI,
    "Run Control",
    "Run Control>Launch...",
    "Run Control>Reconnect...",
    "Run Control>Terminate",
    "Run Control>Reset for Rerun",
    "Run Control>Re-Parse Outputs",
    "Run Control>Shell in Run Directory",
    "Workflow",
    "Workflow>Make Workflow...",
    "Move or Copy",
    "Move or Copy>Cut",
    "Move or Copy>Copy",
    "Move or Copy>Paste",
    "Move or Copy>Move to...",
    "Move or Copy>Copy to...",
    "Rename",
    "Delete",
]

# Several calculations selected in the table.
SEVERAL = [
    "Compare Energies...",
    "New Calculations in Another Code...",
    "Run Control",
    "Run Control>Launch Selected...",
    "Run Control>Reconnect Selected...",
    "Run Control>Terminate Selected...",
    "Run Control>Re-Parse Outputs",
    "Workflow",
    "Workflow>Make Workflow from Selected...",
    "Move or Copy",
    "Move or Copy>Cut",
    "Move or Copy>Copy",
    "Move or Copy>Paste",
    "Move or Copy>Move to...",
    "Move or Copy>Copy to...",
    "Delete",
]

# A project or folder: the entries above New's own submenu.
FOLDER_TOP = ["New...", "Compare Energies...", "Paste", "Move or Copy",
              "Rename", "Delete"]


def entries(answer):
    """The paths of a hook answer, with the "~" of a disabled item kept."""
    parts = answer.split("|")
    return [p for p in parts[1:] if p]


def paths(answer):
    """The paths of a hook answer without the disabled marks."""
    return [p.lstrip("~") for p in entries(answer)]


def top(answer):
    return [p for p in paths(answer) if ">" not in p]


def shape_problems(answer, limit=10):
    """Why a calculation menu breaks the shape rules, [] when it keeps them."""
    out = []
    t = top(answer)
    if len(t) > limit:
        out.append("%d top-level entries (more than %d): %s" % (len(t), limit, t))
    nested = [p for p in paths(answer) if p.count(">") > 1]
    if nested:
        out.append("a submenu inside a submenu: %s" % nested)
    return out
