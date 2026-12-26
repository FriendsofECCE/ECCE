#!/usr/bin/env python3
"""The beads of ECCE-MD in reduced units (#1519): what ai.eccemd writes for them
and eccemd.launchpp makes the structure from.

A polymer is a chain of equal beads (Kremer and Grest, J. Chem. Phys. 1990, 92,
5057), a lipid a head and two tails (Cooke, Kremer and Deserno, Phys. Rev. E
2005, 72, 011506). The comment "# ecce-beads <molecule> <number> <beads>" tells
the readers the order of the beads.
"""
import math
import random

BOND = 0.97             # the mean bond length of both models
# Radius (sigma), mass, colour, name.
POLYMER = ('0.5 1 #3070c0 bead',)
LIPID = ('0.475 1 #d04030 head', '0.5 1 #e0b050 tail')
LEAST_AREA = 0.9        # sigma^2 a lipid in a leaflet: closer ones start on top of each other
LEAST_HEIGHT = 8.0


def marked(deck):
    """(molecule, number, beads of each) of the deck, or None if it is one of atoms."""
    for line in deck.splitlines():
        words = line.split()
        if words[:2] == ['#', 'ecce-beads'] and len(words) == 5:
            return words[2], int(words[3]), int(words[4])
    return None


def bilayer(lipids, edge, height):
    """The beads of a flat bilayer across z, as (type, position), lipid by lipid."""
    upper = (lipids + 1) // 2
    across = math.ceil(math.sqrt(upper))
    down = math.ceil(upper / across)
    beads = []
    for side, count in ((1, upper), (-1, lipids - upper)):
        for i in range(count):
            # The leaflets are shifted against each other, as two layers of balls are.
            x = (i % across + 0.5 + 0.25 * side) * edge / across
            y = (i // across + 0.5 + 0.25 * side) * edge / down
            beads += [(kind, [x, y, height / 2 + side * z]) for kind, z in (('head', 2.45), ('tail', 1.5), ('tail', 0.5))]
    return beads


def walks(count, length, box, seed):
    """Chains at random places, for the structure only: ecce-md draws its own."""
    rng = random.Random(seed)

    def direction():
        z, phi = rng.uniform(-1, 1), rng.uniform(0, 2 * math.pi)
        s = math.sqrt(1 - z * z)
        return [BOND * s * math.cos(phi), BOND * s * math.sin(phi), BOND * z]
    beads = []
    for _ in range(count):
        chain = [[rng.uniform(0, b) for b in box]]
        while len(chain) < length:
            new = [a + b for a, b in zip(chain[-1], direction())]
            if len(chain) < 2 or math.dist(new, chain[-2]) > 1.02:
                chain.append(new)
        beads += chain
    return beads


def structure(deck):
    """(title, cell, atoms, bonds, bead types, type of each) for md_structure.mvm."""
    name, count, length = marked(deck)
    box, seed, placed, inside = None, 1, [], False
    for words in (line.split() for line in deck.splitlines()):
        if words[:1] == ['box']:
            box = [float(w) for w in words[1:]] if len(words) == 4 else [
                (count * length / float(words[2])) ** (1 / 3)] * 3
        elif words[:1] == ['seed']:
            seed = int(words[1])
        elif words[:1] in (['atoms'], ['end']):
            inside = words[0] == 'atoms'
        elif inside and len(words) == 4:
            placed.append([float(w) for w in words[1:]])
    placed = placed or walks(count, length, box, seed)
    # An input edited by hand can hold something else.
    if len(placed) != count * length:
        return None
    lipid = name == 'lipid'
    bonds = [(i, i + 1) for i in range(1, len(placed)) if i % length]
    kinds = [2 if lipid and i % length else 1 for i in range(len(placed))]
    cell = [[box[0], 0, 0], [0, box[1], 0], [0, 0, box[2]]]
    return 'lipids' if lipid else 'melt', cell, [('X', r) for r in placed], bonds, LIPID if lipid else POLYMER, kinds
