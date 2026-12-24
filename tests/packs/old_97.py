"""ECCE 9.7.0 as its users have it, taken from the commit of that release.

home(folder)       its scripts, code files and configuration, runnable
new_home(folder)   this tree as the installers lay it out: the files of the
                   packs that come with ECCE are in data/client/packs only
stored()           the stored calculations of its example sets
write_stored(...)  one of them as files
user_folder(...)   a ~/.ECCE of one of its users
"""
import io
import json
import os
import re
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.path.insert(0, str(REPO / 'tools' / 'packs'))
import build_pack                                    # noqa: E402

# v9.7.0 by its commit: a clone without tags has it too.  Another release of the
# 9.7 line: ECCE_UPGRADE_FROM=<tag or commit>.
RELEASE = os.environ.get('ECCE_UPGRADE_FROM') or '9446b406c4bf3e38b2a8efa3d97355e3f7bf42d8'
EXAMPLES = 'data/client/examples'
NAMESPACE = 'http://www.emsl.pnl.gov/ecce:'

# Preferences > Codes of 9.7.0 (a list in its CodeChoice.C).
CODES = ('ECCE-QM', 'ORCA', 'Gaussian-16', 'xTB', 'CREST', 'GROMACS', 'CP2K',
         'NWChem', 'MOPAC', 'QuantumESPRESSO', 'MLP', 'Vina')


def git(*args, **kw):
    return subprocess.run(['git'] + list(args), cwd=str(REPO), stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL, check=True, **kw).stdout


def available():
    """False in a source archive or a shallow clone."""
    try:
        git('cat-file', '-e', RELEASE)
        return True
    except (OSError, subprocess.CalledProcessError):
        return False


def text(path):
    return git('show', '%s:%s' % (RELEASE, path)).decode('utf-8', 'replace')


def extract(folder, *paths):
    folder.mkdir(parents=True, exist_ok=True)
    with tarfile.open(fileobj=io.BytesIO(git('archive', RELEASE, '--', *paths))) as tar:
        tar.extractall(str(folder), filter='data') if hasattr(tarfile, 'data_filter') else tar.extractall(str(folder))


def home(folder):
    extract(folder, 'scripts', 'siteconfig', 'data/client/cap', 'data/client/config')
    return folder


def new_home(folder):
    """No copy of a pack's file outside its pack, so nothing here can pass
    because a file is found in the old place."""
    owned = set()
    for spec in sorted(REPO.glob('packs/*/pack.txt')):
        owned |= {Path(p).resolve() for _part, p in build_pack.tree_files(build_pack.read_spec(spec))}

    def leave_out(base, names):
        return [n for n in names if n == '__pycache__' or (Path(base) / n).resolve() in owned]
    for part in ('scripts', 'siteconfig', 'data/client/cap', 'data/client/config'):
        shutil.copytree(str(REPO / part), str(folder / part), symlinks=True, ignore=leave_out)
    build_pack.unpacked(folder / 'data/client/packs')
    build_pack.descriptors([build_pack.read_spec(p) for p in sorted(REPO.glob('packs/*/pack.txt'))],
                           folder / 'data/client/config')
    return folder


def _blobs(paths):
    """{path: bytes} in one git process; the example sets have thousands of files."""
    ask = ''.join('%s:%s\n' % (RELEASE, p) for p in paths).encode()
    out, at, found = git('cat-file', '--batch', input=ask), 0, {}
    for path in paths:
        end = out.index(b'\n', at)
        size = int(out[at:end].split()[2])
        found[path] = out[end + 1:end + 1 + size]
        at = end + size + 2
    return found


def metadata(data):
    """{name: value} of the folder itself in a .ecce-meta file."""
    found = {}
    for line in data.decode('utf-8', 'replace').split('\n'):
        parts = line.split('\t')
        if len(parts) >= 4 and parts[0] == '.':
            found[parts[1].replace(NAMESPACE, '')] = parts[3]
    return found


def stored():
    """[(folder, metadata, {file below it: bytes or None})]; the bytes of the
    parameters only, the names of all others."""
    names = git('ls-tree', '-r', '--name-only', RELEASE, EXAMPLES, 'tests/apps/fixtures').decode().split('\n')
    tops = [n[:-len('/.ecce-meta')] for n in names if n.endswith('/.ecce-meta')
            and n.split('/')[-2] not in ('Parameters', 'Props', 'Inputs', 'Outputs', 'Anal')]
    wanted, below = [], {}
    for top in tops:
        below[top] = [n for n in names if n.startswith(top + '/')]
        wanted += [n for n in below[top] if n == top + '/.ecce-meta' or n.startswith(top + '/Parameters/')]
    data = _blobs(wanted)
    found = []
    for top in tops:
        meta = metadata(data[top + '/.ecce-meta'])
        if meta.get('contenttype') == 'ecceCalculation':
            found.append((top, meta, {n[len(top) + 1:]: data.get(n) for n in below[top]}))
    return found


def write_stored(top, folder):
    folder = Path(folder)
    names = git('ls-tree', '-r', '--name-only', RELEASE, top + '/').decode().split('\n')[:-1]
    if not names:
        raise RuntimeError('9.7.0 has no ' + top)
    for name, data in _blobs(names).items():
        path = folder / name[len(top) + 1:]
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    return folder


def become(folder, code):
    """A stored calculation of another code: 9.7.0 has examples of ten codes,
    not of GROMACS, CP2K, MLP and the older Gaussians."""
    meta = Path(folder) / '.ecce-meta'
    line = '.\t%sapplication\t\t' % NAMESPACE
    old = meta.read_text(encoding='utf-8')
    new = re.sub(re.escape(line) + '.*', lambda m: line + code, old)
    if new == old:
        raise RuntimeError('%s: no application line' % meta)
    meta.write_text(new, encoding='utf-8')
