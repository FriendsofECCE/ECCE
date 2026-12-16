#!/usr/bin/env python3
"""Build code-pack zips from a code's real files in the tree (#475).

    make_fixture.py OUTDIR [--code G09]     writes every fixture below

Each fixture is a zip with a manifest.json (docs/claude/codereg/
code-pack-manifest-format-475.md).  The bad ones are bad in exactly one way,
so a test can name the exit code it expects.  Nothing here needs ECCE built.
"""
import argparse
import hashlib
import json
import re
import zipfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
ECCE_VERSION = (REPO / 'data/client/config/Version').read_text().split()[0]

# Pack part -> where the same files live in the built-in tree.
PARTS = {
    'cap': 'data/client/cap',
    'codereg': 'scripts/codereg',
    'parsers': 'scripts/parsers',
    'pixmaps': 'data/client/pixmaps',
    'verify': 'data/client/config/verify',
}
# Per code: pack name, application types, glob patterns per part.
CODES = {
    'G09': dict(
        name='G09', codes=['Gaussian-09'],
        globs={'cap': ['Gaussian-09.edml'], 'codereg': ['ged09*.py'],
               'parsers': ['Gaussian-09.expt', 'ai.gauss09', 'g09.tpl', 'gaussian-09.*',
                           'gaussian_09_trace.py', 'std2Gaussian-09', 'wrGaussian09GBS.py'],
               'pixmaps': ['calcgaussian09.xpm'], 'verify': ['Gaussian-09.words']},
        # No block in ResourceDescriptor.xml since 2026-10-20; the retired
        # one is in the archive and becomes the pack's fragment.
        fragment='Gaussian-09'),
}


def sha256(data):
    return hashlib.sha256(data).hexdigest()


MODES = {}      # pack-relative path -> unix mode of the tree file, filled by collect()


def collect(code):
    """{pack-relative path: bytes} for a code's real files (modes go to MODES)."""
    spec = CODES[code]
    files = {}
    for part, patterns in spec['globs'].items():
        for pattern in patterns:
            hits = sorted((REPO / PARTS[part]).glob(pattern))
            if not hits:
                raise RuntimeError('%s: no file matches %s/%s' % (code, PARTS[part], pattern))
            for hit in hits:
                if hit.is_file():
                    files['%s/%s' % (part, hit.name)] = hit.read_bytes()
                    MODES['%s/%s' % (part, hit.name)] = hit.stat().st_mode & 0o777
    app = spec['fragment']
    text = (REPO / 'data/client/config/disabled-codes-archive.txt').read_text(encoding='latin-1')
    match = re.search(r'^  <!-- %s electronic structure.*?</ResourceType>\n' % re.escape(app),
                      text, re.S | re.M)
    if not match:
        raise RuntimeError('no ResourceDescriptor block for ' + app)
    files['config/%s.xml' % spec['name']] = ('<ResourceDescriptor>\n%s</ResourceDescriptor>\n'
                                              % match.group(0)).encode('latin-1')
    return files


def manifest(code, version='1.0.0', min_ecce='9.7.0', files=None, name=None, codes=None):
    spec = CODES[code]
    return {'format': 1, 'name': name or spec['name'], 'version': version,
            'min_ecce': min_ecce, 'codes': codes or spec['codes'],
            'files': [{'path': p, 'sha256': sha256(d)} for p, d in sorted(files.items())]}


def write_zip(path, members, manifest_obj=None, raw_manifest=None):
    """members: {name: bytes}; manifest.json is added unless both manifests are None."""
    with zipfile.ZipFile(str(path), 'w', zipfile.ZIP_DEFLATED) as z:
        if raw_manifest is not None:
            z.writestr('manifest.json', raw_manifest)
        elif manifest_obj is not None:
            z.writestr('manifest.json', json.dumps(manifest_obj, indent=1, sort_keys=True))
        for name, data in members.items():
            info = zipfile.ZipInfo(name, date_time=(2026, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = (MODES.get(name, 0o644) & 0o777) << 16
            z.writestr(info, data)
    return Path(path)


def build_all(out, code='G09'):
    """Write every fixture into out; returns {kind: Path}."""
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    files = collect(code)
    spec = CODES[code]
    made = {}

    def put(kind, **kw):
        made[kind] = write_zip(out / (kind + '.zip'), **kw)

    put('good', members=files, manifest_obj=manifest(code, files=files))
    put('older', members=files, manifest_obj=manifest(code, '0.9.0', files=files))
    put('newer', members=files, manifest_obj=manifest(code, '1.1.0', files=files))

    # The manifest lists a file the zip does not hold.
    gone = sorted(files)[0]
    put('missing_file', members={k: v for k, v in files.items() if k != gone},
        manifest_obj=manifest(code, files=files))

    # A zip cut off in the middle of its data.
    good = made['good'].read_bytes()
    (out / 'truncated.zip').write_bytes(good[:len(good) * 2 // 3])
    made['truncated'] = out / 'truncated.zip'

    # One file's bytes differ from the SHA-256 in the manifest.
    tampered = dict(files)
    victim = sorted(k for k in files if k.startswith('parsers/'))[0]
    tampered[victim] = files[victim] + b'\n# tampered\n'
    put('wrong_sha', members=tampered, manifest_obj=manifest(code, files=files))

    put('no_manifest', members=files)
    put('bad_manifest', members=files, raw_manifest='{ not json')
    put('newer_ecce', members=files, manifest_obj=manifest(code, min_ecce='99.0.0', files=files))

    evil = dict(files)
    evil['../escaped.txt'] = b'outside\n'
    put('traversal', members=evil, manifest_obj=manifest(code, files=evil))
    absolute = dict(files)
    absolute['/tmp/ecce-pack-absolute.txt'] = b'outside\n'
    put('absolute_path', members=absolute, manifest_obj=manifest(code, files=absolute))

    # Executables that are not ECCE scripts.
    elf = dict(files)
    elf['parsers/helper-binary'] = b'\x7fELF\x02\x01\x01' + b'\0' * 64
    MODES['parsers/helper-binary'] = 0o755
    put('elf_binary', members=elf, manifest_obj=manifest(code, files=elf))
    badshebang = dict(files)
    badshebang['parsers/run-me'] = b'#!/usr/bin/ruby\nputs 1\n'
    MODES['parsers/run-me'] = 0o755
    put('bad_shebang', members=badshebang, manifest_obj=manifest(code, files=badshebang))
    outside = dict(files)
    outside['pixmaps/tool.sh'] = b'#!/bin/sh\necho hi\n'
    MODES['pixmaps/tool.sh'] = 0o755
    put('script_outside_scripts', members=outside, manifest_obj=manifest(code, files=outside))
    nulscript = dict(files)
    nulscript['codereg/blob.dat'] = b'data\0data'
    put('binary_in_codereg', members=nulscript, manifest_obj=manifest(code, files=nulscript))

    # A different pack that claims the same code.
    put('duplicate_code', members=files,
        manifest_obj=manifest(code, name=spec['name'] + '-copy', files=files))
    return made


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('outdir')
    ap.add_argument('--code', default='G09', choices=sorted(CODES))
    args = ap.parse_args()
    for kind, path in sorted(build_all(args.outdir, args.code).items()):
        print('%-15s %s' % (kind, path))


if __name__ == '__main__':
    main()
