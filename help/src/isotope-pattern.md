# Isotope pattern (mass spectrum)

The **Isotope Pattern** panel (Properties, group Mass spectrometry) shows the mass spectrum of a formula. It starts from the formula of the structure in the viewer and the charge of the structure. You can type another formula, for example `[Fe(CN)6]3-`, `C6H12O6` or `CD3OD` (`D` and `13C` name isotopes). **From structure** goes back to the structure.

Choose an adduct (+H, +Na, -H, ...) for an ion seen in a mass spectrometer. **Resolving power** sets how close two lines may be before they count as one. **Show** draws sticks, or peaks of the width you give (full width at half height, in Da). The table lists each line as M, M+1, M+2 and so on. **Export .csv** and **Export .png** save the table and the plot.

Why does chlorine give 3:1? Natural chlorine is a mixture of two kinds of atom: 76 % have 35 nucleons (35Cl) and 24 % have 37 (37Cl), so a molecule with one Cl shows two lines two mass units apart, in the ratio of about 3 to 1. Bromine is about 1 to 1, so a molecule with Br2 shows lines in the ratio 1:2:1.

From a terminal the same numbers come from `ecce-isotopes FORMULA --json`.
