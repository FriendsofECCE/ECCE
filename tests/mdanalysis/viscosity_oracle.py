#!/usr/bin/env python3
"""#1484: the viscosity of mdanalysis against numpy on pressures with a known
correlation (exponential, so the integral is exact), its warnings, and the same
series as the table of a LAMMPS run through ecce-gmxanalysis."""
import json
import os
import subprocess
import sys
import tempfile

try:
    import numpy as np
except ImportError:
    sys.exit(77)

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
PROGRAM = os.path.abspath(sys.argv[1])
KB = 1.380649e-23
failed = []


def check(what, ok, detail=''):
    print('%s %s %s' % ('ok  ' if ok else 'FAIL', what, detail))
    if not ok:
        failed.append(what)


def series(n, dt, tau, sigma, seed):
    """Five independent components, each with <p(0) p(t)> = sigma^2 exp(-t/tau)."""
    noise = np.random.default_rng(seed).normal(size=(5, n))
    keep = np.exp(-dt / tau)
    c = np.empty((5, n))
    c[:, 0] = noise[:, 0]
    for i in range(1, n):
        c[:, i] = keep * c[:, i - 1] + np.sqrt(1 - keep ** 2) * noise[:, i]
    return sigma * c


def tensor(c, mean):
    """xx yy zz xy xz yz with those components and that mean pressure."""
    w = c[4] * 2 / np.sqrt(3)
    return np.array([mean + c[3] - w / 2, mean - c[3] - w / 2, mean + w, c[0], c[1], c[2]])


def run(folder, t, volume, temperature, p, *more, reduced=False):
    path = os.path.join(folder, 'pressures.txt')
    with open(path, 'w') as h:
        if reduced:
            h.write('reduced\n')
        for i in range(len(t)):
            h.write('%.10g %.10g %.10g ' % (t[i], np.broadcast_to(volume, t.shape)[i], temperature) +
                    ' '.join('%.10g' % v for v in p[:, i]) + '\n')
    r = subprocess.run([PROGRAM, '--viscosity', path] + list(more), stdout=subprocess.PIPE,
                       stderr=subprocess.PIPE, universal_newlines=True)
    said = {'warning': [], 'lag': [], 'error': r.stderr, 'code': r.returncode}
    for line in r.stdout.splitlines():
        w = line.split()
        if w[0] == 'warning':
            said['warning'].append(line[8:])
        elif w[0] == 'lag':
            said['lag'].append([float(v) for v in w[1:]])
        else:
            said[w[0]] = [float(v) for v in w[1:]]
    return said


def main():
    n, dt, tau, sigma, volume, temperature = 60000, 0.005, 0.05, 700.0, 30.0, 300.0
    exact = volume * 1e-27 / (KB * temperature) * (sigma * 1e5) ** 2 * tau * 1e-12 * 1e3
    with tempfile.TemporaryDirectory() as folder:
        c = series(n, dt, tau, sigma, 7)
        t = np.arange(n) * dt
        p = tensor(c, 250.0)
        said = run(folder, t, volume, temperature, p)
        value, error = said['green-kubo']
        check('exact integral within the error', abs(value - exact) < 3 * error,
              '%.4f +- %.4f, exact %.4f mPa s' % (value, error, exact))
        check('error of a sensible size', 0.005 < error / exact < 0.15)
        check('no warning', not said['warning'], said['warning'])

        # numpy, by the definition, not by a Fourier transform
        a, b = (int(round(v / dt)) for v in said['plateau'])
        factor = volume * 1e-27 / (KB * temperature) * 1e10 * 1e-12 * 1e3

        def plateau(q):
            m = q.shape[1]
            acf = np.array([np.mean(q[:, :m - k] * q[:, k:]) for k in range(b + 1)])
            whole = np.concatenate([[0], np.cumsum((acf[1:] + acf[:-1]) / 2) * dt])
            return factor * whole[a:b + 1].mean(), factor * whole
        mine, curve = plateau(c)
        check('numpy, value', abs(value / mine - 1) < 1e-6, '%.8g %.8g' % (value, mine))
        lag = np.array(said['lag'])
        k = np.rint(lag[:, 0] / dt).astype(int)
        check('numpy, curve', np.allclose(lag[k <= b, 1], curve[k[k <= b]], rtol=1e-6, atol=1e-6 * mine))
        size = n // 5
        parts = [plateau(c[:, j * size:(j + 1) * size])[0] for j in range(5)]
        check('numpy, error', abs(error / (np.std(parts, ddof=1) / np.sqrt(5)) - 1) < 1e-5)
        moment = np.concatenate([np.zeros((5, 1)), np.cumsum((c[:, 1:] + c[:, :-1]) / 2, axis=1) * dt], axis=1)
        lags = range(a, b + 1, max(1, (b - a) // 40))
        square = [np.mean((moment[:, m:] - moment[:, :n - m]) ** 2) for m in lags]
        slope = factor * np.polyfit(np.array(lags) * dt, square, 1)[0] / 2
        check('numpy, Einstein', abs(said['einstein'][0] / slope - 1) < 1e-6)
        check('Einstein agrees', abs(slope - value) < 2 * error, '%.4f' % slope)

        chosen = run(folder, t, volume, temperature, p, '--plateau-from', '0.3', '--plateau-to', '0.6')
        check('plateau of the user', chosen['plateau'] == [0.3, 0.6])
        lj = run(folder, t, 100.0, 2.0, p / sigma, reduced=True)
        check('reduced units', abs(lj['green-kubo'][0] / (50 * tau) * exact / value - 1) < 1e-6)
        last = run(folder, np.append(t, t[-1] + dt / 3), volume, temperature, np.append(p, p[:, -1:], axis=1))
        check('last step at an odd time', last['green-kubo'][0] == value, last['error'])

        rare = run(folder, t[::20], volume, temperature, p[:, ::20])
        check('written too rarely', any('too rarely' in w and 'few fs' in w for w in rare['warning']))
        short = run(folder, t[:60], volume, temperature, p[:, :60])
        check('too short', short['code'] != 0 and 'too short' in short['error'] or
              any('short' in w for w in short['warning']), short['error'])
        breathing = run(folder, t, volume * (1 + 0.01 * np.sin(t)), temperature, p)
        check('constant pressure', any('constant volume' in w for w in breathing['warning']))
        strained = p.copy()
        strained[0] += 2000
        check('solid or strained', any('solid' in w for w in run(folder, t, volume, temperature, strained)['warning']))

        # As a LAMMPS run (real units: fs, A^3, atm), its equilibration left out.
        calc = os.path.join(folder, 'calc')
        os.makedirs(os.path.join(calc, 'Outputs'))
        os.makedirs(os.path.join(calc, 'Inputs'))
        with open(os.path.join(calc, 'Inputs', 'lammps.lmpin'), 'w') as h:
            h.write('units real\natom_style atomic\nread_data lammps.data\ntimestep 5\n'
                    '# ecce-stage production from step 1000\nrun 1\n')
        with open(os.path.join(calc, 'Inputs', 'lammps.data'), 'w') as h:
            h.write('ar\n\n1 atoms\n1 atom types\n\n0 10 xlo xhi\n0 10 ylo yhi\n0 10 zlo zhi\n\nMasses\n\n1 39.948\n\n'
                    'Atoms # atomic\n\n1 1 0 0 0\n')
        with open(os.path.join(calc, 'Outputs', 'lammps.lmpout'), 'w') as h:
            h.write('units real\n')
            for first, end in ((0, 1000), (1000, n - 1)):
                h.write('   Step Time Temp Press Volume Pxx Pyy Pzz Pxy Pxz Pyz\n')
                for i in range(first, end + 1):
                    h.write('%d %.10g %g 1 %g ' % (i, i * 5, temperature, volume * 1000) +
                            ' '.join('%.10g' % (v / 1.01325) for v in p[:, i]) + '\n')
                h.write('Loop time of 1 on 1 procs\n')
        script = [sys.executable, os.path.join(ROOT, 'scripts', 'ecce_gmxanalysis.py'), calc, 'viscosity', '--json']
        env = dict(os.environ, ECCE_MDANALYSIS=PROGRAM)
        env.pop('ECCE_HOME', None)
        res = json.loads(subprocess.run(script, stdout=subprocess.PIPE, env=env).stdout.decode())
        want = run(folder, t[1000:], volume, temperature, p[:, 1000:])['green-kubo'][0]
        got = (res.get('summary') or [{}])[0]
        check('LAMMPS table', got.get('unit') == 'mPa s' and abs(got['value'] / want - 1) < 1e-6,
              res.get('error', got))
        check('equilibration left out', any('equilibration' in w for w in res['notes']))
        path = os.path.join(calc, 'Outputs', 'lammps.lmpout')
        with open(path) as h:
            text = h.read()
        with open(path, 'w') as h:
            h.write(text.replace('Pxy', 'Lx'))
        res = json.loads(subprocess.run(script, stdout=subprocess.PIPE, env=env).stdout.decode())
        check('older run without the tensor', 'no pressure tensor' in res.get('error', ''), res.get('error'))
    print('%d failed' % len(failed))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
