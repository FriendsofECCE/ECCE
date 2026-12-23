**ECCE 9.4.17**, the last release of the 9.4 line: bug fixes only. There will be no more fixes for 9.4; please move to [the latest ECCE](https://github.com/FriendsofECCE/ECCE/releases/latest). Please report problems as [issues](https://github.com/FriendsofECCE/ECCE/issues).

**Platforms.** Linux (Debian 13; Ubuntu 24.04, RHEL/Rocky 9 and Fedora packages are built on those systems but not tested). Windows 10 and 11. macOS, Apple silicon and Intel: experimental.

## Changes
- **NWChem with LANL2TZ, LANL08 or modified LANL2DZ:** with **Use Exponents** ticked, the input got a wrong effective core potential and the energies were wrong. The basis set library is corrected. If the ECP block of an old input has numbers but no `ul` line, choose the basis set again and rerun it; an input that only names the set was right. ORCA and Gaussian 16 inputs were right too (#1487).
- **Iodine with the Stuttgart RLC potential** had one wrong number, in every code's input (#1487).
- **ECCE-QM** no longer runs an element that needs a core potential without one: it stops and says so (#1487).
- **Geometry trace of a repeated cell:** stepping through the trace of a crystal shown as several cells could crash ECCE (#1430).
- **ORCA:** Raman and other numerical frequencies with B3LYP no longer stop at ORCA's input check (#1058).
- **Basis Set Tool** fits its content and the screen (#1029). **Plots:** a long axis title is no longer cut off (#1041).
- **Report a Problem** includes ECCE's crash reports on macOS and says so if it cannot write its files (#1099, #1100).

## Known issues
As in [9.4.16](https://github.com/FriendsofECCE/ECCE/releases/tag/v9.4.16).
