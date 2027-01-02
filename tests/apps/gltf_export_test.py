#!/usr/bin/env python3
"""
glTF export of the 3-D view (File > Export glTF Scene (.glb)...): the water
HOMO written by the script command "gltf <file.glb>" and by the menu item
must be a valid binary glTF 2.0 file: header magic, version and length, a
JSON chunk then a BIN chunk, JSON that parses, every bufferView and accessor
inside the buffer, min/max on every POSITION that match the data, indices in
range, unit normals; and hold what the view shows: 3 atom nodes (O1, H2, H3)
with the shared sphere, 2 bond nodes of two half cylinders each, at least one
surface mesh, and two materials for the two lobes.  When `blender` is on the
PATH the file is also imported headless.

Same installed tree and isolation as saveimage_test.py (ECCE_TEST_HOME,
ECCE_TEST_WRAPPERS).  Exit 77 (skip) without them.  The file from the script
command is kept in <ECCE_TEST_HOME>/../gltf-export/water-homo.glb.
"""

import json
import math
import os
import re
import shutil
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import fixture    # noqa: E402
import run_tests  # noqa: E402
from ecceqm_builder_test import installLocal   # noqa: E402

CALCS = {"water": os.path.join(HERE, "fixtures", "calc-water-opt")}
SCENE = """windowsize 900 700
viewall
moselect 5
mopanel compute
hold 2
gltf {out}/water-homo.glb
menu File|Export glTF Scene (.glb)...
menu File|Export Structure...
"""

SIZES = {5120: 1, 5121: 1, 5122: 2, 5123: 2, 5125: 4, 5126: 4}
FORMAT = {5120: "b", 5121: "B", 5122: "h", 5123: "H", 5125: "I", 5126: "f"}
COMPONENTS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def readGlb(path):
    """(json dict, bin bytes, problems) of a .glb file."""
    p = []
    data = open(path, "rb").read()
    if len(data) < 28:
        return None, b"", ["file is %d bytes" % len(data)]
    magic, version, length = struct.unpack_from("<III", data, 0)
    if magic != 0x46546C67:
        p.append("magic %08x is not glTF" % magic)
    if version != 2:
        p.append("version %d" % version)
    if length != len(data):
        p.append("header length %d, file %d bytes" % (length, len(data)))
    jlen, jtype = struct.unpack_from("<II", data, 12)
    if jtype != 0x4E4F534A:
        p.append("first chunk is not JSON (%08x)" % jtype)
    if jlen % 4:
        p.append("JSON chunk length %d is not a multiple of 4" % jlen)
    try:
        doc = json.loads(data[20:20 + jlen].decode("utf-8"))
    except ValueError as e:
        return None, b"", p + ["JSON does not parse: %s" % e]
    at = 20 + jlen
    if at + 8 > len(data):
        return doc, b"", p + ["no BIN chunk"]
    blen, btype = struct.unpack_from("<II", data, at)
    if btype != 0x004E4942:
        p.append("second chunk is not BIN (%08x)" % btype)
    if blen % 4:
        p.append("BIN chunk length %d is not a multiple of 4" % blen)
    if at + 8 + blen != len(data):
        p.append("chunks end at %d, file at %d" % (at + 8 + blen, len(data)))
    return doc, data[at + 8:at + 8 + blen], p


def accessorValues(doc, binary, i):
    a = doc["accessors"][i]
    v = doc["bufferViews"][a["bufferView"]]
    n = COMPONENTS[a["type"]]
    size = SIZES[a["componentType"]]
    stride = v.get("byteStride", n * size)
    start = v.get("byteOffset", 0) + a.get("byteOffset", 0)
    fmt = "<%d%s" % (n, FORMAT[a["componentType"]])
    return [struct.unpack_from(fmt, binary, start + k * stride) for k in range(a["count"])]


def validate(doc, binary):
    p = []
    if doc.get("asset", {}).get("version") != "2.0":
        p.append("asset.version is %r" % doc.get("asset", {}).get("version"))
    buffers = doc.get("buffers", [])
    if len(buffers) != 1 or "uri" in buffers[0] or buffers[0]["byteLength"] > len(binary):
        p.append("buffers %r for a BIN chunk of %d bytes" % (buffers, len(binary)))
        return p
    for i, v in enumerate(doc.get("bufferViews", [])):
        if v.get("buffer") != 0 or v.get("byteOffset", 0) + v["byteLength"] > buffers[0]["byteLength"]:
            p.append("bufferView %d out of the buffer" % i)
        if v.get("byteOffset", 0) % 4:
            p.append("bufferView %d is not 4-byte aligned" % i)
    views = doc.get("bufferViews", [])
    for i, a in enumerate(doc.get("accessors", [])):
        if not 0 <= a.get("bufferView", -1) < len(views):
            p.append("accessor %d: bufferView %r" % (i, a.get("bufferView")))
            continue
        v = views[a["bufferView"]]
        n, size = COMPONENTS[a["type"]], SIZES[a["componentType"]]
        stride = v.get("byteStride", n * size)
        end = a.get("byteOffset", 0) + (a["count"] - 1) * stride + n * size
        if a["count"] < 1 or end > v["byteLength"]:
            p.append("accessor %d (%d x %s) runs past its bufferView" % (i, a["count"], a["type"]))
    if p:
        return p
    nacc, nmat, nmesh = len(doc["accessors"]), len(doc.get("materials", [])), len(doc.get("meshes", []))
    for mi, m in enumerate(doc.get("meshes", [])):
        for prim in m["primitives"]:
            att = prim["attributes"]
            if not all(0 <= x < nacc for x in att.values()) or \
                    not 0 <= prim.get("material", 0) < max(nmat, 1):
                p.append("mesh %d refers outside accessors/materials" % mi)
                continue
            pos = doc["accessors"][att["POSITION"]]
            if "min" not in pos or "max" not in pos:
                p.append("mesh %d POSITION has no min/max" % mi)
            else:
                vals = accessorValues(doc, binary, att["POSITION"])
                for k in range(3):
                    lo, hi = min(x[k] for x in vals), max(x[k] for x in vals)
                    tol = 1e-4 * max(1.0, abs(lo), abs(hi))
                    if abs(lo - pos["min"][k]) > tol or abs(hi - pos["max"][k]) > tol:
                        p.append("mesh %d POSITION min/max %s %s, data %g %g" %
                                 (mi, pos["min"], pos["max"], lo, hi))
                        break
            if "NORMAL" in att:
                bad = [x for x in accessorValues(doc, binary, att["NORMAL"])
                       if abs(math.sqrt(sum(c * c for c in x)) - 1) > 1e-3]
                if bad:
                    p.append("mesh %d: %d normals are not unit length" % (mi, len(bad)))
                if doc["accessors"][att["NORMAL"]]["count"] != pos["count"]:
                    p.append("mesh %d: NORMAL and POSITION counts differ" % mi)
            if "indices" in prim:
                idx = [x[0] for x in accessorValues(doc, binary, prim["indices"])]
                if idx and max(idx) >= pos["count"]:
                    p.append("mesh %d: index %d of %d vertices" % (mi, max(idx), pos["count"]))
                if len(idx) % 3:
                    p.append("mesh %d: %d indices" % (mi, len(idx)))
            elif pos["count"] % 3:
                p.append("mesh %d: %d vertices without indices" % (mi, pos["count"]))
    nodes = doc.get("nodes", [])
    for i, nd in enumerate(nodes):
        if "mesh" in nd and not 0 <= nd["mesh"] < nmesh:
            p.append("node %d: mesh %d" % (i, nd["mesh"]))
        if any(not 0 <= c < len(nodes) for c in nd.get("children", [])):
            p.append("node %d: child out of range" % i)
        if "rotation" in nd and abs(math.sqrt(sum(c * c for c in nd["rotation"])) - 1) > 1e-4:
            p.append("node %d: rotation is not a unit quaternion" % i)
    if not doc.get("scenes") or any(not 0 <= n < len(nodes) for n in doc["scenes"][0]["nodes"]):
        p.append("no scene, or a scene node out of range")
    return p


def content(doc):
    """(problems, summary) of what the water HOMO scene holds."""
    p = []
    nodes = doc["nodes"]
    group = {nd.get("name"): nd for nd in nodes if "children" in nd}
    atoms = [nodes[c] for c in group.get("Atoms", {}).get("children", [])]
    bonds = [nodes[c] for c in group.get("Bonds", {}).get("children", [])]
    surfaces = [nodes[c] for c in group.get("Surfaces", {}).get("children", [])]
    names = sorted(a.get("name", "") for a in atoms)
    if names != ["H2", "H3", "O1"]:
        p.append("atom nodes %s, not O1 H2 H3" % names)
    sphereAcc = {doc["meshes"][a["mesh"]]["primitives"][0]["attributes"]["POSITION"]
                 for a in atoms if "mesh" in a}
    if len(sphereAcc) != 1:
        p.append("the atoms do not share one sphere (%d position accessors)" % len(sphereAcc))
    for a in atoms:
        s = a.get("scale", [0, 0, 0])
        if not (0.1 < s[0] < 2.5 and s[0] == s[1] == s[2]):
            p.append("atom %s scale %s" % (a.get("name"), s))
    if len(bonds) != 2 or any(len(b.get("children", [])) != 2 for b in bonds):
        p.append("bond nodes %s" % [(b.get("name"), len(b.get("children", []))) for b in bonds])
    elif sorted(b["name"] for b in bonds) != ["O1-H2", "O1-H3"]:
        p.append("bond names %s" % sorted(b["name"] for b in bonds))
    meshes = [doc["meshes"][s["mesh"]] for s in surfaces if "mesh" in s]
    if not meshes:
        p.append("no surface mesh")
    mats = {prim["material"] for m in meshes for prim in m["primitives"]}
    if len(mats) < 2:
        p.append("%d material(s) for the surface, not one per lobe" % len(mats))
    blend = [doc["materials"][m].get("alphaMode", "OPAQUE") for m in sorted(mats)]
    root = doc["scenes"][0]["nodes"][0]
    summary = "%d atoms, %d bonds, %d surface meshes, surface materials %s, root %s, camera %s" % (
        len(atoms), len(bonds), len(meshes), blend, nodes[root].get("name"),
        "yes" if doc.get("cameras") else "no")
    return p, summary


def blenderImport(path):
    """None when blender is not installed, else (ok, text)."""
    exe = shutil.which("blender")
    if not exe:
        return None
    expr = ("import bpy; bpy.ops.wm.read_factory_settings(use_empty=True); "
            "r = bpy.ops.import_scene.gltf(filepath=%r); "
            "print('GLTF_BLENDER', r, len(bpy.data.objects), len(bpy.data.meshes), "
            "len(bpy.data.materials))" % path)
    try:
        out = subprocess.run([exe, "-b", "--factory-startup", "--python-expr", expr],
                             capture_output=True, text=True, timeout=300)
    except (OSError, subprocess.TimeoutExpired) as e:
        return False, "blender did not run: %s" % e
    line = [l for l in (out.stdout + out.stderr).splitlines() if l.startswith("GLTF_BLENDER")]
    if not line or "FINISHED" not in line[0]:
        return False, "blender import failed: %s" % (out.stdout + out.stderr)[-1500:]
    return True, line[0]


def checkFile(path, tag, results):
    if not os.path.exists(path):
        results.fail(tag, "%s was not written" % path)
        print("FAIL  %s: not written" % tag)
        return None
    doc, binary, p = readGlb(path)
    if doc is not None and not p:
        p += validate(doc, binary)
    summary = ""
    if doc is not None and not p:
        more, summary = content(doc)
        p += more
    print("%s  %s (%d bytes)%s%s" % ("ok  " if not p else "FAIL", tag, os.path.getsize(path),
                                     ": " + summary if summary else "",
                                     "" if not p else ": " + "; ".join(p)))
    if p:
        results.fail(tag, "; ".join(p))
    return doc


def main():
    def checkApp(display, name, results, verbose=False):
        folder = os.path.join(fixture.stateDir(), "gltf-localdata")
        urls = installLocal(folder, CALCS)
        os.environ["ECCE_LOCAL_DATA"] = folder
        restore = fixture.settleUpgradeNotices()
        try:
            out = os.path.join(folder, "out")
            menu = os.path.join(folder, "menu")
            os.makedirs(out, exist_ok=True)
            os.makedirs(menu, exist_ok=True)
            scene = os.path.join(folder, "scene")
            with open(scene, "w") as h:
                h.write(SCENE.format(out=out))
            result = apps.run(display, "builder", args=("-context", urls["water"]),
                              windowTimeout=240, settle=300,
                              env={"ECCE_OPEN_PANEL": "MOs",
                                   "ECCE_VIEWER_SCENE": scene,
                                   "ECCE_VIEWER_SCENE_OUT": out,
                                   "ECCE_VIEWER_SCENE_HOLD": "5",
                                   "ECCE_EXPORT_DIALOG_ANSWER": menu})
            log = result.log or ""
            for l in log.splitlines():
                if "BUILDER: gltf" in l or "glTF" in l or "EXPORT dialog" in l or \
                        "ECCE_VIEWER_SCENE:" in l or "menu File" in l:
                    print("      " + l.strip())
            if "FAIL" in log and re.search(r"FAIL.*(gltf|menu)", log):
                results.fail("gltf_script", "a scene command failed")
                print("\n".join(l for l in log.splitlines() if "SCENE" in l or "FAIL" in l)[-2000:])
            path = os.path.join(out, "water-homo.glb")
            doc = checkFile(path, "gltf script command", results)
            menus = [f for f in os.listdir(menu) if f.endswith(".glb")]
            mdoc = checkFile(os.path.join(menu, menus[0]) if menus else os.path.join(menu, "none.glb"),
                             "gltf menu item", results)
            # The same route for an older item, for comparison only.
            print("      menu File|Export Structure... wrote: %s" %
                  ([f for f in os.listdir(menu) if not f.endswith(".glb")] or "nothing"))
            if result.crashed or result.returncode not in (None, 0):
                print("      builder ended with %s" % result.returncode)
            if doc and mdoc and [n.get("name") for n in doc["nodes"]] != \
                    [n.get("name") for n in mdoc["nodes"]]:
                results.fail("gltf_menu", "the menu item wrote another scene than the script command")
            if os.path.exists(path):
                home = os.environ.get("ECCE_TEST_HOME")
                if home:
                    keep = os.path.join(os.path.dirname(os.path.abspath(home)), "gltf-export")
                    os.makedirs(keep, exist_ok=True)
                    shutil.copy(path, keep)
                b = blenderImport(path)
                if b is None:
                    print("      blender: not installed, import not tried")
                else:
                    print("%s  blender import: %s" % ("ok  " if b[0] else "FAIL", b[1]))
                    if not b[0]:
                        results.fail("gltf_blender", b[1])
        finally:
            restore()
            os.environ.pop("ECCE_LOCAL_DATA", None)

    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "builder"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
