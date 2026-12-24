**ECCE 9.7.2** corrects a fault in Gaussian and NWChem inputs that gave wrong results without a word. Please read this if you optimise structures with something held fixed. Problems: please report them as [issues](https://github.com/FriendsofECCE/ECCE/issues).

**Platforms.** Linux (Debian 13; Ubuntu, RHEL/Rocky 9 and Fedora packages are built on those systems but not tested). Windows 10 and 11. macOS, Apple silicon and Intel: experimental.

## The faults
- **Gaussian: held distances, angles and dihedrals were not held.** If you set a value under **Geometry Constraints** in the Builder, Gaussian started from that value and then optimised it freely. All versions of ECCE up to 9.7.1 did this, with Gaussian 16 and the older ones (#1514).
- **NWChem** held values in the usual case, but not when symmetry was on and the hold broke it, when internal coordinates (AutoZ) were off, or with the Stepper optimiser. ECCE now writes such an input without symmetry, with internal coordinates and for the usual optimiser. In linear molecules NWChem still doesn't hold a distance; ECCE warns when it writes the input.
- In Gaussian, fixed atoms and relaxed scans were right. ORCA and ECCE-QM held every value we tried, or stopped with an error.

## What to do
- **See whether a result is affected:** compare the final value in the Builder with the one you asked for. In Gaussian's output the held coordinate also says "estimate D2E/DX2" instead of "Frozen".
- **Repeat such runs:** make a copy (**New from This > Duplicate**), open it in the Calculation Editor and save it. For Gaussian, look at the input before you launch: each held coordinate now has a line of its own that ends in F and has no value, for example `B 1 2 F`. If it doesn't, change something small, for example the title, and save again.

Nothing else has changed since 9.7.1.
