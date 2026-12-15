"""Add Hydrogens under each global style, in both orders (#1443).

Shared by addh_structure_test (a PDB imported into the Builder) and
dock_setup_bonds_test (the calculation Docking set-up stored).  For every
style it saves three images: the style on the heavy atoms alone (noH), Add
Hydrogens then the style (post), the style then Add Hydrogens (pre).
Hydrogens that vanish under a style show as pre/post equal to noH.
Residue Wire and Cartoon draw a backbone trace and no atoms by design
(the heavy atoms are hidden too), so they are reported, not asserted.
"""
import os

STYLES = ["Wireframe", "Stick", "Ball And Stick", "Residue Wire", "Cartoon"]
NO_ATOMS = ("Residue Wire", "Cartoon")


def tag(style):
    return style.replace(" ", "")


def png(folder, name):
    return "saveimage %s 1 white" % os.path.join(folder, name + ".png")


def cases(opening, folder, prefix, styles=STYLES):
    """(script lines, case name) for every style and order."""
    out = []
    for st in styles:
        t = prefix + "-" + tag(st)
        out.append((opening + ["style " + st, "wait 4000", png(folder, t + "-noH"),
                               "addhydrogens", "wait 8000",
                               png(folder, t + "-pre"), "atomstyles", "quit"],
                    t + "-pre"))
        out.append((opening + ["addhydrogens", "wait 8000", "style " + st,
                               "wait 4000", png(folder, t + "-post"),
                               "atomstyles", "quit"], t + "-post"))
    return out


def read(folder, name):
    try:
        with open(os.path.join(folder, name + ".png"), "rb") as f:
            return f.read()
    except OSError:
        return None


def judge(folder, prefix, styles=STYLES):
    """Problems and a one-line report per style, from the saved images."""
    problems, lines = [], []
    for st in styles:
        t = prefix + "-" + tag(st)
        noh, pre, post = (read(folder, t + s) for s in ("-noH", "-pre", "-post"))
        if None in (noh, pre, post):
            problems.append("%s: an image is missing" % t)
            continue
        shown = {"pre": pre != noh, "post": post != noh}
        lines.append("%s: hydrogens change the picture pre=%s post=%s; "
                     "pre==post %s" % (t, shown["pre"], shown["post"], pre == post))
        if st not in NO_ATOMS:
            for k, v in shown.items():
                if not v:
                    problems.append("%s: hydrogens are not drawn (%s order)" % (t, k))
    return problems, lines
