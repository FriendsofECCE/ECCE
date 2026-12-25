**ECCE 9.7.2** corrects faults in Gaussian, NWChem and GROMACS inputs that could give wrong results without a word, and keeps passwords out of problem reports. Please read this if you optimise structures with something held fixed. Problems: please report them as [issues](https://github.com/FriendsofECCE/ECCE/issues).

**Platforms.** Linux (Debian 13; Ubuntu, RHEL/Rocky 9 and Fedora packages are built on those systems but not tested). Windows 10 and 11. macOS, Apple silicon and Intel: experimental.

## The faults
- **Gaussian: held distances, angles and dihedrals were not held.** If you set a value under **Geometry Constraints** in the Builder, Gaussian started from that value and then optimised it freely. All versions of ECCE up to 9.7.1 did this, with Gaussian 16 and the older ones (#1514).
- **Gaussian 16 and dummy atoms:** a value that involved a dummy atom, for example the distance to the centre of a ring, was held between two other atoms. Gaussian can't hold such a value, so ECCE now refuses to write the input and says why.
- **NWChem** held values in the usual case, but not when symmetry was on and the hold broke it, when internal coordinates (AutoZ) were off, or with the Stepper optimiser. ECCE now writes such an input without symmetry, with internal coordinates and for the usual optimiser. In linear molecules NWChem still doesn't hold a distance; ECCE warns when it writes the input.
- In Gaussian, fixed atoms and relaxed scans were right. ORCA and ECCE-QM held every value we tried, or stopped with an error.
- **GROMACS: a protein with crystal water got no solvent.** If the structure file contained any water, even one molecule, ECCE took it for a finished solution and added none (9.6.0 to 9.7.1). Often the job stopped with "Not enough solvent for adding ions", but it could also run on with the protein in a nearly empty box. ECCE now keeps the waters of the file and fills the rest of the box. Water called TIP3 in the file still stops the job: rename it to HOH.

## What to do
- **See whether a result is affected:** compare the final value in the Builder with the one you asked for. In Gaussian's output the held coordinate also says "estimate D2E/DX2" instead of "Frozen".
- **GROMACS runs from a crystal structure:** look at the density in the output, or for the line that starts with `ECCE-PREPARE system`: `waters=` should be thousands, not the few of your file. Prepare and run such systems again.
- **Repeat such runs:** make a copy (**New from This > Duplicate**), open it in the Calculation Editor and save it. For Gaussian, look at the input before you launch: each held coordinate now has a line of its own that ends in F and has no value, for example `B 1 2 F`. If it doesn't, change something small, for example the title, and save again.

## Report a Problem
- **Passwords:** the window said that the report contains no passwords, but ECCE could miss some, for example in a web address, in a setting with an unusual name, or in log files on Windows. All files are now masked before they are zipped, and the window asks you to look through the report before you attach it (#1100).
- **If you've attached a report to a public issue,** look through it. If you find a password, remove the file and change the password.
- **macOS:** the collecting script stopped partway, so crash reports and recent jobs were missing. If the zip can't be made, ECCE now says why.

## Your own calculations in Examples
- **They stay now.** When a new version brought newer examples, ECCE replaced the old copies, also those you had run again or edited, unless you had changed the note. Now it replaces an example only if you haven't run or changed it. The others are kept, and a message names them (#569).

## Configuration files
- **Load Configuration... checks names and addresses strictly**, so that a file from somebody else can't bring anything unexpected. An entry that isn't allowed is left out, and ECCE says which and why; the rest is loaded. The same holds for saving. Still, only load a file if you know who made it.
- Your own computer can't be an entry in such a file any more. The machines you have registered stay as they are.

## Known, and not corrected here
- **GROMACS: a protein with missing residues.** If the structure file lacks residues inside a chain, the two sides of the gap are joined with a bond, without a message. Check the file first (REMARK 465 in a PDB file lists missing residues) and complete the chain before you prepare it. A later version will end the chain there and name the residues (#1517).

Nothing else has changed since 9.7.1.
