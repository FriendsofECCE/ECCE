"""Where a code's files are (#475): the layered lookup, Python side.

Same search order as Ecce::codeFile in C++ (src/util/genutil/Ecce.C): installed
packs of the user folder, then of the system folder, then the packs that come
with ECCE, then the install. Shipped
only in builds with ECCE_CODE_PACKS=ON; callers import it in a try block and
fall back to the install when it is absent. No wx, no ECCE libraries.
"""
import json
import os
import re
import sys

BUILTIN = {
    'cap': 'data/client/cap',
    'codereg': 'scripts/codereg',
    'parsers': 'scripts/parsers',
    'pixmaps': 'data/client/pixmaps',
    'verify': 'data/client/config/verify',
    'help': 'doc/help',
    'properties': 'data/client/config',
    'examples': 'data/client/examples',
}


def ecce_home():
    if os.environ.get('ECCE_HOME'):
        return os.environ['ECCE_HOME']
    return os.path.dirname(os.path.dirname(os.path.realpath(__file__)))


def layer_dirs():
    """(user, system or None); ECCE_PACK_DIRS replaces both (its third entry: shipped_dir)."""
    override = os.environ.get('ECCE_PACK_DIRS')
    if override:
        parts = [p for p in override.split(os.pathsep) if p]
        return (parts[0] if parts else None), (parts[1] if len(parts) > 1 else None)
    if sys.platform == 'win32':
        return (os.path.join(os.environ.get('LOCALAPPDATA', os.path.expanduser('~')), 'ECCE', 'packs'),
                os.path.join(os.environ.get('ProgramData', 'C:\\ProgramData'), 'ECCE', 'packs'))
    if sys.platform == 'darwin':
        return (os.path.expanduser('~/Library/Application Support/ECCE/packs'),
                '/Library/Application Support/ECCE/packs')
    data = os.environ.get('XDG_DATA_HOME') or os.path.expanduser('~/.local/share')
    return os.path.join(data, 'ecce', 'packs'), '/opt/ecce/packs'


def shipped_dir(home=None):
    """The packs that come with ECCE; a third entry of ECCE_PACK_DIRS replaces
    the folder, for a test of a missing pack."""
    parts = [p for p in os.environ.get('ECCE_PACK_DIRS', '').split(os.pathsep) if p]
    if len(parts) > 2:
        return parts[2]
    return os.path.join(home or ecce_home(), 'data', 'client', 'packs')


def version_key(text):
    """'9.7.0-dev' -> (9, 7); letters after the numbers are ignored."""
    nums = []
    for part in str(text).split('-')[0].split('.'):
        match = re.match(r'\d+', part)
        nums.append(int(match.group()) if match else 0)
    while len(nums) > 1 and nums[-1] == 0:
        nums.pop()
    return tuple(nums)


def pack_version(folder):
    """version_key of an installed pack; () when its manifest cannot be read."""
    try:
        with open(os.path.join(folder, 'manifest.json'), encoding='utf-8') as handle:
            return version_key(json.load(handle)['version'])
    except (OSError, ValueError, KeyError, TypeError):
        return ()


def _packs_in(base):
    if not base or not os.path.isdir(base):
        return []
    folders = [os.path.join(base, name) for name in sorted(os.listdir(base)) if not name.startswith('.')]
    return [f for f in folders if os.path.isfile(os.path.join(f, 'manifest.json'))]


def pack_roots(home=None, user=True):
    """Folders of the packs in use: user layer, system layer, then those that
    come with ECCE, each layer sorted by name. Of a pack that comes with ECCE
    only one copy is used, the user's or the system's if it is newer: an old
    download must not outlive an update of ECCE. USER false: without the user
    layer, for what every user of the machine has."""
    roots = [f for base in layer_dirs()[0 if user else 1:] for f in _packs_in(base)]
    for mine in _packs_in(shipped_dir(home)):
        name, version = os.path.basename(mine), pack_version(mine)
        same = [f for f in roots if os.path.basename(f) == name]
        newer = [f for f in same if pack_version(f) > version]
        roots = [f for f in roots if f not in same or f in newer]
        if not newer:
            roots.append(mine)
    return roots


def part_dirs(part, home=None):
    """Search folders for a part, highest precedence first, built in last."""
    dirs = [os.path.join(r, part) for r in pack_roots(home) if os.path.isdir(os.path.join(r, part))]
    dirs.append(os.path.join(home or ecce_home(), *BUILTIN[part].split('/')))
    return dirs


def code_file(part, name, home=None):
    """Path of name in the first folder that has it; the built-in path when none does."""
    dirs = part_dirs(part, home)
    for folder in dirs[:-1]:
        path = os.path.join(folder, name)
        if os.path.exists(path):
            return path
    return os.path.join(dirs[-1], name)


def extend_sys_path(*parts, home=None):
    """Put the pack folders of the given parts on sys.path, ahead of the install's.

    Modules a pack's scripts import are found next to them; the install's
    own folder stays reachable through the script directory or ECCE_HOME.
    """
    for part in parts:
        for folder in reversed(part_dirs(part, home)[:-1]):
            if folder not in sys.path:
                sys.path.insert(0, folder)
