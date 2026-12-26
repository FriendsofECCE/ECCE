"""
The set of codes to check, read straight out of ``data/client/cap/*.edml``.

There is deliberately no hand-maintained table of "which dialog goes with
which generator".  The ``.edml`` already is that table -- it names the theory
dialog, the runtype dialog, the input generator, and every
``<Theory category= name=>`` with its nested ``<runtype>`` list -- and it is
the file ECCE itself reads.  Deriving the suite's coverage from it means a
newly integrated code is checked the moment its ``.edml`` lands, with no
second list to forget to update, and a code whose ``.edml`` drifts from its
dialogs is caught by the same mechanism.
"""

import glob
import os
import re
import xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
CAP = os.path.join(REPO, "data", "client", "cap")
CODEREG = os.path.join(REPO, "scripts", "codereg")
PARSERS = os.path.join(REPO, "scripts", "parsers")


class Code(object):
    def __init__(self, path):
        self.edml = path
        self.name = os.path.splitext(os.path.basename(path))[0]
        text = open(path, errors="replace").read()
        # Several .edml files are not well-formed enough for a strict parse
        # (and XML comments there historically contained "--", see CLAUDE.md),
        # so read the few attributes needed with regexes rather than making
        # this suite's coverage hostage to that.
        self.theoryDialog = _attr(text, "theorydialog")
        self.runtypeDialog = _attr(text, "runtypedialog")
        gen = re.search(r"<InputGenerator>\s*([^<\s]+)", text)
        self.generator = gen.group(1) if gen else ""
        self.theories = _theories(text)
        self.itemKeys = sorted(set(
            re.findall(r'<item\s+key="([^"]+)"', text)))

    # -- resolved paths, or "" when the piece does not exist ---------------

    @property
    def theoryDialogPath(self):
        return _exists(CODEREG, self.theoryDialog)

    @property
    def runtypeDialogPath(self):
        return _exists(CODEREG, self.runtypeDialog)

    @property
    def generatorPath(self):
        return _exists(PARSERS, self.generator)

    @property
    def checkable(self):
        """Both halves of the dialog/generator pair exist on disk.

        Placeholder entries (``theorydialog="xxx"``) and the codes that are
        declared but not wired up are skipped -- ``CodeFactory::
        getFullySupportedCodes()`` would not offer them either.
        """
        return bool(self.theoryDialogPath and self.generatorPath)

    def categories(self):
        seen = []
        for category, _theory, _runtypes in self.theories:
            if category not in seen:
                seen.append(category)
        return seen

    def firstTheoryOf(self, category):
        for cat, theory, _runtypes in self.theories:
            if cat == category:
                return theory
        return ""

    def runtypesOf(self, category):
        found = []
        for cat, _theory, runtypes in self.theories:
            if cat == category:
                for runtype in runtypes:
                    if runtype not in found:
                        found.append(runtype)
        return found

    def __repr__(self):
        return "<Code %s>" % self.name


def _attr(text, attribute):
    match = re.search(attribute + r'="([^"]*)"', text)
    value = match.group(1) if match else ""
    # "xxx"/"yyy" are this tree's placeholders for a code with no dialog.
    return "" if value in ("", "xxx", "yyy") else value


def _exists(directory, name):
    if not name:
        return ""
    path = os.path.join(directory, name)
    return path if os.path.exists(path) else ""


def _theories(text):
    """[(category, name, [runtype, ...]), ...] in .edml order."""
    found = []
    for match in re.finditer(
            r'<Theory\s+category="([^"]+)"\s+name="([^"]+)"[^>]*>(.*?)</Theory>',
            text, re.S):
        runtypes = re.findall(r'<runtype[^>]*>\s*([^<]+?)\s*</runtype>',
                              match.group(3))
        found.append((match.group(1), match.group(2), runtypes))
    return found


def allCodes():
    return [Code(p) for p in sorted(glob.glob(os.path.join(CAP, "*.edml")))]


def packCodes():
    """Codes whose .edml lies in their pack's own folder, where
    Ecce::codeFile finds it; the dialogs of those are tested by the pack's
    own test."""
    return [Code(p) for p in sorted(glob.glob(os.path.join(REPO, "packs", "*", "cap", "*.edml")))]


def _defaultOn(switch, depth=0):
    """Whether a CMake option is on in a default build; its default may be
    another option."""
    text = open(os.path.join(REPO, "CMakeLists.txt"), errors="replace").read()
    m = re.search(r'option\(%s\s+"[^"]*"\s+(\S+?)\)' % switch, text)
    if not m or depth > 5:
        return False
    other = re.match(r"\$\{(\w+)\}$", m.group(1))
    return _defaultOn(other.group(1), depth + 1) if other else m.group(1) == "ON"


def switched():
    """Codes a build may leave out, by .edml name: {name: its "offer" switch
    in pack.txt}."""
    found = {}
    for spec in glob.glob(os.path.join(REPO, "packs", "*", "pack.txt")):
        m = re.search(r"^offer\s+(\w+)", open(spec, errors="replace").read(), re.M)
        if m:
            block = open(os.path.join(os.path.dirname(spec), "resource.xml"), errors="replace").read()
            for name in re.findall(r"<DescriptorFile>([^<]+)", block):
                found[os.path.splitext(name.strip())[0]] = m.group(1)
    return found


def notOffered():
    """Codes a default build keeps from the user, by .edml name."""
    return {name for name, switch in switched().items() if not _defaultOn(switch)}


def checkableCodes():
    return [c for c in allCodes() if c.checkable]
