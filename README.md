# ECCE

[![DOI](https://zenodo.org/badge/DOI/10.5281/zenodo.23281771.svg)](https://doi.org/10.5281/zenodo.23281771)

The Extensible Computational Chemistry Environment (ECCE, pronounced
"etch-ā"; *ecce* is Latin for "behold") is a graphical environment for computational chemistry: build a
molecule, set up a calculation, run it on your own computer or a cluster,
and look at the results (orbitals, densities, vibrations, geometry
optimisations), with every calculation kept in one place.

It works with **ORCA, Gaussian, NWChem, MOPAC and xTB**, and experimentally with
**GROMACS, CP2K and Quantum ESPRESSO**; ECCE 9 also includes
ECCE-QM, a small built-in Hartree–Fock/DFT program that needs
nothing else installed. Calculations can be chained into **workflows**:
for example, xTB finds a structure quickly and ORCA refines it, each step
starting from the geometry of the one before. ECCE was developed at Pacific Northwest National
Laboratory, which stopped supporting it around 2017; it is maintained
here since, with PNNL's blessing.

<a href="docs/images/organizer.png"><img src="docs/images/organizer.png" width="384" alt="The Organizer: the Examples project tree and the Progress box of a finished ORCA optimisation and frequency calculation on ethylene, with SCF and optimisation plots"></a>
<a href="docs/images/viewer.png"><img src="docs/images/viewer.png" width="465" alt="The viewer showing the pi orbital of ethene on a white background, with the Properties list and the MO table"></a>

More pictures and the full feature list: [ECCE overview](docs/OVERVIEW.md).

## Get ECCE

Download from the [releases page](https://github.com/FriendsofECCE/ECCE/releases).

* **ECCE 9** (latest
  [9.7.4](https://github.com/FriendsofECCE/ECCE/releases/tag/v9.7.4)),
  for Linux, macOS and Windows: the recommended version. The macOS and
  Windows clients are experimental.
* **Ended:** ECCE 8 (last release
  [8.18.15](https://github.com/FriendsofECCE/ECCE/releases/tag/v8.18.15),
  Linux only) and ECCE 9.4 (last release
  [9.4.17](https://github.com/FriendsofECCE/ECCE/releases/tag/v9.4.17)) get
  no more fixes. Coming from 8.x:
  [Upgrading](GETTING_STARTED.md#upgrading-from-8x).

| System | File | Install |
|---|---|---|
| Debian 13, Ubuntu 26.04 | `ecce-client_…deb`, `ecce-server_…deb` | `sudo apt install ./ecce-client_*.deb ./ecce-server_*.deb` |
| RHEL/Rocky 9, Fedora | `ecce-client-…rpm`, `ecce-server-…rpm` | `sudo dnf install ./ecce-*.rpm` (on RHEL/Rocky first `sudo dnf install epel-release`) |
| macOS | `ECCE-…-arm64.dmg` (Apple silicon) or `…-x86_64.dmg` (Intel, macOS 10.15 or later) or `…-x86_64-macos10.13.dmg` (Intel, macOS 10.13 and 10.14; experimental) | open it and drag ECCE to Applications; macOS refuses it at first: on macOS 15 and later open it once, then System Settings → Privacy & Security → Open Anyway (macOS 14 and earlier: right-click → Open), or run `xattr -dr com.apple.quarantine /Applications/ECCE.app` |
| Windows 10/11 | `ECCE-windows-….msi` | double-click; at the SmartScreen warning choose More info → Run anyway |

Then start `ecce` (on macOS and Windows: ECCE in Applications or the
Start menu). Details for each system: [Installing ECCE](docs/INSTALLING.md).

### Install with apt (Debian 13, Ubuntu 26.04)

A signed apt repository holds the latest release, so `apt upgrade` updates ECCE.
Set it up once (Debian 13 shown; for Ubuntu 26.04 use `resolute` instead of `trixie`; `noble`, for Ubuntu 24.04, stays at 9.6.1):

```
sudo install -d -m 0755 /etc/apt/keyrings
sudo curl -fsSL -o /etc/apt/keyrings/ecce.asc https://github.com/FriendsofECCE/apt/releases/download/trixie/ecce.asc
echo 'deb [signed-by=/etc/apt/keyrings/ecce.asc] https://github.com/FriendsofECCE/apt/releases/download/trixie ./' | sudo tee /etc/apt/sources.list.d/ecce.list
sudo apt update && sudo apt install ecce-client   # and/or ecce-server
```

Key fingerprint `B9B40271567E5725AF99E3A17A53973904214C3E`. Only the latest
release is kept there; see [FriendsofECCE/apt](https://github.com/FriendsofECCE/apt).

## Coming in 9.8

On main, not in a package yet: every code comes as a pack that can be
switched on and off. A beta follows when all tests pass.

What 9.7.0 brought: [release notes](docs/release-notes-9.7.0.md); fixes: [9.7.1](docs/release-notes-9.7.1.md), [9.7.2](docs/release-notes-9.7.2.md), [9.7.3](docs/release-notes-9.7.3.md), [9.7.4](docs/release-notes-9.7.4.md).

## First steps

The same pages are in ECCE under **Help**. To see it done first, the
[chem4eva YouTube channel](https://www.youtube.com/@chem4eva) has short
videos with subtitles: installing ECCE, a first calculation with ECCE-QM
(nothing else to install) and a first ORCA calculation.

1. [Installation](help/src/installation.md): what you see the first time
   ECCE starts, and where your work is kept.
2. [Your first calculation](help/src/first-calculation.md): build, run and
   look at a calculation.
3. Running codes [on Linux](help/src/running-codes-on-linux.md),
   [on Windows](help/src/running-codes-on-windows.md) or
   [on macOS](help/src/running-codes-on-macos.md): installing NWChem, MOPAC,
   ORCA and the others, and telling ECCE where they are.
4. [Importing a structure](help/src/importing-a-structure.md) or
   [a calculation](help/src/importing-a-calculation.md) that ran elsewhere.
5. [Scripting and AI assistants](help/src/scripting-and-ai.md): the command-line tools and the `AGENTS.md` file that says how to work with ECCE's data.

## Getting help and reporting a problem

Questions, and how you use ECCE, are welcome in
[Discussions](https://github.com/FriendsofECCE/ECCE/discussions).
Run the session that goes wrong with `ecce --bug`. When it ends, ECCE
collects its logs into `~/ecce-bug-<time>.zip`. If ECCE does not
start, run `ecce-diagnose` instead (Windows: `ecce-diagnose.cmd` in ECCE's
folder). Passwords, names and addresses are masked, but read the files before
you attach them to a
[new issue](https://github.com/FriendsofECCE/ECCE/issues/new), with what
you did and what you expected.

## For administrators and developers

* [Getting started](GETTING_STARTED.md): building, packaging, a central
  server for a group or class, TLS, the other deployment modes, upgrading
  from 8.x.
* [Contributing](CONTRIBUTING.md): building from source, branches and
  releases, the roadmap, and how to help.
* [Changes](CHANGELOG.md): what is new in 9.0 and in 8.x, and the release
  history.
* The [wiki](https://github.com/FriendsofECCE/ECCE/wiki): where things are
  in the code, and the current work plan.
* [Accessibility](ACCESSIBILITY.md): what ECCE does for keyboard, screen
  reader and low-vision use, and how to report a barrier.

## Citing ECCE

Please cite the DOI for all versions,
[10.5281/zenodo.23281771](https://doi.org/10.5281/zenodo.23281771); each
release also has its own DOI there. GitHub's "Cite this repository" button
gives the reference in APA and BibTeX form.

## License

ECCE is free software under the Educational Community License 2.0; see
[`LICENSE`](LICENSE). For the use of the name, see [`TRADEMARKS.md`](TRADEMARKS.md).
