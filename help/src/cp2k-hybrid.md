# CP2K: hybrid functionals

Two hybrid functionals are in the **Functional** list of **Theory Details**:
**PBE0** and **HSE06**. Both replace a quarter of the PBE exchange with exact
exchange, which gives larger and usually more realistic band gaps than PBE.
HSE06 uses exact exchange at short range only, and is the usual choice for
solids. The pseudopotentials are those of PBE.

The settings are in the box **Hybrid Functional (PBE0, HSE06)**:

- **Exact exchange fraction** is 0.25 in both functionals.
- **PBE0 cutoff radius** is the distance at which exact exchange is cut off.
  It must be less than half the smallest width of the cell. With 0, ECCE takes
  the largest radius that fits, at most 6 Å.
- **Schwarz screening** is the size below which an exchange integral is
  left out: 1.0E-6, as in CP2K's own examples. A smaller value is more accurate and
  slower. Use 1.0E-7 or 1.0E-8 to check a result, when the calculation does
  not converge, or when CP2K warns that the Kohn-Sham matrix is not 100 % occupied.
- **Integral memory per process** is in GB. Integrals that do not fit are
  calculated again in every SCF step, which is slower.
- **Auxiliary basis (ADMM)** and **Auxiliary basis file** are explained below.
- **Start from PBE orbitals** runs PBE first.

## The auxiliary basis (ADMM)

The auxiliary density matrix method (ADMM) calculates the exact exchange in a
second, smaller basis set and corrects for the difference with the PBE
exchange functional. This saves time and memory in large cells, at the cost of
a small error in energies and band gaps.

ECCE picks the auxiliary basis of each element from the file, for the same
number of valence electrons as its potential. An element without one uses its
orbital basis instead, and the input generator gives a warning.

For one water molecule with PBE0, the auxiliary basis raised the total energy
by 0.015 hartree and lowered the HOMO-LUMO gap from 13.95 to 13.61 eV.
Compare only energies that were calculated with the same choice.

## The PBE run

The job runs CP2K twice: first a PBE energy in the folder `cp2k-pbe` of the
run directory, then the calculation itself, which starts from the PBE
orbitals. The output that ECCE reads holds the second run only.

If the PBE run leaves no orbitals, the calculation starts from atoms and the
end of the output gives the reason. The same happens when the CP2K command
registered for the machine changes to the run directory itself. A
calculation with its own starting orbitals, and a reaction path, have no PBE
run.

## Time

One water molecule in a box with 10 Å sides (DZVP-MOLOPT-SR-GTH, 300 Ry
cutoff, diagonalisation, two threads):

| Calculation | HOMO-LUMO gap | Time |
|---|---|---|
| PBE | 10.78 eV | 21 s |
| PBE0 without auxiliary basis | 13.95 eV | 33 s |
| PBE0 with auxiliary basis | 13.61 eV | 50 s |
| HSE06 with auxiliary basis | 12.90 eV | 49 s |

The PBE run for the starting orbitals adds about 17 s to each hybrid
calculation. For one small molecule the auxiliary basis costs more than it
saves. The time and memory of exact exchange grow quickly with the number of
atoms and with the size of the basis set, so try a small cell first.

A supercell of 64 silicon atoms with the auxiliary basis and Schwarz screening
1.0E-6, on 28 processor cores:

| Calculation | Band gap | Time |
|---|---|---|
| PBE | 0.76 eV | |
| HSE06 | 1.42 eV | 14 min |
| PBE0 | 1.92 eV | 6 min |

The measured gap of silicon is 1.17 eV. The calculation has one k-point in this
supercell, so none of these gaps is converged with the size of the cell.

A dense crystal costs more, not less: 64 atoms of diamond did not finish one step
in 40 minutes on the same 28 cores, because more atoms lie within the reach of
the exchange. The first step takes most of the time, as it calculates the
integrals, and **Integral memory per process** decides whether the later steps can
use them again.

## Limits

- These functionals are tested in ECCE on small systems only: check the
  convergence with the size of the cell and with the cutoff.
- ECCE writes CP2K inputs for the Γ point only. Exact exchange needs a cell at
  least 10 Å wide in every direction; use a supercell for a crystal with a
  small unit cell. The input generator warns about smaller cells.
- Exact exchange converges slowly in metals and describes them less well than
  PBE.
