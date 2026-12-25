#!/usr/bin/env python3
"""The check of a GROMACS input on the compute machine (#371), without a build:
gensub writes ecce-check.sh, it runs with a stand-in gmx that accepts, warns,
fails, hangs or is missing, and gromacs.launchpp -r reads what it printed."""
import os
import pathlib
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time

REPO = pathlib.Path(__file__).resolve().parents[2]
PARSERS = REPO / 'scripts/parsers'
WARNING = """
WARNING 1 [file topol.top, line 9]:
  %s

"""
GMX = """#!/bin/sh
[ -f topol.top ] && [ -f my.ff/forcefield.itp ] || { echo "Fatal error:"; echo staging; exit 1; }
[ "$SITE" = ready ] || { echo "Fatal error:"; echo "no environment"; exit 1; }
%s
"""
failed = 0


def check(ok, what, detail=''):
    global failed
    print(('ok    ' if ok else 'FAIL  ') + what)
    if not ok:
        failed += 1
        print(detail)


def run(cmd, **kw):
    return subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          universal_newlines=True, **kw)


PDB2GMX = '''#!/bin/sh
[ "$SITE" = ready ] || { echo "Fatal error:"; echo "no environment"; exit 1; }
[ "$1" = pdb2gmx ] && [ "$2" = -f ] && [ -s "$3" ] || { echo "Fatal error:"; echo "not pdb2gmx: $*"; exit 1; }
echo "options: $*"
%s
'''


WRITES = '''
while [ $# -gt 0 ]; do
  case $1 in -o) o=$2 ;; -p) p=$2 ;; -i) i=$2 ;; esac
  shift
done
[ -s my.ff/forcefield.itp ] && [ -s residuetypes.dat ] || { echo "Fatal error:"; echo staging; exit 1; }
for f in "$o" "$p" "$i" "${p%.top}_Protein_chain_A.itp" "${i%.itp}_Protein_chain_A.itp"; do echo new > "$f"; done
exit 0'''
OLD = {f: 'earlier ' + f + '\n' for f in (
    'topol.top', 'step1.gro', 'conf.gro', 'posre.itp', 'topol_Protein_chain_A.itp', 'topol_Protein_chain_B.itp',
    'posre_Protein_chain_A.itp', 'posre_Protein_chain_B.itp', 'ecce_caps.awk', 'ecce_window.mdp', 'mdout.mdp',
    'prep.answers', 'prep.caps', 'prep.menus', 'prep.nonone', 'prep.rtp', 'prep.said', 'prep.ter', 'prep.ter2',
    'prep.zeros', 'prep_cap.pdb')}


def prepare(tmp, home):
    """A Prepare from a computer without gmx: what gromacs.launchpp leaves for the
    machine, what runs there, and what is read back."""
    rundir, local, bare = tmp / 'prep dir', tmp / 'prep local', tmp / 'bin'
    for d in (rundir, local, bare):
        d.mkdir()
    for f in ('sh', 'python3'):
        (bare / f).symlink_to(shutil.which(f))
    env = dict(os.environ, HOME=str(home), ECCE_HOME=str(REPO), ECCE_REALUSERHOME=str(home),
               ECCE_SITECONFIG_DIRS='%s:%s' % (home / '.ECCE', tmp))
    env.pop('ECCE_GROMACS', None)
    env.pop('ECCE_REMOTE_CHECK', None)
    without = dict(env, PATH=str(bare))
    launchpp = [sys.executable, str(PARSERS / 'gromacs.launchpp')]
    atom = 'ATOM  %5d  %-3s %-4sA%4d    %8.3f%8.3f%8.3f  1.00  0.00           %s\n'
    pdb = ''.join(atom % (4 * r + i + 1, n, name, r + 1, 3.8 * r + x, y, 0, n[0])
                  for r, name in enumerate(('ALA', 'LYS', 'GLY'))
                  for i, (n, x, y) in enumerate((('N', 0, 0), ('CA', 1.4, 0.4), ('C', 2.5, -.5), ('O', 2.4, -1.7))))
    recipe = 'SOURCE=protein\nFF=amber99sb-ildn\nWATER=tip3p\nIGNH=1\nMERGE=1\nBOX=cubic\nDIST=1.5\n'

    def attempt(files, body, gmx=PDB2GMX, name='gromacs.gmxprep', old=None, crlf=False, shell='sh',
                setup='', limit='30', sig=None):
        old = old or {}         # what an earlier run left in the run directory
        for d in (rundir, local):
            for f in d.iterdir():
                f.unlink()
        for f, text in dict(files, postParams='inputFile: %s\n' % name).items():
            (local / f).write_text(text)
        first = run(launchpp + ['-p', 'postParams'], env=without, cwd=str(local)).stdout
        if 'ECCE-REMOTE-CHECK' not in first:
            return first, None, ''
        (tmp / 'gmx').write_text(gmx % body)
        (tmp / 'gmx').chmod(0o755)
        (tmp / 'CONFIG.testhost').write_text('GROMACS: %s\nsetup {\nexport SITE=ready\n%s\n}\n' % (tmp / 'gmx', setup))
        r = run([sys.executable, str(REPO / 'scripts/gensub'), '-Q', 'sh', '-H', 'testhost', '-c', 'GROMACS',
                 '-r', str(rundir), '-i', name, '-o', 'gromacs.gmxlog', '-S', 'sys', '-C', 'calc',
                 '-f', str(local / 'submit__a'), '-k', str(PARSERS / 'gromacs.remotecheck')], env=env, cwd=str(local))
        if not (local / 'ecce-check.sh').exists():
            raise SystemExit('gensub wrote no check:\n' + r.stdout)
        for f in list(files) + ['ecce-check.sh', 'ecce-check.in']:
            shutil.copy(str(local / f), str(rundir))
        for f, text in old.items():
            (rundir / f).write_text(text)
        sent = rundir / 'ecce-check.in'
        if crlf:
            sent.write_bytes(sent.read_bytes().replace(b'\n', b'\r\n'))
        def contents():
            return {f.name: f.read_bytes() for f in rundir.iterdir()
                    if not f.name.startswith('ecce-check.')}
        before = contents()
        # subprocess gives SIGPIPE back its default, as sshd does
        p = subprocess.Popen([shell, './ecce-check.sh', limit], cwd=str(rundir), stdout=subprocess.PIPE,
                             stderr=subprocess.STDOUT, universal_newlines=True,
                             env=dict(env, PATH='%s:%s' % (tmp / 'shells' / shell, env['PATH'])))
        if sig == signal.SIGPIPE:
            p.stdout.close()    # the connection is gone when the check has something to say
            p.wait()
        elif sig:
            time.sleep(0.4)
            p.send_signal(sig)
        out = '' if sig == signal.SIGPIPE else p.communicate()[0]
        after = contents()
        check(before == after and len(after) == len(os.listdir(str(rundir))),
              '  the run directory is as it was sent',
              (sig, shell, sorted(f for f in set(before) | set(after) if before.get(f) != after.get(f)),
               sorted(os.listdir(str(rundir)))))
        if sig:
            check('ECCE-CHECK-END' not in out, '%s: ended by signal %d: nothing left behind' % (shell, sig), out)
            return first, None, ''
        status = int(out.rsplit('ECCE-CHECK-END ', 1)[1])
        text = out.split('ECCE-CHECK-READY\n', 1)[-1].rsplit('ECCE-CHECK-END', 1)[0]
        (local / 'ecce-check.txt').write_text('%d\n%s' % (status, text))
        return first, status, text + run(launchpp + ['-r', 'ecce-check.txt'], env=without, cwd=str(local)).stdout

    protein = {'gromacs.gmxprep': recipe, 'in.gmxpdb': pdb}
    first, status, said = attempt(protein, 'exit 0')
    check(status == 0 and 'accepted the structure on the compute machine' in said and
          '-ff amber99sb-ildn -water tip3p -ignh -merge all' in said,
          'Prepare: pdb2gmx is tried on the machine, with the options of the job', first + said)
    _, status, said = attempt(protein, 'echo "Fatal error:"; echo "Residue XYZ not found in residue topology database"; exit 1')
    check(status == 1 and 'ECCE-LAUNCH-WARNING\nThe job will stop at pdb2gmx' in said and 'XYZ' in said,
          'Prepare: what pdb2gmx refuses is said before the job waits in the queue', said)
    menu = '''case "$*" in *-asp*) ;; *) echo "Fatal error:"; echo "no -asp"; exit 1 ;; esac
echo "Which ASPARTIC ACID type do you want for residue 2"
read -r a; [ "$a" = 1 ] || { echo "Fatal error:"; echo "answer $a"; exit 1; }'''
    oplsaa = {'gromacs.gmxprep': recipe.replace('amber99sb-ildn', 'oplsaa'), 'in.gmxpdb': pdb.replace('LYS ', 'ASPH')}
    first, status, said = attempt(oplsaa, menu)
    check(status == 0 and 'accepted the structure on the compute machine' in said,
          'Prepare: the menu for a neutral Asp is answered on the machine as in the job', first + said)
    staged = {'gromacs.gmxprep': 'SOURCE=built\n', 'topol.gmxmin': '[ system ]\nx\n', 'conf.gmxmin': 'x\n0\n4 4 4\n'}
    gmx = '#!/bin/sh\n[ "$1" = grompp ] && [ -s topol.top ] && [ -s conf.gro ] && grep -q rvdw "$3" || exit 1\n%s\n'
    first, status, said = attempt(staged, 'exit 0', gmx)
    check(status == 0 and 'grompp accepted the topology on the compute machine' in said,
          'Prepare: a system built in the editor is given to grompp on the machine', first + said)
    shells = [s for s in ('dash', 'bash', 'busybox') if shutil.which(s)]
    for shell in shells:        # the check starts "sh" itself: give it this one
        (tmp / 'shells' / shell).mkdir(parents=True)
        for name in ('sh', shell):
            text = '#!%s\nexec %s "$@"\n' % (shutil.which('sh'), shutil.which(shell) + ' sh' * (shell == 'busybox'))
            (tmp / 'shells' / shell / name).write_text(text)
            (tmp / 'shells' / shell / name).chmod(0o755)
    # writes what pdb2gmx writes, chains too, into the names it is given
    writes = menu + WRITES
    own = {'my.ff__SLASH__forcefield.itp.gmxff': 'x\n', 'residuetypes.dat': 'x\n'}
    asph = oplsaa['in.gmxpdb']
    for shell in shells:
        for crlf in (False, True):
            files = dict(own, **{'gromacs.gmxprep': recipe.replace('amber99sb-ildn', 'oplsaa').replace('MERGE=1', 'MERGE=0'),
                                 'in.gmxpdb': asph})
            _, status, said = attempt(files, writes, old=OLD, crlf=crlf, shell=shell)
            check(status == 0 and 'ECCE-LAUNCH-WARNING' not in said and '-water tip3p -ignh -asp' in said,
                  '%s%s: a Prepare beside the files of an earlier run' % (shell, ', CR LF' * crlf), said)
            _, status, said = attempt(staged, 'for f in "$9" "${11}"; do echo new > "$f"; done; exit 0', gmx,
                                      old=OLD, crlf=crlf, shell=shell)
            check(status == 0 and 'grompp accepted the topology' in said,
                  '%s%s: a built system beside the files of an earlier run' % (shell, ', CR LF' * crlf), said)
    _, status, said = attempt(protein, '', gmx='#!/nowhere\n%.0s', old=OLD)
    check(status == 125, 'Prepare: a gmx that does not start there: not checked, nothing left behind', said)
    # Ended before it looked at the files: no gmx on the login node, the time limit, a signal.
    _, status, said = attempt(protein, '', old=OLD, setup='rm -f "%s"' % (tmp / 'gmx'))
    check(status == 125 and 'was not found' in said, 'Prepare: no gmx on the machine: nothing left behind', said)
    _, status, said = attempt(protein, '', old=OLD, setup='sleep 5', limit='1')
    check(status == 124, 'Prepare: a set-up that takes too long: nothing left behind', said)
    for shell in shells:
        for sig in (signal.SIGHUP, signal.SIGINT, signal.SIGTERM, signal.SIGPIPE):
            attempt(protein, 'sleep 1', old=OLD, shell=shell, sig=sig)
    if shutil.which('gmx'):
        cage = REPO / 'data/client/examples/computational/gromacs/gromacs-trpcage/1-prepare'
        real = '#!/bin/sh\n%s\nexec ' + shutil.which('gmx') + ' "$@"\n'
        text = (cage / '1l2y.pdb').read_text()
        for what, body, good in (('accepts', text, True),
                                 ('refuses', text.replace(' TRP ', ' XYZ '), False)):
            _, status, said = attempt({'gromacs.gmxprep': (cage / 'prepare.recipe').read_text(),
                                       'in.gmxpdb': body}, '', real)
            check((status == 0) == good and ('ECCE-LAUNCH-WARNING' in said) != good and
                  (good or 'XYZ' in said.split('ECCE-LAUNCH-WARNING')[-1]),
                  'Prepare: the real pdb2gmx %s a structure' % what, said[-1500:])
        menus(attempt, real)
        import gmx_caps_test
        two = ''.join(gmx_caps_test.peptide(c, x, end='NME') for c, x in (('A', 0), ('B', 25))) + 'END\n'
        for shell in shells:
            _, status, said = attempt({'gromacs.gmxprep': recipe.replace('MERGE=1', 'MERGE=0'), 'in.gmxpdb': two},
                                      '', real, old=OLD, crlf=True, shell=shell)
            check(status == 0 and 'ECCE-LAUNCH-WARNING' not in said,
                  shell + ': the real pdb2gmx beside an earlier run, CR LF', said[-1500:])
    else:
        print('skipped: no gmx here for the real pdb2gmx')
    said = run(launchpp + ['-c', 'gromacs.gmxprep'], env=without, cwd=str(local)).stdout
    check('runs on the compute machine, before the job' in said and not (local / 'ecce-check.in').exists(),
          'Verify says where the check runs, and leaves no file', said)


def menus(attempt, real):
    """The real pdb2gmx where it asks: capped ends, a neutral acid, strands of DNA."""
    sys.path.insert(0, str(REPO / 'tests/gromacs_md'))
    import gmx_caps_test
    recipe = 'SOURCE=protein\nFF=%s\nWATER=%s\nIGNH=1\nMERGE=%d\nBOX=cubic\nDIST=1.0\n'
    two = gmx_caps_test.peptide('A', 0, end='NME') + gmx_caps_test.peptide('B', 25, end='NME')

    def attempted(text, ff, merge=0, water='tip3p'):
        return attempt({'gromacs.gmxprep': recipe % (ff, water, merge), 'in.gmxpdb': text + 'END\n'}, '', real)

    def charge(said):       # of each molecule pdb2gmx made
        return [round(float(q)) for q in re.findall(r'^Total charge ([-.0-9]+) e', said, re.M)][-2:]

    for ff in ('amber99sb-ildn', 'charmm27', 'oplsaa'):
        for merge in (0, 1):
            _, status, said = attempted(two, ff, merge)
            check(status == 0 and said.count('- capped end') == 4 and 'ECCE-LAUNCH-WARNING' not in said and
                  sum(charge(said)[-1 if merge else -2:]) == 2,
                  'two capped chains, %s, merge %d: accepted, charge +1 each' % (ff, merge),
                  '%s %s' % (charge(said), said[-1200:]))
    lines = two.splitlines(True)
    hole = ''.join(x for x in lines if not (x[12:16].strip() == 'CG' and x[21:26] == 'B   5'))
    check(hole != two, '  an atom was taken out')
    _, status, said = attempted(hole, 'amber99sb-ildn')
    warned = said.split('ECCE-LAUNCH-WARNING')[-1]
    check(status == 1 and 'ECCE-LAUNCH-WARNING' in said and 'no atom CG in GLN 5 of chain B.' in warned and
          'atom CG used in' in warned and 'Reading residue database' not in warned,
          'a capped chain with a missing atom: named before the job waits in the queue', warned)
    _, status, said = attempted(gmx_caps_test.peptide('A', 0, end='NME'), 'gromos54a7', water='spc')
    warned = said.partition('ECCE-LAUNCH-WARNING')[2]
    check(status == 1 and 'NME' in warned,
          'a cap the force field does not have: said before the job waits', 'WWW' + warned)

    whole = (REPO / 'tests/gromacs_md/fixtures/1l2y.pdb').read_text().split('ENDMDL')[0]
    chain = ''.join(x for x in whole.splitlines(True) if x.startswith('ATOM'))
    got = {}
    for name in ('ASP ', 'ASPH'):
        _, status, said = attempted(chain.replace('ASP ', name), 'oplsaa')
        got[name] = (status, charge(said)[-1:])
    check(got['ASP '][0] == got['ASPH'][0] == 0 and got['ASPH'][1][0] - got['ASP '][1][0] == 1,
          'a neutral Asp: one charge more than the charged one', got)

    dna = ''.join(x for x in (REPO / 'tests/fixtures/mmcif/1bna.pdb').read_text().splitlines(True)
                  if x.startswith(('ATOM', 'TER')))
    # the file's first residue of each strand has no phosphate, as the 5' end wants
    _, status, said = attempted(dna, 'charmm27')
    check(status == 0 and charge(said) == [-11, -11] and 'ECCE-LAUNCH-WARNING' not in said,
          "DNA with CHARMM: the ends of a strand, -11 each", '%s %s' % (charge(said), said[-1200:]))


def main():
    with tempfile.TemporaryDirectory(prefix='remotecheck.') as tmp:
        tmp = pathlib.Path(tmp).resolve()
        rundir, local, home = tmp / 'run dir', tmp / 'local', tmp / 'home'
        for d in (rundir, local, home / '.ECCE'):
            d.mkdir(parents=True)
        gmx = tmp / 'gmx'
        env = dict(os.environ, HOME=str(home), ECCE_HOME=str(REPO), ECCE_REALUSERHOME=str(home),
                   ECCE_SITECONFIG_DIRS='%s:%s' % (home / '.ECCE', tmp))
        (tmp / 'Machines').write_text('testhost\ttesthost\tVENDOR\tMODEL\tCPU\n')
        for f in ('QueueManagers', 'Queues'):
            if (REPO / 'siteconfig' / f).exists():
                shutil.copy(str(REPO / 'siteconfig' / f), str(tmp))
        env.pop('ECCE_GROMACS', None)

        def attempt(body, queue='sh', limit='30', setup='export SITE=ready'):
            (tmp / 'CONFIG.testhost').write_text(
                'GROMACS: %s\nsetup {\n%s\n}\n' % (gmx, setup))
            gmx.unlink() if gmx.exists() else None
            if body is not None:
                gmx.write_text(GMX % body)
                gmx.chmod(0o755)
            for f in local.iterdir():
                f.unlink()
            r = run([sys.executable, str(REPO / 'scripts/gensub'), '-Q', queue, '-H', 'testhost',
                     '-c', 'GROMACS', '-r', str(rundir), '-i', 'gromacs.mdp', '-o', 'gromacs.gmxlog',
                     '-S', 'sys', '-C', 'calc', '-f', str(local / 'submit__a'),
                     '-k', str(PARSERS / 'gromacs.remotecheck')], env=env, cwd=str(tmp))
            if not (local / 'ecce-check.sh').exists():
                raise SystemExit('gensub wrote no check:\n' + r.stdout)
            for f in ('gromacs.mdp', 'topol.top', 'conf.gro', 'my.ff__SLASH__forcefield.itp.gmxff'):
                (rundir / f).write_text('x\n')
            shutil.copy(str(local / 'ecce-check.sh'), str(rundir))
            before = sorted(p.name for p in rundir.iterdir() if p.name != 'ecce-check.sh')
            start = time.time()
            r = run(['sh', './ecce-check.sh', limit], env=env, cwd=str(rundir))
            took = time.time() - start
            check(before == sorted(p.name for p in rundir.iterdir()),
                  '  the run directory is as it was sent', sorted(os.listdir(str(rundir))))
            out = r.stdout
            status = int(out.rsplit('ECCE-CHECK-END ', 1)[1])
            return status, out.split('ECCE-CHECK-BEGIN\n', 1)[1].rsplit('ECCE-CHECK-END', 1)[0], took

        def reader(status, out):
            (local / 'ecce-check.txt').write_text(
                '%d\n%s' % (status, out.split('ECCE-CHECK-READY\n', 1)[1]))
            return run([sys.executable, str(PARSERS / 'gromacs.launchpp'), '-r', 'ecce-check.txt'],
                       cwd=str(local)).stdout

        for queue in ('sh', 'Slurm', 'PBS'):
            status, out, _ = attempt('exit 0', queue)
            check(status == 0 and 'grompp accepted the inputs' in reader(status, out),
                  queue + ': accepted', out)

        status, out, _ = attempt('echo "Fatal error:"; echo "No such moleculetype SOL"; exit 1')
        said = reader(status, out)
        check(status == 1 and said.startswith('ECCE-LAUNCH-WARNING\n') and
              'No such moleculetype SOL' in said and 'grompp -f gromacs.mdp' in said,
              'an error is reported in the words of grompp', out + said)

        sys.path.insert(0, str(PARSERS))
        sys.dont_write_bytecode = True
        import grompp_warn
        kinds = {w['harmless'] for w in grompp_warn.parse(WARNING % 'Some unknown trouble.', False)}
        check(kinds == {False} or kinds == {0}, 'the stand-in warning is one that stops the job', kinds)
        status, out, _ = attempt("cat <<'X'\n" + WARNING % 'Some unknown trouble.' + 'X\nexit 0')
        said = reader(status, out)
        check(status == 0 and said.startswith('ECCE-LAUNCH-WARNING\n') and 'Some unknown trouble.' in said,
              'a warning the job stops at is reported', out + said)
        harmless = '1 non-matching atom names'
        status, out, _ = attempt("cat <<'X'\n" + WARNING % harmless + 'X\nexit 0')
        said = reader(status, out)
        check('ECCE-LAUNCH-WARNING' not in said and harmless in said,
              'a warning that does not stop the job is shown', out + said)

        status, out, took = attempt('sleep 41.371 &\nsleep 41.371', limit='1')
        left = [p for p in pathlib.Path('/proc').glob('[0-9]*/cmdline')
                if b'41.371' in (p.read_bytes() if os.access(str(p), os.R_OK) else b'')] \
            if os.path.isdir('/proc/self') else []
        check(status == 124 and took < 10 and not left, 'a check that hangs is ended, with its children',
              (status, took, left))

        status, out, _ = attempt(None)
        check(status == 125 and 'ECCE-CHECK-READY' in out, 'no gmx on the machine: not checked', out)
        status, out, _ = attempt('exit 0', setup='exit 3')
        check('ECCE-CHECK-READY' not in out, 'a set-up that ends the script: not checked', out)
        prepare(tmp, home)
    print('%d failed' % failed if failed else 'all passed')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
