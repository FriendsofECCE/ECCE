"""Emit NWChem library names or the stored exponents and coefficients."""

import re
import sys
from xtb_parse import number


def wrNWChem(bs, binary=False):
    def write(template, *values):
        if binary:
            # Gaussian's imported exponents and coefficients are passthrough
            # bytes; field widths must count bytes, including malformed UTF-8.
            values = tuple(value.encode('utf-8') if isinstance(value, str)
                           else value for value in values)
            sys.stdout.buffer.write(template.encode('ascii') % values)
        else:
            sys.stdout.write(template % values)

    def matches(pattern, value):
        if isinstance(value, bytes):
            pattern = pattern.encode('ascii')
        return re.search(pattern, value, re.I | re.ASCII)

    # Use explicit primitives for library sets that cannot stand in for the
    # stored basis: aug-cc-pwCV*, aug-pV7Z, aug-mcc-pV8Z, 5Z and up, and
    # d-aug-cc-pVQZ. Other aug-/d-aug-/-pCV/IGLO names were measured by
    # tests/basisload/nwchem_library_check.py; extend only on evidence.
    explicit = any(matches(pattern, name)
                   for atom, name in bs.get('name_gbs', {}).items()
                   if 'coordinants' not in atom
                   for pattern in (r'^\s*"\s*aug-cc-pwCV',
                                   r'^\s*"\s*(d-)?aug-.*V\(?[5-8][+Z]',
                                   r'^\s*"\s*d-aug-.*VQZ', r'-pcv[5-8]'))
    if 'name_gbs' not in bs or explicit:
        for part, label in (('gbs', 'ao'), ('dftXCfitting', 'xc'),
                            ('dftCDfitting', 'cd')):
            if part not in bs:
                continue
            gbs = dict(bs[part])
            coords = gbs.pop('coordinants', '')
            gbs.pop('polarization', None)
            write('basis "%s basis" %s print\n', label, coords)
            # Element order must be stable across otherwise identical decks.
            for atom in sorted(gbs):
                for shell, rows in gbs[atom]:
                    write('%s    %s\n', atom, shell)
                    for row in rows:
                        for value in row:
                            write('%19s', value)
                        write('\n')
            if gbs:
                write('END\n')
        if 'ecp' in bs:
            write('ECP\n')
            for atom in sorted(k for k in bs['ecp'] if k != 'polarization'):
                nelec, components = bs['ecp'][atom]
                write('%s nelec %s\n', atom, nelec)
                for shell, primitives in components:
                    once = True
                    for prim in primitives:
                        exponent = number(prim['GaussExponent'].decode('utf-8', 'replace')
                                          if binary else prim['GaussExponent'])
                        coefficient = number(prim['Coefficient'].decode('utf-8', 'replace')
                                             if binary else prim['Coefficient'])
                        if exponent != 0 and coefficient != 0:
                            if once:
                                write(' %s %s\n', atom, shell)
                                once = False
                            # Perl capitalises overflowed floating values.
                            exp = ('%20.8f' % exponent).replace('inf', 'Inf')
                            coef = ('%20.8f' % coefficient).replace('inf', 'Inf')
                            write('    %s%s%s\n', prim['Rexponent'], exp, coef)
            write('END\n')
    else:
        for part, label in (('name_gbs', 'ao'), ('name_dftXCfitting', 'xc'),
                            ('name_dftCDfitting', 'cd'), ('name_ecp', None)):
            if part not in bs:
                continue
            gbs = dict(bs[part])
            if label:
                write('basis "%s basis" %s print\n',
                      label, gbs.pop('coordinants', ''))
            else:
                write('ECP\n')
            # Element order must be stable across otherwise identical decks.
            for atom in sorted(gbs):
                write('  %s library %s\n', atom, gbs[atom])
            if gbs:
                write('END\n')
