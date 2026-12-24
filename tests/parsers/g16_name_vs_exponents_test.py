#!/usr/bin/env python3
"""Gaussian 16 energy of a set by its built-in name against the exponents ECCE
writes, with 5D 7F and 6D 10F (#856). HF on water (6-31G*, 6-311G(2df,2pd),
cc-pVDZ/TZVP, def2-SVP/TZVP) and HI with def2-SVP (ECP on I). Skips without g16."""
import contextlib, io, os, re, subprocess, sys, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts/parsers'))
sys.path.insert(0, str(ROOT / 'tests'))
import programs
from wrGaussian16GBS import writeGaussian16
G16 = '/opt/gaussian/g16/g16'
LIMIT = 1e-7
D = str(ROOT / 'data/admin/basissets') + '/'
def readbas(files):
    g = {}
    for f in files:
        atom = None
        for line in open(D + f):
            line = line.strip()
            if line.startswith('atom='):
                atom = line[5:].split()[0]; g.setdefault(atom, [])
            elif line.startswith('contraction'):
                sh = re.search(r'shell=(\w+)', line)[1]
                rows = []
                g[atom].append(['SP' if sh == 'SP' else sh[0], rows])
            elif line:
                g[atom][-1][1].append(line.split())
    return {a: [(o, r) for o, r in v] for a, v in g.items()}

def readecp(f, want):
    out, atom = {}, None
    for line in open(D + f):
        line = line.strip()
        m = re.match(r'atom=(\w+) ncore=(\d+)', line)
        if m: atom = m[1]; out[atom] = [m[2], []]; continue
        if line.startswith('ecp_potential'):
            out[atom][1].append(('', [])); continue
        if line and atom:
            p = line.split()
            out[atom][1][-1][1].append({'Rexponent': p[0], 'GaussExponent': p[1], 'Coefficient': p[2]})
    return {a: (tuple(v[0:1])[0], v[1]) for a, v in out.items() if a in want}

def deck(route, atoms, geom, body):
    return '%%NProcShared=1\n%%Mem=1GB\n#P %s SCF=Tight NoSymm\n\nt\n\n0 1\n%s\n\n%s\n' % (route, geom, body)

def w(bs):
    b = io.StringIO()
    with contextlib.redirect_stdout(b): writeGaussian16(bs)
    return b.getvalue()

H2O = ' O 0.0 0.0 0.12\n H 0.0 0.75 -0.47\n H 0.0 -0.75 -0.47'
HI = ' I 0.0 0.0 0.0\n H 0.0 0.0 1.62'
cases = {  # name: (files, ecpfile, name key, gaussian name, geometry, atoms)
 'pople631gs': (['6-31G.BAS','6-31GS.BAS'], None, '6-31g*', '6-31G*', H2O, ['O','H']),
 'pople6311_2df2pd': (['6-311G.BAS','6-311G2DF2PD.BAS'], None, '6-311g(2df,2pd)', '6-311G(2df,2pd)', H2O, ['O','H']),
 'ccpvdz': (['CC-PVDZ.BAS'], None, 'cc-pvdz', 'cc-pVDZ', H2O, ['O','H']),
 'ccpvtz': (['CC-PVTZ.BAS'], None, 'cc-pvtz', 'cc-pVTZ', H2O, ['O','H']),
 'def2svp': (['DEF2_SVP.BAS'], None, 'def2-svp', 'def2SVP', H2O, ['O','H']),
 'def2tzvp': (['DEF2_TZVP.BAS'], None, 'def2-tzvp', 'def2TZVP', H2O, ['O','H']),
 'def2svp_ecp': (['DEF2_SVP.BAS'], 'DEF2_ECP.POT', 'def2-svp', 'def2SVP', HI, ['I','H']),
}


def write_decks(out):
    for name, (files, ecpf, key, gname, geom, atoms) in cases.items():
        allb = readbas(files)
        gbs = {a: allb[a] for a in atoms}
        ecp = readecp(ecpf, atoms) if ecpf else None
        for flags, tag in (('5D 7F', 's'), ('6D 10F', 'c')):
            bs = {'gbs': gbs}
            if ecp:
                bs['ecp'] = ecp
            route = 'rhf/GEN %s %s' % (flags, 'Pseudo(Read)' if ecp else '')
            open('%s/%s_%s_explicit.com' % (out, name, tag), 'w').write(deck(route, atoms, geom, w(bs)))
            # Built-in name for every element, as the route.
            open('%s/%s_%s_name.com' % (out, name, tag), 'w').write(deck('rhf/%s %s' % (gname, flags), atoms, geom, ''))
            if ecp:  # what the writer gives: names for the others, explicit for the ECP element
                bs2 = {'gbs': gbs, 'name_gbs': {a: '"%s"' % key for a in atoms}, 'ecp': ecp}
                open('%s/%s_%s_mixed.com' % (out, name, tag), 'w').write(deck(route, atoms, geom, w(bs2)))


def energy(com, tmp):
    r = subprocess.run([G16], input=com.read_bytes(), capture_output=True,
                       env=dict(os.environ, GAUSS_SCRDIR=str(tmp)))
    text = r.stdout.decode('latin1')
    assert 'Normal termination' in text, com.name
    return float(re.findall(r'SCF Done:.*?=\s+(-?\d+\.\d+)', text)[-1])


def main():
    why = programs.g16Problem(G16)
    if why:
        print('SKIP: ' + why)
        sys.exit(77)
    with tempfile.TemporaryDirectory() as tmp:
        write_decks(tmp)
        groups = {}
        for com in sorted(Path(tmp).glob('*.com')):
            groups.setdefault(com.stem.rsplit('_', 1)[0], []).append(energy(com, tmp))
        bad = {k: v for k, v in groups.items() if max(v) - min(v) > LIMIT}
        assert not bad, bad
    print('PASS: %d families x 2 conventions, name == exponents to %g Eh' % (len(cases), LIMIT))


if __name__ == '__main__':
    main()
