# Band structure

The **Band Structure** panel plots the energy levels of a crystal along a path through the Brillouin zone. Open it from the **Properties** list, in the Orbitals group. It needs a calculation that stored band energies on a path; other calculations do not list it. Two codes give one: the ECCE plane-wave code, and Quantum ESPRESSO when **Bands along a path** is ticked (see [Choosing Quantum ESPRESSO settings](qe-choosing-settings.md#band-structure)).

The horizontal axis is the path, not an energy or a length scale: the corners of the path (Γ, X, L, ...) are named under the plot and drawn as dashed lines, and a jump in k between two corners is drawn as a break in the lines. Each line is one band. Filled bands are blue and empty bands orange; when the calculation did not store how many bands are filled, all lines have one colour.

The sentence above the plot gives the band gap, whether it is direct or indirect, and where the top of the valence band and the bottom of the conduction band lie on the path. Without a gap (a metal, or bands that overlap) it says so and names the bands that cross the Fermi level. The gap is found on the path only, so it can be larger than the true gap of the crystal if the path misses the extremes.

The zero of energy is the Fermi level when the calculation stored one, otherwise the top of the valence band, otherwise the energies as stored; the axis label says which.

## Controls

- **From** and **To** (eV): the energy window, relative to the zero. Press Enter to apply. It opens on the valence bands and some empty bands, without deep semicore levels.
- **All**: show every band.
- **Export .csv** writes the energies of every point on the path, with k and the corner names. **Export .png** saves the plot.

## How good is the gap

The gap in the sentence above is the gap of the Kohn-Sham bands. With the usual density functionals (LDA, GGA such as PBE) that gap is too small. For silicon a PBE calculation gives about 0.60 eV along this kind of path, and the measured gap is 1.1 eV. Use the plot for the shape of the bands, where the extremes lie and whether the gap is direct, not for the size of the gap.
