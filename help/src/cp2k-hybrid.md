# CP2K: hybrid functionals (PBE0 and HSE06)

Choose **PBE0** or **HSE06** as the **Functional** in **Theory Details** to
mix a share of exact (Hartree-Fock) exchange into the DFT energy. Hybrids
usually give better band gaps and reaction energies than PBE, and they cost
many times more. The **Hybrid Functional** box is grey for the other
functionals.

- **Exact exchange fraction** (0.25 by default) is the share of exact
  exchange. PBE exchange is scaled by one minus this share.
- **PBE0 cut-off radius** is the range of the truncated Coulomb operator PBE0
  uses in a periodic cell, in Å. 0 lets ECCE take nine tenths of half the
  smallest cell width. CP2K stops if the radius is not less than half the
  smallest cell length. ECCE warns about that in the input check and while the
  file is written, and never blocks you; use a smaller radius or a larger cell.
- **HSE06 omega** (0.11 per bohr) is the range-separation parameter of HSE06,
  which needs no cut-off radius.
- **Integral screening** (1e-06) is the threshold below which exchange
  integrals are skipped. A smaller value is more exact and slower.
- **Memory per process** (1 GB) is what each CP2K process may keep for stored
  exchange integrals. Integrals that do not fit are recalculated.

**ADMM** (on by default) fits the density to a small auxiliary basis for the
exchange part, which makes a hybrid run several times faster at a small cost
in accuracy. The **ADMM basis** is a name from CP2K's files `BASIS_ADMM` (light
elements, `cFIT3` and so on) and `BASIS_ADMM_MOLOPT` (most of the periodic
table, `cFIT10` and so on). An element that has no basis of that name gets
a message naming the element when the input is written: choose another ADMM
basis, or switch ADMM off. Switching it off makes CP2K use the full basis for
exchange, which is slow for anything but small cells.

The hybrid share of the work does not show in the number of SCF steps: start
with a small cut-off and a small basis, and check the time of one step before
you set up a large run.
