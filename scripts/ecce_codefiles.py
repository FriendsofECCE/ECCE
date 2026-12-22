"""Where a code's files are (#475): the layered lookup, Python side.

Same search order as Ecce::codeFile in C++ (src/util/genutil/Ecce.C): installed
packs of the user folder, then of the system folder, then the install. Shipped
only in builds with ECCE_CODE_PACKS=ON; callers import it in a try block and
fall back to the install when it is absent. No wx, no ECCE libraries.
"""
import os
import sys

BUILTIN = {
    'cap': 'data/client/cap',
    'codereg': 'scripts/codereg',
    'parsers': 'scripts/parsers',
    'pixmaps': 'data/client/pixmaps',
    'verify': 'data/client/config/verify',
    'help': 'doc/help',
    'properties': 'data/client/config',
}


def ecce_home():
    if os.environ.get('ECCE_HOME'):
        return os.environ['ECCE_HOME']
    return os.path.dirname(os.path.dirname(os.path.realpath(__file__)))


def layer_dirs():
    """(user, system or None); ECCE_PACK_DIRS replaces both."""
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


def pack_roots():
    """Installed pack folders, user layer first, each layer sorted by name."""
    roots = []
    for base in layer_dirs():
        if not base or not os.path.isdir(base):
            continue
        for name in sorted(os.listdir(base)):
            folder = os.path.join(base, name)
            if not name.startswith('.') and os.path.isfile(os.path.join(folder, 'manifest.json')):
                roots.append(folder)
    return roots


def part_dirs(part, home=None):
    """Search folders for a part, highest precedence first, built in last."""
    dirs = [os.path.join(r, part) for r in pack_roots() if os.path.isdir(os.path.join(r, part))]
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
