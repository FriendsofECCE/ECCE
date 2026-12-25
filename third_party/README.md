# third_party

Files from other projects that ECCE ships, builds with or tests against.
min.ff, which the GROMACS Prepare (MINFF source) uses, and atomipy, against
which ECCE's own typing of minerals is tested, are updated before every
release; the rule and the checks are in
`docs/claude/codereg/every-release-updates-bundled-atomipy-and-minff.md`.

## python/atomipy

atomipy 1.1 (MIT, `python/atomipy/LICENSE`), from
https://pypi.org/project/atomipy/1.1/ (sdist `atomipy-1.1.tar.gz`).
The package is unmodified except that the unused structure libraries
`structures/crystals`, `structures/minerals`, `structures/molecules` and
`structures/organics` (70 MB of CIF/cjson data that ECCE never loads) are
left out; `structures/water` is kept.

For tests only (they need numpy and tqdm): it is not installed. ECCE types
minerals with `scripts/ecce_minerals.py`, which is derived from atomipy 1.1 and
carries its copyright notice and licence.

## minff/min.ff

min.ff from https://github.com/mholmboe/minff at commit
`fc65aaa8f61be324b2a1c39b6975ff73c34ebe16` (the same value as `MINFF_COMMIT`
in `scripts/minff_topology.py`). Included with the permission of the MINFF
authors (October 2026); see `minff/README-ECCE.md`. From this commit on, the
mineral and the angle force constant are separate defines
(`-DMontmorillonite -DMINFF_k500`, `-DMINFF_k500` for the general set) and
the tailored parameters are one file, `ffnonbonded_tminff.itp`.

Installed to `data/minff/min.ff` of the client package.

`minff/unit_cells/` holds the 34 mineral unit-cell `.pdb` files of the same
commit's `Systems/UC_conf` (the `.log` files are left out). They are what the
Prepare editor's unit-cell Browse... opens; installed to `data/minff/unit_cells`.
They come from the same repository and commit as min.ff and go out under the
same permission, which covers everything in the repository
(`minff/README-ECCE.md`).

## clayff/clayff.ff

ClayFF for GROMACS, written for ECCE by transcribing Tables 1 and 2 of Cygan,
Liang and Kalinichev, J. Phys. Chem. B 2004, 108, 1255, and the M-O-H bend and
Morse O-H of Pouvreau et al., J. Phys. Chem. C 2017, 121, 14757 (full citations
and the unit conversions in `clayff.ff/forcefield.doc`). Only numbers from the
papers are used. Installed to `data/clayff/clayff.ff`; selected with
`minff_topology.py --forcefield clayff`; checked by `tests/clayff`.

## libomp/LICENSE.TXT

The licence of LLVM's OpenMP runtime 21.1.8 (Apache-2.0 with LLVM exception),
which the macOS packages carry inside `ecce-qm`: `packaging/macos/build-deps.sh`
builds it, nothing of it is copied here. Installed to
`doc/licenses/libomp-LICENSE.TXT` of the macOS client.

## SSSP cutoffs

`scripts/parsers/qe_sssp.py` holds the recommended cutoffs of the Standard Solid State
Pseudopotentials library 1.3.0 (PBE, efficiency), CC BY 4.0: G. Prandini et al.,
npj Comput. Mater. 2018, 4, 72; Materials Cloud, doi:10.24435/materialscloud:f3-ym.
Only the numbers are used; the pseudopotential files are not part of ECCE.

## pseudodojo

29 pseudopotential files (28 elements for PBE, and Si for LDA) of the PseudoDojo
0.4 table for ecce-pw (`src/pw`), CC BY 4.0, unchanged. Attribution, source and checksums:
`pseudodojo/README.md`. Not installed yet: when ecce-pw is, the README and the
licence text go into the package with the files.

## basis-set-exchange/LICENSE

The licence (BSD 3-Clause) of the Basis Set Exchange, the source of the density
fitting sets `data/admin/basissets/def2-universal-jkfit.BAS` and
`cc-pvtz-jkfit.BAS` (#1472): sets def2-universal-JKFIT and cc-pVTZ-JKFIT, version
1 of each ("Data from Turbomole 7.3"), elements up to Kr, converted with
`tools/basissets/bse2bas.py`, values unchanged. Installed to
`doc/licenses/basis-set-exchange-LICENSE.TXT` of the client.

## pocketfft

PocketFFT for C++ (header only), the FFT of ecce-pw (`src/pw`): BSD 3-Clause,
`pocketfft/LICENSE.md`. Unchanged `pocketfft_hdronly.h` and licence from
<https://gitlab.mpcdf.mpg.de/mtr/pocketfft>, branch `cpp`, commit
2b80f5e8f323e5c5f5aa8f4f579265d9c364728d. Not installed yet: when ecce-pw is, the
licence goes into the package.

## mace and e3nn

No file of theirs is here. ecce-ml (`src/ml`) evaluates their models with code of
its own; some formulas and constants are derived from mace-torch 0.3.17 and e3nn
0.4.4, both MIT: `src/ml/NOTICE.txt`. Not installed yet: when ecce-ml is, the
notice goes into the package.

## GFN2-xTB numbers (src/xtb/data.inc)

Numbers only, no code, read as text by `src/xtb/extract_data.py` from three
packages of the Grimme group (University of Bonn), all Apache-2.0; the licence's
text is in `gfn2-tables/LICENSE`:

- dxtb (https://github.com/grimme-lab/dxtb, commit
  20a4c25863d8abab79f73453559da96bdd82a782): the element parameters
  (`gfn2-xtb.toml`; also printed in doi 10.1021/acs.jctc.8b01176) and Stewart's
  STO-nG expansions
- tad-dftd4 (https://github.com/dftd4/tad-dftd4, commit
  0651a80bf47867994c9b723aa3b18ee25f6c8d8c): the D4 reference polarisabilities,
  charges and coordination numbers, and the r4/r2 values
- tad-mctc (https://github.com/tad-mctc/tad-mctc, commit
  60e71888dd09ce254b365686a6ceb16fecef0a2b): hardnesses, atomic and covalent
  radii, effective nuclear charges

Changes: selected for H to Rn, converted to bohr, r4/r2 combined with the nuclear
charge, written as C++ arrays.
