**ECCE 9.7.1**: four bug fixes for 9.7.0, nothing new. Three of them concern wrong results, so please read them. Please report problems as [issues](https://github.com/FriendsofECCE/ECCE/issues).

**Platforms.** Linux (Debian 13; Ubuntu, RHEL/Rocky 9 and Fedora packages are built on those systems but not tested). Windows 10 and 11. macOS, Apple silicon and Intel: experimental.

## Fixes
- **A basis set given to one atom** went to every atom of that element, without a message; Gaussian 16 stopped. It now reaches that atom only, also after saving, copying and deleting atoms. ORCA's counterpoise input refuses it with a message. **Calculations made with 9.6.0 to 9.7.0 in which a single atom was given its own basis set should be checked and rerun** (#1105).
- **NWChem with LANL2TZ, LANL08 or modified LANL2DZ:** with **Use Exponents** ticked, the input got a wrong effective core potential and the energies were wrong. The basis set library is corrected, and Verify points out an old input that has the fault: choose the basis set again and rerun it. An input that only names the set was right, and so were ORCA and Gaussian 16 inputs. Iodine with the Stuttgart RLC potential had one wrong number, in every code's input (#1487).
- **ECCE-QM** no longer runs an element that needs a core potential without one: it stops and says so (#1487).
- **Thermochemistry** used the symmetry number 1 for molecules of D4h, S4, S8, C9 and D9 symmetry, for example XeF4 and PtCl4²⁻ (8 is right), so their entropy and free energy were off by up to R ln 18 and RT ln 18 (#1486).
- **Geometry trace of a repeated cell:** stepping through the trace of a crystal shown as several cells could crash ECCE (#1430).
