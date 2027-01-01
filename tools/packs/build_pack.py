#!/usr/bin/env python3
"""Build a code pack from its own folder and the built-in tree (#475).

    build_pack.py SPEC OUTDIR            OUTDIR/<pack>-<version>.zip and .zip.sha256
    build_pack.py SPEC --stub OUTDIR     OUTDIR/<code>.edml, the read-side stand-in
    build_pack.py SPEC --list            tree-relative paths of the pack's files
    build_pack.py OUTDIR --index         OUTDIR/packs-index.json for the zips in OUTDIR
    build_pack.py OUTDIR --downloads PACKSDIR
                                         OUTDIR: the zips of PACKSDIR for packs that do not
                                         come with ECCE, and their packs-index.json
    build_pack.py OUTDIR --descriptors SPEC...
                                         OUTDIR/ResourceDescriptor*.xml without those packs' codes

SPEC is the pack's pack.txt; how to write one: docs/adding-a-code.md.  The zip is byte-reproducible (fixed times,
sorted members), so CI and a developer build the same file.  Layout and
manifest: docs/claude/codereg/code-pack-manifest-format-475.md.
"""
import argparse
import hashlib
import json
import re
import shutil
import sys
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]

# Pack part -> where the same files live in the built-in tree.
PARTS = {
    'cap': 'data/client/cap',
    'codereg': 'scripts/codereg',
    'forcefield': 'data/client/forcefield',   # parameter files, any type; only in packs
    'parsers': 'scripts/parsers',
    'pixmaps': 'data/client/pixmaps',
    'verify': 'data/client/config/verify',
}
# Parts whose files lie in packs/<name>/<part>/, not in the built-in tree.
OWN_PARTS = ('help', 'properties', 'examples')
# What an old calculation needs from the .edml when the pack is absent: the
# stored files' types, the AO order of its orbitals, its basis rules.
STUB_KEEP = ('DataFiles', 'MOOrdering', 'GaussianBasisSetRules')


def read_spec(path):
    spec = {'parts': {}, 'folder': Path(path).resolve().parent, 'pack_only': False,
            'retired': False}
    for line in Path(path).read_text().splitlines():
        words = line.split('#', 1)[0].split()
        if not words:
            continue
        key, values = words[0], words[1:]
        if key in PARTS or key in OWN_PARTS:
            spec['parts'].setdefault(key, []).extend(values)
        elif key in ('codes', 'fragment'):
            spec[key] = values
        elif key in ('pack_only', 'retired'):
            spec[key] = values == ['yes']
        elif key in ('pack', 'version', 'min_ecce', 'potentials', 'offer'):
            spec[key] = values[0]
        else:
            raise ValueError('%s: unknown key %s' % (path, key))
    return spec


def tree_files(spec):
    """[(pack-relative path, tree Path)] in pack order; a glob matching nothing is an error."""
    out = []
    for part, patterns in spec['parts'].items():
        if part in OWN_PARTS:
            continue                      # collect() takes them
        for pattern in patterns:
            # The pack's own folder first: a pack need not have files in ECCE's tree.
            for base in (spec['folder'] / part, REPO / PARTS[part]):
                hits = sorted(p for p in base.glob(pattern) if p.is_file())
                if hits:
                    break
            if not hits:
                raise RuntimeError('%s: no file matches %s in %s/ of the pack or in %s' %
                                   (spec['pack'], pattern, part, PARTS[part]))
            out += [('%s/%s' % (part, hit.name), hit) for hit in hits]
    return out


CONFIG = REPO / 'data/client/config'
# Both are installed and both list the registered codes (ResourceDescriptor
# reads the Rxn one, CodeFactory::isRegistered both).
DESCRIPTORS = ('ResourceDescriptor.xml', 'ResourceDescriptorRxn.xml')


def _block(app, text):
    return re.search(r'^  <!-- %s electronic structure.*?</ResourceType>\n' % re.escape(app),
                     text, re.S | re.M)


def _holders(name, text):
    """Names of the <ResourceType>s whose <Contains> lists NAME (comments, which
    quote such entries, blanked first)."""
    text = re.sub(r'<!--.*?-->', lambda m: ' ' * len(m.group(0)), text, flags=re.S)
    starts = [(m.start(), m.group(1)) for m in re.finditer(r'<ResourceType name="([^"]+)"', text)]
    out = []
    for m in re.finditer(r'<ContainsResource name="%s"/>' % re.escape(name), text):
        owner = [n for pos, n in starts if pos < m.start()]
        if owner and owner[-1] not in out:
            out.append(owner[-1])
    return out


def live(spec):
    """True when the code is still registered (not archived): in ResourceDescriptor.xml
    or, for a code that is a pack and not pack_only, in its resource.xml."""
    if (spec['folder'] / 'resource.xml').exists():
        return not spec['pack_only']
    text = (CONFIG / DESCRIPTORS[0]).read_text(encoding='latin-1')
    return any(_block(app, text) is not None for app in spec.get('fragment', []))


def _fragment_block(app, spec):
    """A code's <ResourceType> block or blocks: from ResourceDescriptor.xml, listing
    as its parents every type that contains it there (the merge adds a block
    only to those), else from the archive for a retired code.  A pack with a
    resource.xml has its block there and nowhere else."""
    if (spec['folder'] / 'resource.xml').exists():
        blocks = re.findall(r'^  <!--(?:(?!-->).)*-->\n  <ResourceType [^>]*applicationType="%s".*?</ResourceType>\n'
                            % re.escape(app), (spec['folder'] / 'resource.xml').read_text(encoding='latin-1'),
                            re.S | re.M)
        if not blocks:
            raise RuntimeError('%s: no block for %s in resource.xml' % (spec['pack'], app))
        return ''.join(blocks)            # GROMACS: the study, its tasks, the lone calculation
    text = (CONFIG / DESCRIPTORS[0]).read_text(encoding='latin-1')
    match = _block(app, text)
    if match:
        block = match.group(0)
        name = re.search(r'<ResourceType name="([^"]+)"', block).group(1)
        have = re.findall(r'<ContainedByResource name="([^"]+)"/>', block)
        extra = ''.join('          <ContainedByResource name="%s"/>\n' % h
                        for h in _holders(name, text) if h not in have)
        return block.replace('        </ContainedBy>', extra + '        </ContainedBy>', 1)
    text = (CONFIG / 'disabled-codes-archive.txt').read_text(encoding='latin-1')
    match = _block(app, text)
    if not match:
        raise RuntimeError('no ResourceDescriptor block for ' + app)
    return match.group(0)


def fragment(spec):
    """The <ResourceType> blocks of the pack's codes, in one <ResourceDescriptor>
    (G03 carries Gaussian-98 too: its parsers call Gaussian-03 scripts)."""
    blocks = ''.join(_fragment_block(app, spec) for app in spec['fragment'])
    # ECCE offers a type for new calculations by its MenuItem, and opens and
    # imports calculations of one without it.
    if spec['retired']:
        blocks = re.sub(r'[ \t]*<MenuItem>New [^<]*</MenuItem>\n', '', blocks)
        # Preferences > Codes lists retired codes last, under one heading.
        blocks = re.sub(r'(<ResourceType [^>]*>\n)', r'\1    <Category>Older versions</Category>\n', blocks)
    return ('<ResourceDescriptor>\n%s</ResourceDescriptor>\n' % blocks).encode('latin-1')


def descriptors(specs, outdir):
    """The installed ResourceDescriptor*.xml without the blocks of packaged
    live codes, nor their entries in other types' <Contains>."""
    outdir = Path(outdir)
    outdir.mkdir(parents=True, exist_ok=True)
    made = []
    for fname in DESCRIPTORS:
        text = (CONFIG / fname).read_text(encoding='latin-1')
        for app in (a for spec in specs for a in spec.get('fragment', [])):
            match = _block(app, (CONFIG / DESCRIPTORS[0]).read_text(encoding='latin-1'))
            if not match:
                continue                  # archived: not in the installed descriptors
            match = _block(app, text)
            if not match:
                raise RuntimeError('%s: no block for %s' % (fname, app))
            name = re.search(r'<ResourceType name="([^"]+)"', match.group(0)).group(1)
            text = text[:match.start()] + text[match.end():]
            text = re.sub(r'^[ \t]*<ContainsResource name="%s"/>\n' % re.escape(name), '', text,
                          flags=re.M)
        out = outdir / fname
        out.write_bytes(text.encode('latin-1'))
        made.append(out)
    return made


def check_dialogs(spec, files):
    """Every Theory and Run Type dialog an .edml of the pack names has its .dlg
    in the pack (#1571): the Calculation Editor draws that one, and the
    wxPython fallback is no longer shipped.  A fragment a .dlg includes is in
    the pack or in the core's scripts/codereg."""
    missing = []
    for rel, data in sorted(files.items()):
        if rel.startswith('cap/') and rel.endswith('.edml'):
            text = data.decode('latin-1')
            for kind, name in re.findall(r'(theory|runtype)dialog="([^"]*)"', text):
                dlg = 'codereg/%s.dlg' % name.rsplit('.', 1)[0] if name else None
                if dlg and dlg not in files:
                    missing.append('%s names the %s dialog %s, and the pack has no %s'
                                   % (rel, 'Theory' if kind == 'theory' else 'Run Type', name, dlg))
        if rel.startswith('codereg/') and rel.endswith(('.dlg', '.dlgi')):
            for name in re.findall(r'^\s*include\s+.*?\bfile="?([^"\s]+)', files[rel].decode('utf-8'), re.M):
                if 'codereg/' + name not in files and not (REPO / PARTS['codereg'] / name).is_file():
                    missing.append('%s includes %s, which is neither in the pack nor in %s'
                                   % (rel, name, PARTS['codereg']))
    if missing:
        raise RuntimeError('%s: %s' % (spec['pack'], '; '.join(missing)))


def collect(spec):
    """({pack-relative path: bytes}, {path: unix mode})."""
    files, modes = {}, {}
    for rel, path in tree_files(spec):
        files[rel] = path.read_bytes()
        modes[rel] = path.stat().st_mode & 0o777
    check_dialogs(spec, files)
    if spec.get('fragment'):
        files['config/%s.xml' % spec['pack']] = fragment(spec)
    files.update(help_pages(spec))
    files.update(properties(spec))
    files.update(example_sets(spec))
    return files, modes


def properties(spec):
    """The pack's property keys and panels, checked: ECCE only skips a faulty one."""
    folder = spec['folder'] / 'properties'
    out = {'properties/' + n: (folder / n).read_bytes() for n in spec['parts'].get('properties', [])}
    keys = _property_keys(CONFIG / 'properties')
    if 'properties/properties' in out:
        own = _property_keys(folder / 'properties')
        if own & keys:
            raise RuntimeError('%s: ECCE has the property %s already' % (spec['pack'], ', '.join(sorted(own & keys))))
        keys |= own
    if 'properties/panels.xml' in out:
        names = [e.text for e in ET.parse(str(CONFIG / 'PropertyPanelDescriptor.xml')).iterfind('PropertyPanel/name')]
        for panel in ET.fromstring(out['properties/panels.xml']).iterfind('PropertyPanel'):
            name = panel.findtext('name')
            unknown = [p.get('name') for p in panel.iterfind('property') if p.get('name') and p.get('name') not in keys]
            if not name or not panel.findtext('class') or name in names or unknown:
                raise RuntimeError('%s: panel %s needs a name of its own, a class and known properties %s' % (
                    spec['pack'], name, unknown))
    return out


MACHINE_PATH = re.compile(rb'/home/|/Users/|/tmp/ecce_')


def example_sets(spec):
    """{examples/<set>/...: bytes} of the folders `examples` names, checked:
    ECCE only leaves out what it cannot open. The form is that of
    data/client/examples (code-pack-manifest-format-475.md)."""
    out = {}
    names = spec['parts'].get('examples', [])
    taken = {}
    for text in sorted((REPO / 'data/client/examples').glob('*/set.txt')):
        taken[text.parent.name] = _project(text)
    for name in names:
        folder = spec['folder'] / 'examples' / name
        where = '%s: examples/%s' % (spec['pack'], name)
        lines = (folder / 'set.txt').read_text(encoding='utf-8').splitlines() if (folder / 'set.txt').is_file() else []
        if '/' in name or len(lines) < 2 or not lines[0].strip() or not lines[1].strip():
            raise RuntimeError('%s needs a set.txt: title, description, then <folder>|<topic> lines' % where)
        if name in taken or _project(folder / 'set.txt') in taken.values():
            raise RuntimeError('%s: ECCE or this pack has a set of that folder or title already' % where)
        taken[name] = _project(folder / 'set.txt')
        topics = [l.split('|', 1)[0] for l in lines[2:] if '|' in l and not l.startswith('#')]
        examples = [d for d in _folders(folder) if d.name not in topics]
        for topic in topics:
            examples += _folders(folder / topic)
        if not examples:
            raise RuntimeError('%s holds no example' % where)
        for example in examples:
            _check_example(example, where)
        for path in sorted(folder.rglob('*')):
            if path.is_symlink():
                raise RuntimeError('%s: %s is a link' % (where, path.name))
            if path.is_file() and '__pycache__' not in path.parts:
                out['examples/' + path.relative_to(folder.parent).as_posix()] = path.read_bytes()
    return out


def _project(set_txt):
    """The name of the project ECCE makes of a set (treeName in CalcMgr.C)."""
    return set_txt.read_text(encoding='utf-8').splitlines()[0].replace(' ', '_')


def _folders(folder):
    if not folder.is_dir():
        raise RuntimeError('%s is not a folder' % folder)
    return sorted(p for p in folder.iterdir() if p.is_dir())


def _check_example(folder, where):
    """An example is the output and stored/: the calculation ECCE made of it."""
    if folder.name.startswith('gromacs-'):
        return                            # a run folder, which ECCE imports as it is
    stored = folder / 'stored'
    calcs = _folders(stored) if stored.is_dir() else []
    if len(calcs) != 1 or not (stored / 'stamp').is_file() or not (calcs[0] / '.ecce-meta').is_file():
        raise RuntimeError('%s: %s has no stored calculation (stored/stamp and one stored/<name>/.ecce-meta)'
                           % (where, folder.name))
    # A fourth field marks a copy stored anew from the same output.
    stamp = (stored / 'stamp').read_text().split('\n')[0].split()[:3]
    # The size saves hashing every file.
    size = stamp[-1] if stamp else ''
    if not any(str(p.stat().st_size) == size and _stamp(p.read_bytes()) == ' '.join(stamp)
               for p in folder.iterdir() if p.is_file()):
        raise RuntimeError('%s: %s: no file beside stored/ is the output of its stamp' % (where, folder.name))
    for path in sorted(stored.rglob('*')):
        # A copy of a file beside stored/ is the program's own text.
        if path.is_file() and not (folder / path.name).exists() and MACHINE_PATH.search(path.read_bytes()):
            raise RuntimeError('%s: %s holds a path of the machine it was made on'
                               % (where, path.relative_to(folder.parent)))


def _stamp(data):
    """StoredCalcCopy::stampOf: 64-bit FNV-1a with ECCE's own start value, and the size."""
    value = 1469598103934665603
    for byte in data:
        value = ((value ^ byte) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return '1 %x %d' % (value, len(data))


def _property_keys(path):
    keys = set()
    for line in path.read_text(encoding='latin-1').splitlines():
        if line.strip() and not line.startswith('#'):
            fields = [f for f in line.split('\t') if f.strip()]
            if len(fields) < 5:
                raise RuntimeError('%s: not a property: %s' % (path, line))
            keys.add(fields[2].strip())
    return keys


def help_pages(spec):
    """{help/<page>.html: bytes} from packs/<name>/help/<page>.md, and the
    pictures in its img/, as the build renders help/src."""
    out = {}
    if 'help' not in spec['parts']:
        return out
    sys.path.insert(0, str(REPO / 'help'))
    import html
    import render
    src = spec['folder'] / 'help'
    for name in spec['parts']['help']:
        title, body = render.convert((src / name).read_text(encoding='utf-8'), lambda p: (src / p).exists())
        page = render.PAGE % {'title': html.escape(title), 'body': body}
        out['help/%s.html' % Path(name).stem] = page.encode('utf-8')
    for picture in sorted((src / 'img').glob('*')):
        out['help/img/' + picture.name] = picture.read_bytes()
    return out


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def manifest(spec, files, **override):
    obj = {'format': 1, 'name': spec['pack'], 'version': spec['version'],
           'min_ecce': spec['min_ecce'], 'codes': spec['codes'],
           'files': [{'path': p, 'sha256': sha256(d)} for p, d in sorted(files.items())]}
    if 'potentials' in spec:
        obj['potentials'] = potentials(spec, files)
    obj.update(override)
    return obj


POTENTIAL_KEYS = ('file', 'elements', 'source', 'licence', 'origin', 'package')


def potentials(spec, files):
    """The data files the pack uses and does not carry, from its own list."""
    entries = json.loads(files['parsers/' + spec['potentials']].decode('utf-8'))
    for entry in entries:
        lost = [k for k in POTENTIAL_KEYS if not entry.get(k)]
        if lost:
            raise RuntimeError('%s: potential %s has no %s' % (spec['pack'], entry.get('file'), ', '.join(lost)))
    return [{k: e[k] for k in POTENTIAL_KEYS} for e in entries]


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


def preinstalled(path=REPO / 'packs/preinstalled.txt'):
    """The names in the list of packs that come with ECCE."""
    lines = Path(path).read_text().splitlines()
    return [name for name in (line.split('#', 1)[0].strip() for line in lines) if name]


def unpacked(outdir, without=()):
    """OUTDIR/<name>/ for every pack that comes with ECCE, less those of WITHOUT, as `ecce-pack
    install` would leave it. OUTDIR is made anew: a pack taken off the list
    must not stay in a build tree and so in the packages."""
    outdir = Path(outdir)
    shutil.rmtree(str(outdir), ignore_errors=True)
    made = []
    for name in (n for n in preinstalled() if n not in without):
        spec = read_spec(REPO / 'packs' / name / 'pack.txt')
        files, modes = collect(spec)
        folder = outdir / spec['pack']
        for rel, data in files.items():
            path = folder / rel
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
            path.chmod(0o755 if modes.get(rel, 0) & 0o111 else 0o644)
        (folder / 'manifest.json').write_bytes(
            json.dumps(manifest(spec, files), indent=1, sort_keys=True).encode('utf-8') + b'\n')
        made.append(folder)
    return made


def index(outdir):
    """OUTDIR/packs-index.json listing every zip in OUTDIR, which `ecce-pack`
    reads through ECCE_PACK_INDEX; urls are relative, so the folder (or the
    release assets it is uploaded as) is the index with its packs."""
    outdir = Path(outdir)
    packs = []
    for zpath in sorted(outdir.glob('*.zip')):
        data = zpath.read_bytes()
        with zipfile.ZipFile(str(zpath)) as z:
            man = json.loads(z.read('manifest.json').decode('utf-8'))
        packs.append({'name': man['name'], 'version': man['version'], 'min_ecce': man['min_ecce'],
                      'codes': man['codes'], 'size': len(data), 'sha256': sha256(data),
                      'url': zpath.name})
    out = outdir / 'packs-index.json'
    out.write_text(json.dumps({'format': 1, 'packs': packs}, indent=1, sort_keys=True) + '\n')
    return out


def downloads(packsdir, outdir):
    """OUTDIR anew with the zip (+ .sha256) of every pack not in
    packs/preinstalled.txt and their packs-index.json: the files to upload as
    assets of the release, where ecce-pack looks when ECCE_PACK_INDEX is unset."""
    packsdir, outdir = Path(packsdir), Path(outdir)
    shutil.rmtree(str(outdir), ignore_errors=True)
    outdir.mkdir(parents=True)
    shipped = set(preinstalled())
    for path in sorted((REPO / 'packs').glob('*/pack.txt')):
        spec = read_spec(path)
        if spec['pack'] in shipped:
            continue
        name = '%s-%s.zip' % (spec['pack'], spec['version'])
        if not (packsdir / name).exists():
            if 'offer' in spec:     # its switch is off in this build
                continue
            raise FileNotFoundError('%s: no %s (build the pack first)' % (packsdir, name))
        for fname in (name, name + '.sha256'):
            shutil.copy2(str(packsdir / fname), str(outdir / fname))
    return index(outdir)


def stub(spec, outdir):
    """One <code>.edml per code: the read side of its .edml, marked with the pack to install."""
    outdir = Path(outdir)
    outdir.mkdir(parents=True, exist_ok=True)
    made = []
    for code in spec['codes']:
        own = Path(spec['folder']) / 'cap' / (code + '.edml')
        source = own if own.exists() else REPO / PARTS['cap'] / (code + '.edml')
        root = ET.parse(str(source)).getroot()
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
    ap.add_argument('--index', action='store_true',
                    help='write OUTDIR (here the first argument)/packs-index.json for its zips')
    ap.add_argument('--preinstalled', action='store_true',
                    help='unpack to OUTDIR (here the first argument) the packs of packs/preinstalled.txt')
    ap.add_argument('--downloads', metavar='PACKSDIR',
                    help='copy to OUTDIR (here the first argument) the zips of PACKSDIR of packs that do not come with ECCE, and index them')
    ap.add_argument('--without', nargs='+', default=[], metavar='NAME',
                    help='with --preinstalled: not these packs (an "offer" switch that is off)')
    ap.add_argument('--descriptors', nargs='+', metavar='SPEC',
                    help='write to OUTDIR (here the first argument) the descriptors without these specs\' codes')
    # Older Pythons (3.9) take "SPEC --stub OUTDIR" for one argument too many.
    args = ap.parse_intermixed_args()
    if args.index:
        print(index(args.spec))
        return 0
    if args.downloads:
        print(downloads(args.downloads, args.spec))
        return 0
    if args.preinstalled:
        for path in unpacked(args.spec, args.without):
            print(path)
        return 0
    if args.descriptors:
        for path in descriptors([read_spec(s) for s in args.descriptors], args.spec):
            print(path)
        return 0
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
