"""Shared byte operations for model-to-input generators and launch helpers."""
import math
import os
import re
import sys

from nwchem_parse import at, configure_streams, match, numeric, write

WS = b" \t\n\r\f\v"
configure_streams()


def num(value, integer=False):
    if isinstance(value, bytes):
        return numeric(value, integer)
    try:
        return int(value) if integer else value
    except (ValueError, OverflowError):
        return 0


def iterations(value):
    # Fractional bounds include the final integer below them.
    try:
        return max(0, math.ceil(num(value)))
    except (ValueError, OverflowError):
        return 0


def raw(value):
    if isinstance(value, bytes):
        return value
    # Perl's stringification uses fifteen significant digits and folds -0.
    if isinstance(value, float) and value == 0:
        return b'0'
    return (format(value, '.15g').replace('inf', 'Inf').replace('nan', 'NaN') if isinstance(value, float) else str(value)).encode('ascii')


def read_model(source, sections_enabled=True):
    top, sections, lists = {}, {}, {}
    list_tags = {b'CoordCommands': b'Command', b'PmfSelections': b'PmfSelection',
                 b'PmfDirectives': b'PmfDirective', b'AtomLinks': b'Link',
                 b'CounterIons': b'Ion', b'ForceFieldFiles': b'File',
                 b'ForceFieldDirectories': b'Directory', b'FixAtomCmds': b'Command'}
    section_tags = (b'Interaction', b'Constraints', b'Optimize', b'Control',
                    b'Dynamics', b'Thermodynamics', b'Files')
    fields = rb'^\s*<([^>]*)>([^<]*)</([^>]*)>\s*$'
    source = iter(source)

    def read_list(tag):
        values = []
        for line in source:
            if match(rb'^\s*</' + tag + b'>', line):
                break
            m = match(rb'^\s*<' + list_tags[tag] + rb'>([^<]*)</' + list_tags[tag] + rb'>\s*$', line)
            if m:
                values.append(m[1])
        lists[tag] = values

    for line in source:
        m = match(fields, line)
        if m:
            top[m[1]] = m[2]
            continue
        m = match(rb'^\s*<([^>]+)>', line)
        if not m:
            continue
        tag = m[1]
        if not sections_enabled and tag in list_tags:
            read_list(tag)
        elif sections_enabled and tag in section_tags:
            section = sections.setdefault(tag, {})
            for line in source:
                if match(rb'^\s*</' + tag + b'>', line):
                    break
                m = match(fields, line)
                if m:
                    section[m[1]] = m[2]
                elif tag == b'Constraints' and match(rb'^\s*<FixAtomCmds>', line):
                    read_list(b'FixAtomCmds')
    return top, sections, lists


def file_error(message, site, status=255):
    sys.stderr.buffer.write(message + b' at ' + os.fsencode(sys.argv[0]) +
                            b' line ' + raw(site) + b'.\n')
    sys.exit(status)
