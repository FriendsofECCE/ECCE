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
import sys
import zipfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / 'tools' / 'packs'))
import build_pack                                    # noqa: E402

ECCE_VERSION = (REPO / 'data/client/config/Version').read_text().split()[0]
PARTS = build_pack.PARTS


def _codes():
    """Per pack: name, application types; read from packs/<name>/pack.txt, the build's own source."""
    out = {}
    for spec_file in sorted((REPO / 'packs').glob('*/pack.txt')):
        spec = build_pack.read_spec(spec_file)
        out[spec['pack']] = dict(name=spec['pack'], codes=spec['codes'], spec=spec)
    return out


CODES = _codes()


def sha256(data):
    return hashlib.sha256(data).hexdigest()


MODES = {}      # pack-relative path -> unix mode of the tree file, filled by collect()


def collect(code):
    """{pack-relative path: bytes} for a code's real files (modes go to MODES)."""
    files, modes = build_pack.collect(CODES[code]['spec'])
    MODES.update(modes)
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
