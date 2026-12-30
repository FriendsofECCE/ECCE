#!/usr/bin/env python3
"""List every executable and shared library in an unpacked ECCE package,
whose it is, and whether it carries a code signature (#1162, #1170).

    sign_inventory.py TREE [--manifest install_manifest.txt] [--source REPO]
                           [--out FILE]

TREE is an installed or unpacked package: the Windows staging tree or an
installed MSI, ECCE.app, or an unpacked .deb.  Files are recognised by
their magic bytes (PE, Mach-O, ELF), not by name.

"ours" means built from this repository: the file's name is in the CMake
install manifest when one is given (CMake installs no third-party binary),
otherwise its stem matches a CMake target in the source tree.  Only those
may be signed through SignPath (#933); every third-party file that is
unsigned has to go (static link, our own build, or a signed upstream).

Signature: PE = the Security data directory is non-empty (an Authenticode
blob is present; it is not verified).  Mach-O = LC_CODE_SIGNATURE present,
"adhoc" when the signature has no CMS blob (codesign -s -), which Gatekeeper
and Smart-App-Control-like checks treat as unsigned.  ELF: not applicable.

Report only: the exit status is 0 whatever is unsigned; it is not a gate
yet (#1170 wants one once the third-party count is driven down).
"""

import argparse
import os
import re
import struct
import sys

# ---------------------------------------------------------------- formats

MACHO_MAGICS = {
    b"\xfe\xed\xfa\xce": (">", False), b"\xce\xfa\xed\xfe": ("<", False),
    b"\xfe\xed\xfa\xcf": (">", True), b"\xcf\xfa\xed\xfe": ("<", True),
}
LC_CODE_SIGNATURE = 0x1D
CSMAGIC_EMBEDDED_SIGNATURE = 0xFADE0CC0
CSSLOT_SIGNATURESLOT = 0x10000
MH_KINDS = {1: "object", 2: "exe", 6: "dylib", 8: "bundle"}


def _pe(data):
    """(kind, signature) of a PE image, or None when it is not one."""
    if len(data) < 0x40 or data[:2] != b"MZ":
        return None
    off = struct.unpack_from("<I", data, 0x3C)[0]
    if off + 24 > len(data) or data[off:off + 4] != b"PE\0\0":
        return None
    chars = struct.unpack_from("<H", data, off + 22)[0]
    kind = "dll" if chars & 0x2000 else "exe"
    opt = off + 24
    if opt + 2 > len(data):
        return kind, "unsigned"
    magic = struct.unpack_from("<H", data, opt)[0]
    if magic == 0x10B:
        nrva_at, dirs = opt + 92, opt + 96
    elif magic == 0x20B:
        nrva_at, dirs = opt + 108, opt + 112
    else:
        return kind, "unsigned"
    if dirs + 5 * 8 > len(data):
        return kind, "unsigned"
    if struct.unpack_from("<I", data, nrva_at)[0] <= 4:
        return kind, "unsigned"
    # Directory 4 holds a file offset (not an RVA) and size of the
    # WIN_CERTIFICATE table.
    _, size = struct.unpack_from("<II", data, dirs + 4 * 8)
    return kind, "signed" if size else "unsigned"


def _macho_thin(data, base=0):
    """(kind, signature) of one Mach-O image starting at base."""
    end, wide = MACHO_MAGICS[bytes(data[base:base + 4])]
    filetype, ncmds = struct.unpack_from(end + "II", data, base + 12)[0:2]
    kind = MH_KINDS.get(filetype, "macho")
    p = base + (32 if wide else 28)
    for _ in range(ncmds):
        if p + 8 > len(data):
            break
        cmd, size = struct.unpack_from(end + "II", data, p)
        if cmd == LC_CODE_SIGNATURE:
            dataoff, datasize = struct.unpack_from(end + "II", data, p + 8)
            return kind, _cs_kind(data, base + dataoff, datasize)
        if size < 8:
            break
        p += size
    return kind, "unsigned"


def _cs_kind(data, at, size):
    """'signed' when the embedded signature has a non-empty CMS blob."""
    if at + 12 > len(data) or size < 12:
        return "adhoc"
    magic, _, count = struct.unpack_from(">III", data, at)
    if magic != CSMAGIC_EMBEDDED_SIGNATURE:
        return "adhoc"
    for i in range(count):
        e = at + 12 + 8 * i
        if e + 8 > len(data):
            break
        slot, off = struct.unpack_from(">II", data, e)
        if slot == CSSLOT_SIGNATURESLOT and at + off + 8 <= len(data):
            blen = struct.unpack_from(">I", data, at + off + 4)[0]
            if blen > 8:
                return "signed"
    return "adhoc"


def _macho(data):
    head = bytes(data[:4])
    if head in MACHO_MAGICS:
        return _macho_thin(data)
    if head in (b"\xca\xfe\xba\xbe", b"\xca\xfe\xba\xbf") and len(data) >= 8:
        n = struct.unpack_from(">I", data, 4)[0]
        # Java class files share CAFEBABE; their "count" is a version >= 45.
        if not 0 < n < 30:
            return None
        wide = head[3] == 0xBF
        step = 32 if wide else 20
        kinds, sigs = set(), set()
        for i in range(n):
            e = 8 + i * step
            if e + step > len(data):
                return None
            if wide:
                off = struct.unpack_from(">Q", data, e + 8)[0]
            else:
                off = struct.unpack_from(">I", data, e + 8)[0]
            if bytes(data[off:off + 4]) not in MACHO_MAGICS:
                return None
            k, s = _macho_thin(data, off)
            kinds.add(k)
            sigs.add(s)
        # The weakest slice decides: one unsigned slice is unsigned.
        for s in ("unsigned", "adhoc", "signed"):
            if s in sigs:
                return "/".join(sorted(kinds)), s
    return None


def _elf(data):
    if len(data) < 18 or data[:4] != b"\x7fELF":
        return None
    end = "<" if data[5] == 1 else ">"
    etype = struct.unpack_from(end + "H", data, 16)[0]
    return {1: "object", 2: "exe", 3: "so"}.get(etype, "elf"), "n/a"


def classify(data):
    """(format, kind, signature) of a byte string, or None."""
    for fmt, fn in (("PE", _pe), ("Mach-O", _macho), ("ELF", _elf)):
        r = fn(data)
        if r:
            return (fmt,) + r
    return None


def read_binary(path):
    """The whole file when its magic says binary, else None."""
    try:
        with open(path, "rb") as f:
            head = f.read(4)
            if not (head[:2] == b"MZ" or head == b"\x7fELF"
                    or head in MACHO_MAGICS
                    or head in (b"\xca\xfe\xba\xbe", b"\xca\xfe\xba\xbf")):
                return None
            return head + f.read()
    except OSError:
        return None

# ---------------------------------------------------------------- owners

TARGET_RE = re.compile(
    r"^\s*(?:add_executable|add_library|ecce_app|ecce_fortran_app|"
    r"ecce_library)\s*\(\s*([A-Za-z0-9_.+-]+)", re.M)
OUTPUT_RE = re.compile(r"OUTPUT_NAME\s+([A-Za-z0-9_.+-]+)")
# foreach(_v a b:c ...) whose body makes a target named from the loop
# variable: ecce-copy, mddynamics and the like are defined that way.
FOREACH_RE = re.compile(r"^\s*foreach\s*\(\s*\w+\s+([^)]*)\)(.*?)endforeach",
                        re.M | re.S)
LOOP_TARGET_RE = re.compile(
    r"(?:add_executable|add_library|ecce_app|ecce_fortran_app)\s*\(\s*\$\{")


# Ours but not CMake targets: the macOS launcher ECCE.app/Contents/MacOS/ecce
# is compiled by packaging/macos/make-app.sh from launcher.m.
PACKAGING_OURS = {"ecce"}


def stem(name):
    """Name without extension, 'lib' prefix or version: libfoo.1.dylib -> foo."""
    n = name.lower()
    n = re.sub(r"\.(exe|dll|pyd|dylib|so|bundle)(\.[0-9.]+)?$", "", n)
    n = re.sub(r"(\.[0-9]+)+$", "", n)
    if n.startswith("lib"):
        n = n[3:]
    return n


def cmake_targets(src):
    names = set()
    for root, dirs, files in os.walk(src):
        dirs[:] = [d for d in dirs if not d.startswith((".", "build"))]
        for f in files:
            if f == "CMakeLists.txt" or f.endswith(".cmake"):
                try:
                    text = open(os.path.join(root, f), errors="replace").read()
                except OSError:
                    continue
                names.update(m.lower() for m in TARGET_RE.findall(text))
                names.update(stem(m) for m in OUTPUT_RE.findall(text))
                for items, body in FOREACH_RE.findall(text):
                    if LOOP_TARGET_RE.search(body):
                        names.update(i.split(":")[0].lower()
                                     for i in items.split()
                                     if not i.startswith(("$", "IN")))
    return names


def manifest_names(path):
    with open(path, errors="replace") as f:
        return {os.path.basename(l.strip().replace("\\", "/")).lower()
                for l in f if l.strip()}


def origin(rel, name):
    """Best guess at where a third-party file comes from."""
    r, n = rel.lower().replace("\\", "/"), name.lower()
    if "python" in r or n.endswith(".pyd") or "/site-packages/" in r:
        return "Python"
    if n.startswith(("wx", "libwx")):
        return "wxWidgets"
    if n.startswith("msys-") or "/usr/bin/" in r or r.startswith("usr/"):
        return "MSYS2 shell"
    if "mosquitto" in n:
        return "Mosquitto"
    if "/frameworks/" in r or n.endswith(".dylib"):
        return "Homebrew"
    if n.endswith(".dll"):
        return "MSYS2/MinGW"
    if n.endswith(".so") or ".so." in n:
        return "system"
    return "other"

# ---------------------------------------------------------------- main


def inventory(tree, ours_by_name=None, targets=None):
    rows = []
    for root, dirs, files in os.walk(tree):
        dirs.sort()
        for f in sorted(files):
            p = os.path.join(root, f)
            if os.path.islink(p):
                continue
            data = read_binary(p)
            if data is None:
                continue
            c = classify(data)
            if c is None:
                continue
            rel = os.path.relpath(p, tree).replace(os.sep, "/")
            if ours_by_name is not None:
                mine = f.lower() in ours_by_name
            else:
                mine = stem(f) in (targets or set())
            mine = mine or stem(f) in PACKAGING_OURS
            owner = "ours" if mine else "third-party"
            rows.append({"path": rel, "format": c[0], "kind": c[1],
                         "sig": c[2], "owner": owner,
                         "origin": "ECCE" if mine else origin(rel, f)})
    rows.sort(key=lambda r: (r["owner"] != "ours", r["sig"],
                             r["origin"], r["path"].lower()))
    return rows


def report(rows, out):
    out.write("%-8s  %-11s  %-12s  %-6s  %-9s  %s\n"
              % ("sig", "owner", "origin", "format", "kind", "path"))
    for r in rows:
        out.write("%-8s  %-11s  %-12s  %-6s  %-9s  %s\n"
                  % (r["sig"], r["owner"], r["origin"], r["format"],
                     r["kind"], r["path"]))
    out.write("\nSummary (%d binaries)\n" % len(rows))
    counts = {}
    for r in rows:
        k = (r["owner"], r["origin"], r["sig"])
        counts[k] = counts.get(k, 0) + 1
    for (owner, org, sig), n in sorted(counts.items()):
        out.write("  %5d  %-11s  %-12s  %s\n" % (n, owner, org, sig))
    bad = lambda r: r["sig"] in ("unsigned", "adhoc")
    ours_u = sum(1 for r in rows if r["owner"] == "ours" and bad(r))
    third_u = sum(1 for r in rows if r["owner"] != "ours" and bad(r))
    out.write("  unsigned or ad hoc: %d ours (can be signed), "
              "%d third-party (must go)\n" % (ours_u, third_u))
    out.write("Report only: exit status 0 whatever is unsigned "
              "(not a gate yet, #1170).\n")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("tree")
    ap.add_argument("--manifest", help="CMake install_manifest.txt")
    ap.add_argument("--source", default=os.path.join(
        os.path.dirname(os.path.abspath(__file__)), "..", ".."),
        help="repository root for CMake target names (default: this one)")
    ap.add_argument("--out", help="also write the report to this file")
    a = ap.parse_args(argv)
    if not os.path.isdir(a.tree):
        sys.stderr.write("sign_inventory: no such directory: %s\n" % a.tree)
        return 2
    names = targets = None
    if a.manifest and os.path.isfile(a.manifest):
        names = manifest_names(a.manifest)
        how = "install manifest %s" % a.manifest
    else:
        if a.manifest:
            sys.stderr.write("sign_inventory: no manifest %s, using CMake "
                             "target names\n" % a.manifest)
        targets = cmake_targets(a.source)
        how = "%d CMake target names" % len(targets)
    rows = inventory(a.tree, names, targets)
    sys.stdout.write("Binaries in %s (ours = %s)\n\n" % (a.tree, how))
    report(rows, sys.stdout)
    if a.out:
        os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
        with open(a.out, "w") as f:
            f.write("Binaries in %s (ours = %s)\n\n" % (a.tree, how))
            report(rows, f)
    return 0


if __name__ == "__main__":
    sys.exit(main())
