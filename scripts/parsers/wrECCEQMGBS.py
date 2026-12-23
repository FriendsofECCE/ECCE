"""Write every stored shell and core potential so edited bases need no engine-side library."""

import re
import sys
from rdStandardGBS import perl_number


def writeECCEQMShell(el, shell, rows, col):
    selected = [(row[0], row[col + 1]) for row in rows
                if len(row) > col + 1 and perl_number(row[col + 1]) != 0]
    if selected:
        sys.stdout.write('shell %s %s\n' % (el, shell))
        for exponent, coefficient in selected:
            sys.stdout.write('  %.10g %.10g\n' %
                             (perl_number(exponent), perl_number(coefficient)))


def writeECCEQM(bs):
    gbs = {k: v for k, v in bs['gbs'].items()
           if k not in ('coordinants', 'polarization')}
    names = {k: v for k, v in bs.get('name_gbs', {}).items() if k != 'coordinants'}
    ecp = {k: v for k, v in bs.get('ecp', {}).items() if k != 'polarization'}
    label = ''
    for atom in sorted(names):
        name = re.sub(r'"$', '', re.sub(r'^"', '', names[atom]))
        if not label:
            label = name
        elif label != name:
            label = 'custom'
            break
    sys.stdout.write('basis %s\nbasis_data\n' % (label or 'custom'))
    for atom in sorted(gbs):
        if not re.match(r'^[A-Za-z]{1,2}$', atom):
            raise ValueError("ECCE-QM takes one basis set per element; '%s' is a per-atom basis set." % atom)
        el = atom.lower().capitalize()
        for shell, rows in gbs[atom]:
            shell = shell.upper()
            if shell == 'SP':
                writeECCEQMShell(el, 'S', rows, 0)
                writeECCEQMShell(el, 'P', rows, 1)
            else:
                for col in range(max([1] + [len(row) - 1 for row in rows])):
                    writeECCEQMShell(el, shell, rows, col)
    sys.stdout.write('end\n')
    elements = [atom for atom in sorted(ecp) if atom in gbs]
    if not elements:
        return
    sys.stdout.write('ecp\n')
    for atom in elements:
        nelec, components = ecp[atom]
        el = atom.lower().capitalize()
        sys.stdout.write('core %s %s\n' % (el, nelec))
        # By the stored letter: counting would shift every part after an empty one.
        for shell, primitives in components:
            shell = shell.lower()
            sys.stdout.write('potential %s\n' % ('local' if shell == 'ul' else shell))
            for prim in primitives:
                sys.stdout.write('  %d %.10g %.10g\n' %
                                 (int(perl_number(prim['Rexponent'])),
                                  perl_number(prim['GaussExponent']),
                                  perl_number(prim['Coefficient'])))
    sys.stdout.write('end\n')
