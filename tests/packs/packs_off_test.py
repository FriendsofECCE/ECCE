#!/usr/bin/env python3
"""A build with ECCE_CODE_PACKS=OFF installs every file the packs hold (#475).

Run with the OFF build directory: its cmake_install.cmake is what the install
really does, so the EXCLUDE patterns are read from there, not re-derived from
CMakeLists.txt.  Codes that are only a pack (pack_only) or behind a switch
(offer) are exempt.  Exits 77 (skipped) in a build with packs on.
"""
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / 'tools/packs'))
import build_pack  # noqa: E402


def install_rules(script):
    """{source folder: [exclude regexes]} of every install(DIRECTORY) in the generated script."""
    rules = {}
    for line in script.read_text().splitlines():
        m = re.search(r'TYPE DIRECTORY FILES "([^"]+)"(.*)\)$', line)
        if m:
            rx = [r.replace('\\\\', '\\') for r in re.findall(r'REGEX "([^"]+)" EXCLUDE', m.group(2))]
            rules.setdefault(m.group(1).rstrip('/'), []).extend(rx)
    return rules


def installed_codes_xml(script):
    return set(re.findall(r'config/codes" TYPE FILE RENAME "([^"]+)"', script.read_text()))


def check(build):
    script = Path(build) / 'cmake_install.cmake'
    text = script.read_text()
    if 'data/client/packs' in text:
        return None
    rules = install_rules(script)
    codes_xml = installed_codes_xml(script)
    tree = {'cap': 'data/client', 'pixmaps': 'data/client', 'verify': 'data/client',
            'parsers': 'scripts/parsers', 'codereg': 'scripts/codereg'}
    problems = []
    for pack_txt in sorted((REPO / 'packs').glob('*/pack.txt')):
        spec = build_pack.read_spec(pack_txt)
        name = spec['pack']
        if spec['pack_only'] or (spec.get('offer') and name + '.xml' not in codes_xml):
            continue
        for part, path in build_pack.tree_files(spec):
            root = str(REPO / tree[part.split('/')[0]])
            if root not in rules:
                problems.append('%s: %s is under %s, which the install does not copy' % (name, path.relative_to(REPO), root))
                continue
            for rx in rules[root]:
                if re.search(rx, str(path)):
                    problems.append('%s: %s is left out of the install by %s' % (name, path.relative_to(REPO), rx))
        # The code's descriptor block: in the tree's descriptors, or its resource.xml installed.
        if (spec['folder'] / 'resource.xml').exists():
            if name + '.xml' not in codes_xml:
                problems.append('%s: resource.xml is not installed as config/codes/%s.xml' % (name, name))
        elif not spec['retired']:         # retired codes are in no menu, with packs or without
            for fname in build_pack.DESCRIPTORS:
                d = (build_pack.CONFIG / fname).read_text(encoding='latin-1')
                for app in spec.get('fragment', []):
                    if build_pack._block(app, d) is None:
                        problems.append('%s: no block for %s in %s' % (name, app, fname))
    # The install must take the tree's descriptors whole, not the pack-trimmed copies.
    if re.search(r'packs/descriptors/ResourceDescriptor', text):
        problems.append('the OFF install takes the descriptors without the pack blocks')
    return problems


def main():
    if len(sys.argv) != 2:
        sys.exit('usage: packs_off_test.py <OFF build directory>')
    problems = check(sys.argv[1])
    if problems is None:
        print('build has packs on: skipped')
        sys.exit(77)
    for p in problems:
        print('MISSING', p)
    print('%d problem(s)' % len(problems) if problems else 'packs off: nothing left out')
    sys.exit(1 if problems else 0)


if __name__ == '__main__':
    main()
