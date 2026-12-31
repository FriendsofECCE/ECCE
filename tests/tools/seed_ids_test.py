#!/usr/bin/env python3
"""Seed ids and tables (#953), no GUI.

Every single wrong character and every swap of two neighbours gives an id
whose check fails (all ids checked for a sample of 20000 well-formed ids,
every position, every wrong character); look-alikes and case are read as
the same id; the shipped table parses and Lab 1 is 0001-2; a local Z seed
file is found; a Z id in the shipped table and a non-Z id in a local file
are refused.
"""
import os
import random
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
failures = []


def check(ok, what, detail=""):
    print("%s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
        if detail:
            print("      | " + str(detail)[-400:])
    return ok


def main():
    import seed
    A = seed.ALPHABET
    check(len(A) == 32 and len(set(A)) == 32, "the alphabet has 32 characters")
    rng = random.Random(953)
    sample = ["".join(rng.choice(A) for _ in range(4)) for _ in range(20000)]
    sample += ["0000", "0001", "ZZZZ", "Z000"]
    single = swap = 0
    missed = []
    for four in sample:
        good = four + seed.check_char(four)
        if seed.check_id(good):
            missed.append(("good", good))
            continue
        for pos in range(5):
            for c in A:
                if c == good[pos]:
                    continue
                bad = good[:pos] + c + good[pos + 1:]
                single += 1
                if not seed.check_id(bad):
                    missed.append(("single", good, bad))
        for pos in range(4):
            if good[pos] == good[pos + 1]:
                continue
            bad = good[:pos] + good[pos + 1] + good[pos] + good[pos + 2:]
            swap += 1
            if not seed.check_id(bad):
                missed.append(("swap", good, bad))
    check(not missed, "%d single errors and %d neighbour swaps all caught" % (single, swap),
          missed[:5])
    check(seed.make_id("0001") == "0001-2", "0001 -> 0001-2", seed.make_id("0001"))
    check(seed.check_id("ooo1-2") == "" and seed.pretty("ooo1 2") == "0001-2",
          "lower case and O read as 0")
    i_id = seed.make_id("1A1B")
    check(seed.pretty(i_id.replace("1", "I", 1).lower().replace("1", "l")) == i_id,
          "I and L read as 1", i_id)
    check("check character" in seed.check_id("0001"), "a short id says what it lacks")
    check("wrong or two are swapped" in seed.check_id("0001-3"), "a wrong check is named")
    check("no letter U" in seed.check_id("U001-2"), "a letter not in the alphabet is named")

    check(seed.verify() == [], "the group table and the seed table agree", seed.verify())
    table = {s["id"]: s for s in seed.read_seeds(seed.TABLE)}
    lab1 = table.get("0001-2")
    check(lab1 is not None and lab1["name"].startswith("Lab 1"), "Lab 1 is seed 0001-2",
          sorted(table))
    if lab1:
        check(sorted(lab1["show"]) == sorted(["ecceqm", "orbitals", "modiagram",
                                              "charges", "vibrations"]),
              "Lab 1 shows ECCE-QM, orbitals, MO diagram, charges, vibrations", lab1["show"])
    check(all(not k.startswith("Z") for k in table), "no Z id is shipped")

    work = tempfile.mkdtemp(prefix="seeds-")
    zid = seed.make_id("Z00A")
    with open(os.path.join(work, "mine.seed"), "w") as f:
        f.write("seed %s\n  name My lab\n  show ecceqm\n  add menu Isotope Pattern\n" % zid)
    os.environ["ECCE_SEED_PATH"] = work
    local = {s["id"]: s for s in seed.local_seeds()}
    check(zid in local and local[zid]["add"] == [("menu", "Isotope Pattern")],
          "a local Z seed file is found", local)
    bad = os.path.join(work, "bad.txt")
    with open(bad, "w") as f:
        f.write("seed %s\n  name x\n" % zid)
    try:
        seed.read_seeds(bad, shipped=True)
        check(False, "a Z id in the shipped table is refused")
    except ValueError as exc:
        check("for local seeds" in str(exc), "a Z id in the shipped table is refused", exc)
    with open(bad, "w") as f:
        f.write("seed 0001-2\n  name x\n")
    try:
        seed.read_seeds(bad, shipped=False)
        check(False, "a local seed must begin with Z")
    except ValueError as exc:
        check("begins with Z" in str(exc), "a local seed must begin with Z", exc)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
