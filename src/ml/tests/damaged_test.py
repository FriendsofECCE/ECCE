#!/usr/bin/env python3
"""Damaged and inconsistent models, and impossible structures: ecce-ml must
refuse each with one sentence and exit status 1.

    damaged_test.py ECCE_ML DATA               (ctest)
    damaged_test.py ECCE_ML DATA random N      N random one-byte changes of the
        pickle, each with the old and with a corrected checksum; for a program
        built with -fsanitize=address,undefined
"""
import io
import os
import pickletools
import random
import struct
import subprocess
import sys
import tempfile
import zipfile

program, data = (os.path.abspath(p) for p in sys.argv[1:3])
SILICON = open(os.path.join(data, "silicon.xyz")).read()
with open(os.path.join(data, "density.model"), "rb") as f:
    MODEL = f.read()
with zipfile.ZipFile(io.BytesIO(MODEL)) as z:
    PARTS = {i.filename: z.read(i) for i in z.infolist()}
ROOT = "density.model/"
PICKLE = PARTS[ROOT + "data.pkl"]
OPS = [(op.name, arg, at) for op, arg, at in pickletools.genops(PICKLE)]
failed = 0


def small_stack():
    import resource
    resource.setrlimit(resource.RLIMIT_STACK, (8 << 20, 8 << 20))


def run(folder, model, structure=SILICON, options=()):
    paths = [os.path.join(folder, n) for n in ("a.model", "a.xyz")]
    with open(paths[0], "wb") as f:
        f.write(model)
    with open(paths[1], "w") as f:
        f.write(structure)
    r = subprocess.run([program] + paths + ["--threads", "1"] + list(options), stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       timeout=120, preexec_fn=None if os.name == "nt" else small_stack)
    return r.returncode, r.stdout.decode("utf-8", "replace")


def refused(what, folder, model, reason, structure=SILICON):
    global failed
    code, text = run(folder, model, structure)
    good = code == 1 and "energy" not in text.split("\n")[0][:7] and reason in text and len(text.strip().split("\n")) == 1
    if structure is SILICON:
        good = good and "a.model" in text and "ownload it again" in text
    failed += not good
    print("%-4s %-34s %s" % ("ok" if good else "FAIL", what, "" if good else "%d %s" % (code, text[:300])))


def pack(changes, how=zipfile.ZIP_STORED):
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w", how) as z:
        for name, content in dict(PARTS, **changes).items():
            z.writestr(name, content)
    return out.getvalue()


def after(name, test):
    """Index of the first operation behind the string NAME that TEST accepts."""
    start = next(k for k, o in enumerate(OPS) if o[1] == name)
    return next(k for k in range(start + 1, len(OPS)) if test(OPS[k]))


def pickled(k, code):
    """The model with operation k of its pickle replaced."""
    return pack({ROOT + "data.pkl": PICKLE[:OPS[k][2]] + code + PICKLE[OPS[k + 1][2]:]})


def chars(s):
    return b"X" + struct.pack("<I", len(s)) + s


def exchanged(tensors, share=()):
    """A small file with other tensors of ones: {(name, which one): shape}.
    The names in SHARE get the first of them again, by reference."""
    new, cuts = {}, []
    for (name, which), shape in list(tensors.items()) + [(s, None) for s in share]:
        first = next(k for k, o in enumerate(OPS) if o[0] == "BINUNICODE" and o[1] == name)
        again = [k for k, o in enumerate(OPS) if o[0].endswith("BINGET") and o[1] == OPS[first + 1][1]]
        key = ([first] + again)[which]
        value = key + 2 if key == first else key + 1
        # A buffer is made by one call, a parameter by one more around it, each with an OrderedDict.
        calls = 2 if OPS[value][1] == 9 else 4
        end = [k for k in range(value, value + 60) if OPS[k][0] == "REDUCE"][calls - 1] + 1
        if shape is None:
            code = b"0j" + struct.pack("<I", 1000000)
        else:
            size, whole = 1, lambda v: b"\x8a\x08" + struct.pack("<q", v)
            strides = []
            for n in reversed(shape):
                strides.insert(0, min(size, 2**62))
                size *= n
            part = "ones%d" % len(new)
            code = (b"0ctorch._utils\n_rebuild_tensor_v2\n((" + chars(b"storage") + b"ctorch\nBoolStorage\n" + chars(part.encode()) +
                    chars(b"cpu") + b"K\1tQK\0(" + b"".join(map(whole, shape)) + b"t(" + b"".join(map(whole, strides)) + b"t\x89)tR")
            if not new:
                code += b"r" + struct.pack("<I", 1000000)
            new[ROOT + "data/" + part] = b"\1" * size
        cuts.append((OPS[end][2], code))
    pickle = PICKLE
    for at, code in sorted(cuts, reverse=True):
        pickle = pickle[:at] + code + pickle[at:]
    return pack(dict(new, **{ROOT + "data.pkl": pickle}), zipfile.ZIP_DEFLATED)


def weight(layer):
    """The number of the tensor "weight" of layer LAYER of the first radial network."""
    first = next(k for k, o in enumerate(OPS) if o[0] == "BINUNICODE" and o[1] == "weight")
    keys = [first] + [k for k, o in enumerate(OPS) if o[0].endswith("BINGET") and o[1] == OPS[first + 1][1]]
    at = next(k for k, o in enumerate(OPS) if o[1] == "layer0") if layer == 0 else after("layer0", lambda o: o[1] == "layer%d" % layer)
    return next(n for n, k in enumerate(keys) if k > at)


def values(name, *new):
    """The model with the first numbers of the tensor NAME replaced."""
    part = ROOT + "data/" + OPS[after(name, lambda o: o[0] == "BINUNICODE" and o[1].isdigit())][1]
    code = struct.pack("<%dd" % len(new), *new)
    return pack({part: code + PARTS[part][len(code):]})


def overlapping():
    """A directory that names the bytes of one entry two hundred times."""
    end = MODEL.rfind(b"PK\5\6")
    count, size, at = struct.unpack("<HII", MODEL[end + 10:end + 20])
    name, extra, comment = struct.unpack("<HHH", MODEL[at + 28:at + 34])
    entry = MODEL[at:at + 46 + name + extra + comment]
    size += 200 * len(entry)
    return MODEL[:at] + entry * 200 + MODEL[at:end] + struct.pack("<IHHHHIIH", 0x06054b50, 0, 0, count + 200, count + 200, size, at, 0)


def flipped(content, at):
    return content[:at] + bytes([content[at] ^ 1]) + content[at + 1:]


def number(o):
    return o[0] == "BININT1"


def crystal(second, line='Lattice="0 2.7 2.7 2.7 0 2.7 2.7 2.7 0"'):
    return "2\n%s\nSi 0 0 0\nSi %s\n" % (line, second)


def damaged(d):
    code, text = run(d, pack({}))
    assert code == 0 and "energy 1.6470832" in text, text  # packed again, but sound
    nan, inf = float("nan"), float("inf")
    shape = after("bessel_weights", lambda o: o[0] == "BINPERSID") + 2
    assert OPS[shape][1] == 6
    whole = pack({})
    weights = max(PARTS, key=lambda n: len(PARTS[n]))

    refused("truncated", d, MODEL[:-5000], "cannot be read")
    refused("half of it", d, MODEL[:len(MODEL) // 2], "cannot be read")
    refused("empty", d, b"", "too short")
    refused("one bit of a weight", d, flipped(whole, whole.index(PARTS[weights]) + 4006), "checksum")
    refused("one bit, compressed", d, flipped(MODEL, len(MODEL) // 2), "cannot be read")
    refused("overlapping entries", d, overlapping(), "overlap")
    for name, code in (("lists", b"]" * 400000 + b"a" * 399999), ("tuples", b")" + b"\x85" * 400000)):
        refused("nested " + name, d, pack({ROOT + "data.pkl": b"\x80\x02" + code + b"."}), "not a whole model")
    refused("nested without end", d, pack({ROOT + "data.pkl": b"\x80\x02" + b"]" * 3000000 + b"."}), "larger than any model")
    refused("5 radial functions, not 6", d, pickled(shape, b"K\5"), "radial network of layer 1")
    refused("tensor of negative size", d, pickled(shape, b"J\xff\xff\xff\xff"), "impossible size")
    refused("tensor longer than its data", d, pickled(shape, b"K\7"), "too short")
    for value in (b"K\5", b"K\0", b"J\xff\xff\xff\xff", b"J\0\0\0\x7f"):
        refused("multiplicity " + repr(value[1:]), d, pickled(after("irreps_in", number), value), "cannot be")
    degree = next(k for k in range(after("irreps_in", number) + 1, len(OPS)) if number(OPS[k]))
    refused("l of 100", d, pickled(degree, b"K\x64"), "l > 3")
    refused("l of -1", d, pickled(degree, b"J\xff\xff\xff\xff"), "impossible")
    for r in (-5.0, 0.0, 1e4, nan, inf):
        refused("cutoff radius %g" % r, d, values("r_max", r), "cutoff radius")
    refused("NaN among the radial functions", d, values("bessel_weights", nan), "not a number")
    refused("NaN energy of an atom", d, values("atomic_energies", nan), "not a number")
    refused("infinite weight", d, pack({weights: struct.pack("<d", inf) + PARTS[weights][8:]}), "not a number")
    refused("element number -3", d, pack({ROOT + "data/0": struct.pack("<q", -3) + PARTS[ROOT + "data/0"][8:]}), "elements")

    # Small files that would need days or all memory.
    refused("60 million combinations", d, exchanged({("U_matrix_1", 0): (1, 60000000), ("weights_max", 0): (1, 60000000, 1)}), "wider than")
    refused("60 million hidden values", d, exchanged({("weight", weight(0)): (1, 60000000), ("weight", weight(1)): (60000000, 1)}), "wider than")
    refused("a wide tensor many times", d, exchanged({("weight", weight(0)): (10000, 10000)}, [("weight", weight(k)) for k in (1, 2)]), "wider than")
    refused("a long tensor many times", d, exchanged({("weight", weight(0)): (200000, 640)}, [("weight", weight(k)) for k in (1, 2)]), "larger than any")

    # Values that are stored twice.  The layers share one activation: the second gets its own.
    act = after("layer1", lambda o: o[1] == OPS[after("layer0", lambda q: q[1] == "act") + 1][1])
    own = b"ce3nn.math._normalize_activation\nnormalize2mom\n)\x81}(" + chars(b"cst") + b"G" + struct.pack(">d", 1.6791767923989418) + \
        chars(b"f") + b"ctorch.nn.functional\nsilu\nub"
    gain = after("cst", lambda o: o[0] == "BINFLOAT")
    for what, first in (("another gain", 1.5), ("gain that is not a number", nan)):
        pickle = PICKLE[:OPS[gain][2]] + b"G" + struct.pack(">d", first) + PICKLE[OPS[gain + 1][2]:OPS[act + 1][2]] + own + PICKLE[OPS[act + 2][2]:]
        refused(what, d, pack({ROOT + "data.pkl": pickle}), "two different values for the gain")
    for what, first in (("other covalent radii", 7.0), ("radius that is not a number", nan)):
        refused(what, d, values("covalent_radii", first), "two different values for the covalent radii")
    refused("another cutoff radius", d, values("r_max", 4.0), "two different values for the cutoff radius")

    # Numbers that overflow; seen with -fsanitize=undefined only.
    offset = after("bessel_weights", lambda o: o[0] == "BINPERSID") + 1
    refused("offset of -2^63", d, pickled(offset, b"\x8a\x08" + struct.pack("<q", -2**63)), "too short")
    refused("no rows of 2^63 - 1 numbers", d, exchanged({("U_matrix_1", 0): (0, 2**63 - 1)}), "impossible size")

    refused("two atoms at one place", d, MODEL, "Atoms 1 (Si) and 2 (Si)", "2\n\nSi 0 0 0\nSi 0 0 0.000001\n")
    refused("an atom and its image", d, MODEL, "Atoms 1 (Si) and 2 (Si)", crystal("2.7 2.7 0"))
    refused("Lattice without quotes", d, MODEL, "quotation marks", crystal("1 1 1", "Lattice=[5 0 0 0 5 0 0 0 5]"))
    refused("pbc without Lattice", d, MODEL, "no Lattice", crystal("1 1 1", 'pbc="T T T"'))
    refused("ten numbers in Lattice", d, MODEL, "nine numbers", crystal("1 1 1", 'Lattice="5 0 0 0 5 0 0 0 5 1"'))
    refused("flat cell", d, MODEL, "not independent", crystal("1 1 1", 'Lattice="5 0 0 0 5 0 5 5 0"'))
    refused("tiny cell", d, MODEL, "too small", crystal("0 0 0.02", 'Lattice="0.05 0 0 0 0.05 0 0 0 0.05"'))
    refused("position that is not a number", d, MODEL, "cannot be read", crystal("nan 0 0"))


def changes(d, count):
    """No crash; with the old checksum no other energy either."""
    global failed
    random.seed(955)
    right = run(d, pack({}))[1].split("\n")[0]
    sound = pack({})
    at = sound.index(PICKLE)
    seen = {"refused": 0, "right energy": 0, "other energy": 0}
    for _ in range(count):
        k, v = random.randrange(len(PICKLE)), random.randrange(1, 256)
        new = PICKLE[:k] + bytes([PICKLE[k] ^ v]) + PICKLE[k + 1:]
        code, text = run(d, sound[:at] + new + sound[at + len(PICKLE):])
        if code != 1 or "checksum" not in text:
            failed += 1
            print("FAIL old checksum, byte %d ^ %d: %d %s" % (k, v, code, text[:300]))
        code, text = run(d, pack({ROOT + "data.pkl": new}))
        if code not in (0, 1) or "runtime error" in text or "Sanitizer" in text:
            failed += 1
            print("FAIL new checksum, byte %d ^ %d: %d %s" % (k, v, code, text[:600]))
        what = "refused" if code else "right energy" if text.split("\n")[0] == right else "other energy"
        seen[what] += 1
        if what == "other energy":
            print("     byte %d ^ %d, near %r: %s" % (k, v, PICKLE[max(0, k - 12):k + 4], text.split("\n")[0]))
    print("with a corrected checksum:", seen)


with tempfile.TemporaryDirectory() as folder:
    if len(sys.argv) > 4 and sys.argv[3] == "random":
        changes(folder, int(sys.argv[4]))
    else:
        damaged(folder)
sys.exit(1 if failed else 0)
