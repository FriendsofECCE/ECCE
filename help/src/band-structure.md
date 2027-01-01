# Band structure

The **Band Structure** panel plots the energy levels of a crystal along a path through the Brillouin zone. Open it from the **Properties** list, in the Orbitals group. It needs a calculation that stored band energies on a path; other calculations do not list it. Two codes give one: the ECCE plane-wave code, and Quantum ESPRESSO when **Bands along a path** is ticked (see [Choosing Quantum ESPRESSO settings](qe-choosing-settings.md#band-structure)).

The horizontal axis is the path, not an energy or a length scale: the corners of the path (Γ, X, L, ...) are named under the plot and drawn as dashed lines, and a jump in k between two corners is drawn as a break in the lines. Each line is one band. Blue means filled with electrons and orange means empty; the key above the plot says so.

- With a band gap, each band is wholly blue or wholly orange.
- In a metal, a band that crosses the Fermi level is blue below it and orange above it, on the same line.
- When the calculation stored neither the number of filled bands nor a Fermi level, all lines are blue and there is no key.

In a spin-polarised calculation the colours mean the same. Spin up is drawn solid and spin down dashed.

The sentence above the plot gives the band gap, whether it is direct or indirect, and where the top of the valence band and the bottom of the conduction band lie on the path. Without a gap (a metal, or bands that overlap) it says so and names the bands that cross the Fermi level. The gap is found on the path only, so it can be larger than the true gap of the crystal if the path misses the extremes.

The zero of energy is the Fermi level when the calculation stored one, otherwise the top of the valence band, otherwise the energies as stored; the axis label says which.

## Density of states

When the calculation also stored a density of states (the ECCE plane-wave code or Quantum ESPRESSO, **Density of states** ticked in Runtype Details), it is drawn to the right of the bands on the same energy axis, with the states per eV and cell along its horizontal axis, so a band edge lines up with the step or peak it makes. It has the same two colours: blue for the filled states, orange for the empty ones. A calculation that has only a density of states opens the panel with that plot alone; its zero is the Fermi level if one was stored, otherwise the energies as stored. The window, **All** and the exports apply to both plots.

A Quantum ESPRESSO calculation with **By element** ticked in Runtype Details, an ECCE-PW calculation with **By element, site and shell** and a CP2K calculation with a density of states also store the share of each element, or of each site label such as Fe1 and Fe2. The panel then draws the total as a broad grey line and each share in the colour of its element, with a key. A second label of the same element has a darker shade. Spin down is dashed. The shares are given in states per eV and cell. The .csv export has one column for each share, and two further columns for the spins of a spin-polarised calculation. The list under **Energy window and export** divides the curves by element, by s, p and d shell, or by the site labels of one element. When the atomic orbitals hold less than 99 % of the filled states, the panel states the share. For CP2K, **Empty orbitals** in Runtype Details cannot exceed what the basis holds (basis functions minus occupied orbitals): a water molecule with DZVP has 19, fewer than the default 50. A larger number is lowered to that one when the input is written, with a warning.

In magnesium oxide, for example, the band below the gap holds six electrons, and about five of them are on oxygen: this band consists mainly of oxygen 2p orbitals.

## Controls

- **From** and **To** (eV): the energy window, relative to the zero. Press Enter to apply. It opens on the valence bands and some empty bands, without deep semicore levels; for most crystals that is -15 to 10 eV, so that two of them can be compared side by side.
- **All**: show every band.
- **Export .csv** writes the energies of every point on the path, with k and the corner names. With a density of states, the .csv export writes it to a second file beside the first (`name-dos.csv`), and **Export .png** saves both plots side by side.

## How good is the gap

The gap in the sentence above is the gap of the Kohn-Sham bands. With the usual density functionals (LDA, GGA such as PBE) that gap is too small. For silicon a PBE calculation gives about 0.60 eV along this kind of path, and the measured gap is 1.1 eV. Use the plot for the shape of the bands, where the extremes lie and whether the gap is direct, not for the size of the gap.
