#!/usr/bin/env python3
"""The packs' blocks merged into the resource descriptor (#628): the document is
byte for byte the one a plain search of the document gives, order included, and
the merge goes through the whole document twice at most, however many packs there are.
usage: pack_merge_test.py --program PACKMERGETEST"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / 'tools/packs'))
import build_pack  # noqa: E402

DESCRIPTOR = REPO / 'data/client/config/ResourceDescriptorRxn.xml'

failures = []


def check(what, good, detail=''):
    print(('ok   ' if good else 'FAIL ') + what + ('' if good else '  ' + detail))
    if not good:
        failures.append(what)


def names(text):
    return re.findall(r'<ResourceType\b[^>]*?\bname="([^"]+)"', text)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--program', required=True)
    program = parser.parse_args().program
    specs = [build_pack.read_spec(p) for p in sorted(REPO.glob('packs/*/pack.txt'))]
    packs = {s['pack']: build_pack.fragment(s).decode('latin-1') for s in specs if s.get('fragment')}
    main_names = names(DESCRIPTOR.read_text(encoding='latin-1'))

    with tempfile.TemporaryDirectory(prefix='ecce-merge-') as folder:
        env = dict(os.environ, ECCE_HOME=str(REPO), ECCE_REALUSERHOME=folder, HOME=folder)

        def run(what, fragments, expected):
            files = []
            for i, text in enumerate(fragments):
                path = Path(folder) / ('%02d.xml' % i)
                path.write_text(text, encoding='latin-1')
                files.append(str(path))
            done = subprocess.run([program, str(DESCRIPTOR)] + files, text=True, env=env,
                                  stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            word, types, size, walks, plain = (done.stdout.split() + ['?'] * 5)[:5]
            check(what + ': the same document', done.returncode == 0 and word == 'same',
                  done.stdout + done.stderr[-300:])
            check(what + ': %d types' % expected, types == str(expected), types)
            if walks != '-1':
                # Its length and its first element: a walk each.
                check(what + ': the document walked through at most twice',
                      walks in ('1', '2'), walks)
                # Else the counter is not in place and the line above is empty.
                check(what + ': the plain search is counted (%s walks)' % plain,
                      plain.isdigit() and (int(plain) > len(fragments) or not fragments), plain)
            return done.stderr, size

        everything = list(packs.values())
        count = len(set(main_names) | {n for t in everything for n in names(t)})
        check('there are packs, and they add types', len(packs) > 5 and count > len(main_names))
        run('no pack', [], len(set(main_names)))
        _, size = run('all packs', everything, count)
        run('all packs in the opposite order', everything[::-1], count)
        run('all packs twice, as with the stand-in blocks', everything * 2, count)

        # A newer copy stands before the old one, or instead of it.
        orca = packs['ORCA']
        newer = orca.replace('</ResourceType>', '<Contains><ContainsResource name="later"/></Contains></ResourceType>', 1)
        rest = [t for n, t in packs.items() if n != 'ORCA']
        check('the newer copy differs', newer != orca)
        _, other = run('a newer copy instead of the pack', [newer] + rest, count)
        check('a newer copy instead of the pack: its block is the one used', other != size)
        _, both = run('a newer copy before the pack', [newer] + everything, count)
        check('a newer copy before the pack: it wins', both == other, both + ' ' + other)

        for what, text in (('cut off in the middle', orca[:len(orca) // 2]), ('empty', ''),
                           ('not XML', 'a page of a web server')):
            errors, damaged = run('a damaged pack, ' + what, [text] + rest,
                                  count - len(set(names(orca)) - set(main_names)))
            check('a damaged pack, %s: named in the log' % what, '00.xml' in errors, errors)

        # Its block for a code that is there is ignored; its own new one is not.
        known = main_names[-1]
        block = ('<ResourceDescriptor><ResourceType name="%s" applicationType="other"/>'
                 '<ResourceType name="extra" applicationType="extra">'
                 '<ContainedByResource name="%s"/><ContainedByResource name="project"/>'
                 '<ContainedByResource name="nobody"/></ResourceType></ResourceDescriptor>')
        orca_name = names(orca)[0]
        run('a pack that overrides a built-in code', [block % (known, known)] + everything, count + 1)
        run('a pack that overrides another pack', [block % (orca_name, orca_name)] + everything, count + 1)
        run('a pack overridden by another pack', everything + [block % (orca_name, orca_name)], count + 1)

        # Blocks inside a block, a name twice, no name, and a holder that comes
        # later than the block that names it.
        odd = ('<ResourceDescriptor><ResourceType name="outer"><Contains/>'
               '<ResourceType name="inner"><Contains/><ContainedByResource name="outer"/></ResourceType>'
               '</ResourceType><ResourceType/><ResourceType/><ResourceType name="outer"/>'
               '<ResourceType name="early"><ContainedByResource name="late"/>'
               '<ContainedByResource name="inner"/></ResourceType>'
               '<ResourceType name="late"><Contains/></ResourceType></ResourceDescriptor>')
        run('blocks in blocks and names twice', [odd] + everything, count + 5)

    print('%d failure(s)' % len(failures))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
