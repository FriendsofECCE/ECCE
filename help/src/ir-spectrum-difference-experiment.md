# Difference and experimental spectra

The infrared plot in the **Vibrational Frequencies** panel can show how two
calculations differ, how a measured spectrum compares with the computed one,
and any wavenumber range you choose.

## Zoom to a range

Type the lowest and the highest wavenumber in the two **Range** fields and
press Enter. Dragging on the plot, the mouse wheel and **Reset zoom** work as
before.

## Difference spectrum

1. Click **Compare...**. A window opens beside the plot and stays open; tick the calculations
   whose spectra you want (up to five). Each curve is drawn at once, with the same line width and
   the same **Scale factor** as the first, and unticking removes it. **Match modes with** in the
   same window pairs the bands with another calculation's modes. Clicking **Compare...** again
   brings the window to the front.
2. Tick **Difference**. A pane under the plot, with the same wavenumber axis and zoom,
   shows the second calculation's curve minus the first's on its own signed
   axis, with a solid zero line. A band that moved shows as a peak at its new
   place and a dip at its old one. Where the
   bands coincide the difference is zero.

## Experimental spectrum

Click **Experimental...** and choose a text file with wavenumber (cm⁻¹) in the
first column and absorbance or transmittance in the second, separated by comma,
semicolon, tab or spaces. Other lines, such as a header, are ignored.

**JCAMP-DX files** (`.jdx`, `.dx`, `.jcamp`) are read too, and then ECCE does not
guess: the units come from the file. The wavenumber axis may be 1/CM or
MICROMETERS (converted to cm⁻¹) and the ordinate ABSORBANCE or TRANSMITTANCE
(percent is converted to a fraction). Plain, SQZ/DIF/DUP-compressed and
XYPOINTS tables are understood, and a PEAK TABLE is drawn as narrow peaks.
The curve label shows the title, state and origin recorded in the file. A file
with several spectra (a LINK file) shows the first one, and the label says so.
A file that is not an infrared or Raman spectrum, such as NMR or mass
spectrometry, is refused with a message.

The NIST Chemistry WebBook has gas-phase infrared spectra of many small
molecules: on the compound's page use the **IR spectrum** download link,
"JCAMP-DX format", and open that file here.

- ECCE decides which it is: a spectrum whose baseline lies near its maximum,
  with the bands as dips, is transmittance. Values above 1.5 are read as
  percent. Transmittance T is converted to absorbance, A = -log10(T). The curve
  label says which was assumed.
- The curve is drawn dashed, scaled so that its highest point in the visible
  range equals the highest point of the computed curve there. No baseline is
  removed. It needs a line width above 0 (sticks only has no curve to
  scale to).
- The **Scale factor** moves the computed curve only; the experimental
  spectrum is never shifted.

Click **Remove** to remove it (and any comparison), or **Experimental...** again and answer **Yes**.

With a comparison or an experimental curve loaded the plot shows IR or Raman one at a time, chosen by the **IR | Raman** switch at its top right; with one spectrum they are stacked.

## Export

**Export .csv...** writes the stick table and then the curves on one grid of
1 cm⁻¹: the computed curve, the second calculation's, the difference when
**Difference** is ticked, and the experimental curve when one is loaded (empty
where the file has no data).

To write JCAMP-DX instead, give the file a name ending in `.jdx` in the
export dialog. The file holds two blocks: the broadened curve of the shown
spectrum (IR or Raman) with the width and scaling factor in header lines, and
the sticks as a peak table with the mode numbers. It opens in instrument
software, and **Experimental...** reads it back (the first block, the curve).

## From the command line

`ecce-spectrum <calcA> [<calcB>] [--exp FILE] [--fwhm W] [--scale S]
[--lo X --hi X --step D]` writes the same curves as CSV (or `--json`). The
panel reads experimental files with the same tool, so the two agree.

## Circular dichroism: ECD and VCD

A chiral molecule absorbs left and right circularly polarised light
differently. The rotatory strength R of a transition says by how much and with
which sign, so these spectra have bands above and below a zero line. The mirror
image of the molecule gives the same spectrum with the opposite sign. That is
how a computed spectrum, compared with a measured one, tells which of the two
forms a sample is.

- **ECD** (electronic transitions): run a TD-DFT calculation with ORCA or
  Gaussian 16; nothing extra has to be asked for. The **UV/Vis Spectrum** panel
  then draws the ECD bands below the absorption, with the same width and axis,
  and lists R in 10⁻⁴⁰ cgs. **ECD: Velocity / Length** chooses the form of R.
  The velocity form does not depend on where the molecule lies; with a large
  basis set the two agree.
- **VCD** (vibrations): in a Gaussian 16 frequency run, tick **VCD (circular
  dichroism)** in the run-type details. The vibrational spectrum then gets a
  VCD pane, R in 10⁻⁴⁴ cgs, with the same width, line shape and scaling
  factor as the IR spectrum.

To see the mirror image, calculate it in the same folder and choose it under
**Compare**. One spectrum is then shown at a time; the buttons in the corner of
the plot switch between UV-vis and ECD, or between IR and VCD.

## Optical rotation

The specific rotation [α] is the angle by which a chiral substance turns the
plane of linearly polarised light, in deg dm⁻¹ (g/mL)⁻¹. It is usually quoted
at the sodium D line, 589.3 nm, as [α]D. The mirror image gives the same
value with the opposite sign.

In a Gaussian 16 calculation with run type **Polarizability** and the
**Analytic Polariz. + Hyperpol.** method, tick **Optical rotation ([alpha]D,
589.3 nm)** in the run-type details. The input then asks for
`OptRot` and `CPHF=RdFreq` at 589.3 nm. The **Optical Rotation** panel
(Electric properties) lists [α] with the wavelength in its first column. The
option is available for HF, DFT and MP2, where the analytic polarizability
exists. [α] depends strongly on the basis set and on the conformation, so a
basis with diffuse functions and, for a flexible molecule, an average over
conformers are needed before the value is compared with a measurement.

Psi4 (as a code pack) calculates [α] with CC2: theory **RCC2**, run type
**Property**. Its run-type details take several wavelengths (`589.3 355`) and the
gauge; the panel then has one row per wavelength and a column for each gauge,
`[alpha](length)` and `[alpha](MVG)`. The Psi4 help page says more.

NWChem calculates it with HF or DFT (RHF, RDFT), run type **Property**: tick
**Optical Rotation [alpha]** in the run-type details and choose the wavelength,
one per calculation, and the gauge. NWChem prints the optical rotation tensor β;
ECCE turns its average into [α] = 1.343·10⁻⁴ β ν̃² / M (β in atomic units, ν̃
in cm⁻¹, M in g/mol).

The column name says which gauge a value is in. In the length gauge the value
depends on where the origin of the coordinates lies, unless gauge-including
atomic orbitals are used (`[alpha](length,GIAO)`, NWChem's default here); the
modified velocity gauge (`[alpha](MVG)`) does not depend on it.
