#!/usr/bin/env python3
"""Build a code pack from the built-in tree (#475).

    build_pack.py SPEC OUTDIR            OUTDIR/<pack>-<version>.zip and .zip.sha256
    build_pack.py SPEC --stub OUTDIR     OUTDIR/<code>.edml, the read-side stand-in
    build_pack.py SPEC --list            tree-relative paths of the pack's files

SPEC is packs/<name>/pack.txt.  The zip is byte-reproducible (fixed times,
sorted members), so CI and a developer build the same file.  Layout and
manifest: docs/claude/codereg/code-pack-manifest-format-475.md.
"""
import argparse
import hashlib
import json
import re
import sys
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]

# Pack part -> where the same files live in the built-in tree.
PARTS = {
    'cap': 'data/client/cap',
    'codereg': 'scripts/codereg',
    'parsers': 'scripts/parsers',
    'pixmaps': 'data/client/pixmaps',
    'verify': 'data/client/config/verify',
}
# What an old calculation needs from the .edml when the pack is absent: the
# stored files' types, the AO order of its orbitals, its basis rules.
STUB_KEEP = ('DataFiles', 'MOOrdering', 'GaussianBasisSetRules')


def read_spec(path):
    spec = {'parts': {}}
    for line in Path(path).read_text().splitlines():
        words = line.split('#', 1)[0].split()
        if not words:
            continue
        key, values = words[0], words[1:]
        if key in PARTS:
            spec['parts'].setdefault(key, []).extend(values)
        elif key == 'codes':
            spec['codes'] = values
        elif key in ('pack', 'version', 'min_ecce', 'fragment'):
            spec[key] = values[0]
        else:
            raise ValueError('%s: unknown key %s' % (path, key))
    return spec


def tree_files(spec):
    """[(pack-relative path, tree Path)] in pack order; a glob matching nothing is an error."""
    out = []
    for part, patterns in spec['parts'].items():
        for pattern in patterns:
            hits = sorted(p for p in (REPO / PARTS[part]).glob(pattern) if p.is_file())
            if not hits:
                raise RuntimeError('%s: no file matches %s/%s' % (spec['pack'], PARTS[part], pattern))
            out += [('%s/%s' % (part, hit.name), hit) for hit in hits]
    return out


def fragment(spec):
    """The code's <ResourceType> block, kept in the archive since it left ResourceDescriptor.xml."""
    app = spec['fragment']
    text = (REPO / 'data/client/config/disabled-codes-archive.txt').read_text(encoding='latin-1')
    match = re.search(r'^  <!-- %s electronic structure.*?</ResourceType>\n' % re.escape(app),
                      text, re.S | re.M)
    if not match:
        raise RuntimeError('no ResourceDescriptor block for ' + app)
    return ('<ResourceDescriptor>\n%s</ResourceDescriptor>\n' % match.group(0)).encode('latin-1')


def collect(spec):
    """({pack-relative path: bytes}, {path: unix mode})."""
    files, modes = {}, {}
    for rel, path in tree_files(spec):
        files[rel] = path.read_bytes()
        modes[rel] = path.stat().st_mode & 0o777
    if spec.get('fragment'):
        files['config/%s.xml' % spec['pack']] = fragment(spec)
    return files, modes


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def manifest(spec, files, **override):
    obj = {'format': 1, 'name': spec['pack'], 'version': spec['version'],
           'min_ecce': spec['min_ecce'], 'codes': spec['codes'],
           'files': [{'path': p, 'sha256': sha256(d)} for p, d in sorted(files.items())]}
    obj.update(override)
    return obj


def write_zip(path, members, modes, manifest_obj=None, raw_manifest=None):
    """members: {name: bytes}; manifest.json goes first unless both manifests are None."""
    with zipfile.ZipFile(str(path), 'w', zipfile.ZIP_DEFLATED) as z:
        if raw_manifest is not None:
            z.writestr(zipfile.ZipInfo('manifest.json', (2026, 1, 1, 0, 0, 0)), raw_manifest)
        elif manifest_obj is not None:
            info = zipfile.ZipInfo('manifest.json', (2026, 1, 1, 0, 0, 0))
            info.external_attr = 0o644 << 16
            z.writestr(info, json.dumps(manifest_obj, indent=1, sort_keys=True) + '\n',
                       zipfile.ZIP_DEFLATED)
        for name in sorted(members):
            info = zipfile.ZipInfo(name, date_time=(2026, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = (modes.get(name, 0o644) & 0o777) << 16
            z.writestr(info, members[name])
    return Path(path)


def build(spec, outdir):
    outdir = Path(outdir)
    outdir.mkdir(parents=True, exist_ok=True)
    files, modes = collect(spec)
    zpath = write_zip(outdir / ('%s-%s.zip' % (spec['pack'], spec['version'])),
                      files, modes, manifest(spec, files))
    (outdir / (zpath.name + '.sha256')).write_text('%s  %s\n' % (sha256(zpath.read_bytes()), zpath.name))
    return zpath


def stub(spec, outdir):
    """One <code>.edml per code: the read side of its .edml, marked with the pack to install."""
    outdir = Path(outdir)
    outdir.mkdir(parents=True, exist_ok=True)
    made = []
    for code in spec['codes']:
        root = ET.parse(str(REPO / PARTS['cap'] / (code + '.edml'))).getroot()
        for child in list(root):
            if child.tag not in STUB_KEEP:
                root.remove(child)
        root.set('missingPack', spec['pack'])
        out = outdir / (code + '.edml')
        out.write_bytes(b'<?xml version="1.0" encoding="utf-8" ?>\n<!-- Generated by '
                        b'tools/packs/build_pack.py: an old calculation of this code opens '
                        b'read-only while its pack is not installed. -->\n'
                        + ET.tostring(root, encoding='utf-8', short_empty_elements=False)
                        .split(b'?>', 1)[-1].lstrip() + b'\n')
        made.append(out)
    # The code's <ResourceType> too: without one a stored calculation is not
    # made a calculation at all. No MenuItem, so New never offers it; the
    # generic icon, as the code's own is in the pack.
    if spec.get('fragment'):
        text = fragment(spec).decode('latin-1')
        text = re.sub(r'[ \t]*<MenuItem>.*?</MenuItem>\n', '', text)
        text = re.sub(r'>[^<>]*\.xpm<', '>calcany.xpm<', text)
        out = outdir / (spec['pack'] + '.xml')
        out.write_bytes(text.encode('latin-1'))
        made.append(out)
    return made


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('spec')
    ap.add_argument('outdir', nargs='?')
    ap.add_argument('--stub', action='store_true')
    ap.add_argument('--list', action='store_true')
    args = ap.parse_args()
    spec = read_spec(args.spec)
    if args.list:
        for _, path in tree_files(spec):
            print(path.relative_to(REPO))
        return 0
    if not args.outdir:
        ap.error('OUTDIR is needed')
    for path in (stub(spec, args.outdir) if args.stub else [build(spec, args.outdir)]):
        print(path)
    return 0


if __name__ == '__main__':
    sys.exit(main())
