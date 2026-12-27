# GROMACS force-field folders

The fifteen `*.ff` folders here are GROMACS's own force fields, the ones the
GROMACS Prepare panel offers. They are copied unchanged from GROMACS 2025.2 as
packaged by Debian (`gromacs-data` 2025.2-1, `/usr/share/gromacs/top`).

GROMACS is free software under the GNU Lesser General Public License, version
2.1 or (at your option) any later version. `COPYING-GROMACS` is the package's
copyright notice; `LGPL-2.1` is the full licence text. The source of GROMACS
is at https://www.gromacs.org and https://gitlab.com/gromacs/gromacs.

ECCE ships them so that a topology that includes `<ff>.ff/forcefield.itp`,
its water models or `ions.itp` can be read on a computer without GROMACS: the
LAMMPS theory `Molecular` turns such a topology into LAMMPS input on the
client. An installed GROMACS (`GMXLIB`, `GMXDATA`, `gmx` on the PATH,
`/usr/share/gromacs/top`) is used before these copies. The GROMACS jobs
themselves use the GROMACS of the computer they run on.

ECCE installs them in `$ECCE_HOME/data/gromacs-top`. When a new GROMACS
release changes a force field, copy its folders again, unchanged.
