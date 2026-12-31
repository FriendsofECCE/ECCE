#!/usr/bin/env python3
"""ECCE seeds (#953): make, check and inspect seed ids.

  seed.py id XXXX         the full id for four characters ("0001" -> 0001-2)
  seed.py check ID ...    is each id well formed, and which seed is it
  seed.py inspect ID      what the seed shows and hides
  seed.py next [--local]  the next free shipped id (or local Z id)
  seed.py verify          the group table and the seed table parse and agree

Same rules as src/util/genutil/Seed.C: Crockford base32, the check is Damm's
over the quasigroup x*y = 2x + y in GF(32) (x^5 + x^2 + 1), which catches
every single wrong character and every swap of two neighbours.
"""
import glob
import os
import sys

ALPHABET = "0123456789ABCDEFGHJKMNPQRSTVWXYZ"
HERE = os.path.dirname(os.path.abspath(__file__))
CONFIG = os.path.join(HERE, "..", "data", "client", "config")
GROUPS = os.path.join(CONFIG, "seeds.txt")
TABLE = os.path.join(CONFIG, "seed-table.txt")


def times2(r):
    r <<= 1
    return r ^ 0x25 if r & 32 else r


def normalise(text):
    out = ""
    for c in text:
        if c == "-" or c.isspace():
            continue
        c = c.upper()
        out += {"O": "0", "I": "1", "L": "1"}.get(c, c)
    return out


def check_char(four):
    r = 0
    for c in four:
        r = times2(r) ^ ALPHABET.index(c)
    return ALPHABET[times2(r)]


def check_id(text):
    """'' for a good id, else what is wrong (the same words as ECCE)."""
    n = normalise(text)
    if len(n) != 5:
        return "A seed has 4 characters and a check character, such as 0001-2."
    for c in n:
        if c not in ALPHABET:
            return "A seed has no letter %s." % c
    if check_char(n[:4]) != n[4]:
        return "This is not a seed: a character is wrong or two are swapped."
    return ""


def pretty(text):
    n = normalise(text)
    return n[:4] + "-" + n[4] if not check_id(n) else text


def make_id(four):
    four = normalise(four)
    return four + "-" + check_char(four)


def read_groups(path=GROUPS):
    groups = []
    for number, line in enumerate(open(path, encoding="utf-8"), 1):
        words = line.split(None, 1)
        if not words or words[0].startswith("#"):
            continue
        kind, rest = words[0], (words[1].strip() if len(words) > 1 else "")
        if kind == "group":
            num, key, section, label = (rest.split(None, 3) + ["", "", "", ""])[:4]
            if int(num) != len(groups):
                raise ValueError("%s:%d: groups must be numbered 0, 1, 2, ..." % (path, number))
            groups.append({"number": int(num), "key": key, "section": section,
                           "label": label, "code": [], "panel": [], "menu": []})
        elif kind in ("code", "panel", "menu") and groups and rest:
            groups[-1][kind].append(rest)
        else:
            raise ValueError("%s:%d: bad line" % (path, number))
    return groups


def read_seeds(path, shipped=True):
    seeds = []
    for number, line in enumerate(open(path, encoding="utf-8"), 1):
        words = line.split(None, 1)
        if not words or words[0].startswith("#"):
            continue
        kind, rest = words[0], (words[1].strip() if len(words) > 1 else "")
        where = "%s:%d: " % (path, number)
        if kind == "seed":
            bad = check_id(rest)
            if bad:
                raise ValueError(where + bad)
            sid = pretty(rest)
            if (sid[0] == "Z") == shipped:
                raise ValueError(where + ("ids beginning with Z are for local seeds"
                                          if shipped else "a local seed's id begins with Z"))
            seeds.append({"id": sid, "name": "", "about": "", "show": [],
                          "add": [], "remove": [], "file": path})
        elif not seeds:
            raise ValueError(where + "no seed line")
        elif kind in ("name", "about"):
            seeds[-1][kind] = rest
        elif kind == "show":
            seeds[-1]["show"] += rest.split()
        elif kind in ("add", "remove"):
            item = rest.split(None, 1)
            if len(item) != 2 or item[0] not in ("code", "panel", "menu"):
                raise ValueError(where + kind + " needs code, panel or menu and a name")
            seeds[-1][kind].append((item[0], item[1].strip()))
        else:
            raise ValueError(where + "unknown word " + kind)
    return seeds


def local_seeds():
    dirs = [os.path.join(os.environ.get("ECCE_REALUSERHOME", os.path.expanduser("~")),
                         ".ECCE", "seeds")]
    dirs += [d for d in os.environ.get("ECCE_SEED_PATH", "").split(":") if d]
    out = []
    for d in dirs:
        for f in sorted(glob.glob(os.path.join(d, "*.seed"))):
            out += read_seeds(f, shipped=False)
    return out


def all_seeds():
    return read_seeds(TABLE) + local_seeds()


def verify():
    groups = read_groups()
    keys = [g["key"] for g in groups]
    problems = []
    if len(set(keys)) != len(keys):
        problems.append("a group key is used twice")
    seen = set()
    for s in read_seeds(TABLE):
        if s["id"] in seen:
            problems.append(s["id"] + " is listed twice")
        seen.add(s["id"])
        if not s["name"]:
            problems.append(s["id"] + " has no name")
        problems += ["%s: no group %s" % (s["id"], k) for k in s["show"] if k not in keys]
    return problems


def main(argv):
    if len(argv) >= 2 and argv[0] == "id":
        print(make_id(argv[1]))
    elif argv and argv[0] == "check":
        rc = 0
        seeds = {s["id"]: s for s in all_seeds()}
        for text in argv[1:]:
            bad = check_id(text)
            if bad:
                rc = 1
                print("%s: %s" % (text, bad))
            else:
                s = seeds.get(pretty(text))
                print("%s: %s" % (pretty(text), s["name"] if s else "a good id, but no such seed"))
        return rc
    elif len(argv) == 2 and argv[0] == "inspect":
        s = {x["id"]: x for x in all_seeds()}.get(pretty(argv[1]))
        if not s:
            print("no seed " + argv[1])
            return 1
        print("%s  %s\n  %s\n  file %s" % (s["id"], s["name"], s["about"], s["file"]))
        for g in read_groups():
            if g["number"]:
                print("  %-6s %s" % ("shown" if g["key"] in s["show"] else "hidden", g["label"]))
        for kind, name in s["add"]:
            print("  shown  %s %s" % (kind, name))
        for kind, name in s["remove"]:
            print("  hidden %s %s" % (kind, name))
    elif argv and argv[0] == "next":
        local = "--local" in argv
        used = {s["id"] for s in all_seeds()}
        for n in range(1, 32 ** 3 if local else 31 * 32 ** 3):
            width = 3 if local else 4
            four = ("Z" if local else "") + "".join(
                ALPHABET[(n // 32 ** p) % 32] for p in range(width - 1, -1, -1))
            if make_id(four) not in used:
                print(make_id(four))
                return 0
    elif argv and argv[0] == "verify":
        problems = verify()
        print("\n".join(problems) if problems else "ok")
        return 1 if problems else 0
    else:
        print(__doc__)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
