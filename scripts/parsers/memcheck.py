"""The memory per core an input asks for, against what a node gives.

Launch::postProcessInput writes memPerCoreMB, memLimitFrom and machineRef into
the launchpp's parameter file when the machine's job script header or its
queue says how much one core may use.  A code's launchpp reads its own memory
setting and calls warn(); the text goes after ECCE-LAUNCH-WARNING, so the user
decides (a job that asks for more is often killed by the scheduler, or waits).
"""
import re

_UNITS = {'b': 1e-6, 'w': 8e-6, 'kb': 1e-3, 'mb': 1.0, 'gb': 1e3, 'tb': 1e6,
          'kw': 8e-3, 'mw': 8.0, 'gw': 8e3, 'tw': 8e6}


def params(path):
    """The key: value lines of the parameter file, as text."""
    found = {}
    try:
        with open(path, encoding='utf-8', errors='replace') as stream:
            for line in stream:
                if ':' in line:
                    key, value = line.split(':', 1)
                    found[key.strip()] = value.strip()
    except (OSError, TypeError):
        pass
    return found


def to_mb(number, unit):
    """Gaussian's and NWChem's units (words are 8 bytes); None if unknown."""
    factor = _UNITS.get(unit.lower())
    return None if factor is None else float(number) * factor


def warn(param, asked_mb, code, setting, fix):
    """Print the warning when asked_mb (per core) exceeds the node's share."""
    try:
        limit = float(param.get('memPerCoreMB', '0'))
    except ValueError:
        return False
    if limit <= 0 or asked_mb is None or asked_mb <= limit:
        return False
    machine = param.get('machineRef') or param.get('machineName') or 'this machine'
    print('ECCE-LAUNCH-WARNING')
    print('The job asks for more memory per core than a node gives:')
    print('')
    print('%s asks for %d MB per core (%s); the nodes of %s give %d MB, from %s.'
          ' The scheduler may stop the job or keep it waiting. %s'
          % (code, round(asked_mb), setting, machine, round(limit),
             param.get('memLimitFrom', 'the machine settings'),
             fix % {'gb': '%.1f' % (limit / 1000.0), 'gbint': '%d' % (limit // 1000)}))
    return True


def orca(deck_text):
    """%maxcore N: MB per core."""
    m = re.search(r'(?mi)^\s*%maxcore\s+(\d+(?:\.\d*)?)', deck_text)
    return float(m.group(1)) if m else None


def gaussian(deck_text, procs):
    """%mem=N[unit] is for the whole job (default unit 8-byte words); per core."""
    m = re.search(r'(?mi)^\s*%mem\s*=\s*(\d+(?:\.\d*)?)\s*([a-z]*)', deck_text)
    if not m:
        return None
    total = to_mb(m.group(1), m.group(2) or 'w')
    shared = re.search(r'(?mi)^\s*%nproc(?:shared)?\s*=\s*(\d+)', deck_text)
    cores = int(shared.group(1)) if shared else max(procs, 1)
    return None if total is None else total / max(cores, 1)


def nwchem(deck_text):
    """memory [total] N [unit]: per process (default unit 8-byte words)."""
    m = re.search(r'(?mi)^\s*memory\s+(?:total\s+)?(\d+(?:\.\d*)?)\s*([a-z]*)', deck_text)
    if not m:
        return None
    return to_mb(m.group(1), m.group(2) or 'w')
