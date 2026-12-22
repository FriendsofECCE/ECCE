"""The numbers the purpose texts of the ECCE-MD examples rest on, from the files
of a run: structure (g(r)), movement, speeds, temperature, density."""
import math
import subprocess

R = 8.314462618

# Bounds of what a class should see, wide enough for another seed. peak: place
# (nm) and height of the first maximum of g(r); near: neighbours up to its first
# minimum; power: the displacement grows as t^power over the later half; D in
# 1e-5 cm2/s; moved: nm at the longest interval.
EXPECT = {
    'argon-gas': dict(peak=(0.35, 0.42), height=(1.2, 1.8), far=(0.95, 1.05), early=(1.5, 2.05), power=(0.8, 1.3),
                      D=(650, 1250), T=(296, 304), pressure=(17, 22)),
    'argon-liquid': dict(peak=(0.36, 0.38), height=(2.6, 3.1), near=(11, 14), power=(0.85, 1.15), D=(1.6, 2.7),
                         T=(88, 92)),
    'argon-solid': dict(peak=(0.37, 0.385), height=(4, 8), near=(11.9, 12.1), power=(-0.1, 0.1), moved=(0.02, 0.06),
                        T=(39, 41)),
    'water-liquid': dict(peak=(0.27, 0.28), height=(2.7, 3.4), near=(4, 5), power=(0.8, 1.2), D=(1.8, 3.2),
                         T=(294, 302), density=(0.985, 1.015)),
    'noble-gas-speeds': dict(T=(296, 304)),
}


def table(folder):
    """The energy lines after the first fifth of the run: {column: mean}."""
    names, rows = None, []
    for line in (folder / 'eccemd.mdout').read_text().splitlines():
        words = line.split()
        if words[:2] == ['step', 'time']:
            names, rows = words, []
        elif names and len(words) == len(names) and words[0].isdigit():
            rows.append([float(w) for w in words])
    rows = rows[len(rows) // 5:]
    return {n: sum(r[i] for r in rows) / len(rows) for i, n in enumerate(names)}


def rdf(name, folder, mdanalysis):
    """r, g(r) and neighbours of the atoms, or of the oxygens of water."""
    lines = (folder / 'eccemd.gro').read_text().splitlines()
    n = int(lines[1])
    sites = ' '.join(str(i) for i in range(n) if not lines[2 + i][10:15].strip().startswith('HW'))
    (folder / 'groups.txt').write_text('atoms %d\nref %s\nsel %s\n' % (n, sites, sites))
    start = 0.2 * float(lines[-(n + 3)].split('t=')[1].split()[0])
    out = subprocess.run([str(mdanalysis), '--rdf', 'groups.txt', '--traj', 'eccemd.gro', '--bin', '0.01',
                          '--from', str(start)], cwd=str(folder), stdout=subprocess.PIPE, universal_newlines=True, check=True)
    return [tuple(map(float, x.split()[1:])) for x in out.stdout.splitlines() if x.startswith('rdf ')]


def slope(times, msd, first, last):
    """Power of t in the displacement between two lags, at the fractions given."""
    t0, t1 = [min(range(len(times)), key=lambda i: abs(times[i] - f * times[-1])) for f in (first, last)]
    return math.log(msd[t1] / msd[t0]) / math.log(times[t1] / times[t0])


def check(name, folder, mdanalysis):
    mean = table(folder)
    found = {'T': mean['temperature'], 'pressure': mean['pressure']}
    if 'density' in mean:
        found['density'] = mean['density']
    bad = 0
    for line in (folder / 'ecce-parse-md.txt').read_text().splitlines():
        kind, _, rest = line.partition(' ')
        field = rest.split(';')
        if kind == 'ECCE-MDSPEED':
            mass, kelvin, speed = float(field[1]), float(field[2]), float(field[4])
            theory = math.sqrt(8 * R * kelvin / (math.pi * mass * 1e-3))
            # Of N molecules at one instant the mean varies by 0.42/sqrt(N); frames help.
            fine = abs(speed / theory - 1) < 0.04
            bad += not fine
            print('  %s mean speed of %s %.0f m/s, Maxwell-Boltzmann %.0f' % ('ok' if fine else 'BAD', field[0], speed, theory))
        elif kind == 'ECCE-MDMSD' and name != 'noble-gas-speeds':
            times, msd = [[float(x) for x in f.split(',')] for f in field[2:4]]
            found.update(early=slope(times, msd, 0, 0.04), power=slope(times, msd, 0.3, 1), moved=math.sqrt(msd[-1]))
    for line in (folder / 'ecce_md.out').read_text().splitlines():
        if line.startswith('msd ') and 'D =' in line:
            found['D'] = float(line.split('D =')[1].split()[0])
    if name != 'noble-gas-speeds':
        g = rdf(name, folder, mdanalysis)
        top = max(g, key=lambda x: x[1])
        shell = [x for x in g if top[0] < x[0] < top[0] + 0.16]
        low = min(shell, key=lambda x: x[1])
        far = [x[1] for x in g if x[0] > 0.8 * g[-1][0]]
        found.update(peak=top[0], height=top[1], near=low[2], minimum=low[0], far=sum(far) / len(far))
    for key, value in found.items():
        low, high = EXPECT[name].get(key, (None, None))
        fine = low is None or low <= value <= high
        bad += not fine
        print('  %s %s %.4g%s' % ('ok ' if fine and low is not None else '   ' if fine else 'BAD', key, value,
                                  '' if low is None else ' (%g to %g)' % (low, high)))
    return bad
