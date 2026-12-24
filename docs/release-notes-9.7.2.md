**ECCE 9.7.2** corrects one fault that gave wrong results without a word. Please read this if you optimise structures with something held fixed. Problems: please report them as [issues](https://github.com/FriendsofECCE/ECCE/issues).

**Platforms.** Linux (Debian 13; Ubuntu, RHEL/Rocky 9 and Fedora packages are built on those systems but not tested). Windows 10 and 11. macOS, Apple silicon and Intel: experimental.

## The fault
- **Gaussian: held distances, angles and dihedrals were not held.** If you set a value under **Geometry Constraints** in the Builder, Gaussian started from that value and then optimised it freely. All versions of ECCE up to 9.7.1 did this, with Gaussian 16 and the older ones (#1514).
- Fixed atoms and relaxed scans were right.

## What to do
- **See whether a result is affected:** open the output. For the held coordinate it says "estimate D2E/DX2" instead of "Frozen", and the final value isn't the one you asked for.
- **Repeat such runs:** make a copy (**New from This > Duplicate**), open it in the Calculation Editor and save it. Look at the input before you launch: each held coordinate now has a line of its own that ends in F and has no value, for example `B 1 2 F`. If it doesn't, change something small, for example the title, and save again.

Nothing else has changed since 9.7.1.
