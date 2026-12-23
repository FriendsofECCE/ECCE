/**
 * @file
 *
 * A vibrational (IR / Raman) spectrum as the Vibrational Frequencies
 * panel shows it (#214).
 *
 * No wx and no drawing: which sticks exist, what a scaling factor and a
 * line width do to them, which wavenumber range is on screen and where
 * the ticks go are decided here, so they can be tested from the command
 * line.  SpectrumCanvas.H only paints what this holds.
 */

#ifndef VIBSPECTRUM_HH
#define VIBSPECTRUM_HH

#include "util/VibFrequency.H"

#include <memory>
#include <string>
#include <vector>
using std::string;
using std::vector;

/** The spectra a calculation can give.  VIB_CD is circular dichroism (VCD of
    modes, ECD of excited states): rotatory strengths, which carry a sign. */
enum VibKind { VIB_IR = 0, VIB_RAMAN = 1, VIB_CD = 2 };
const int VIB_KINDS = 3;
inline bool signedKind(VibKind kind) { return kind == VIB_CD; }

/** The wavenumber axis: a window on the data and its direction. */
class SpectrumAxis
{
  public:
    SpectrumAxis();

    /** Set the whole range the data spans; resets the view to it. */
    void setFull(double lo, double hi);
    double fullLo() const { return p_fullLo; }
    double fullHi() const { return p_fullHi; }

    double lo() const { return p_lo; }
    double hi() const { return p_hi; }
    double span() const { return p_hi - p_lo; }
    bool zoomed() const;

    /** High wavenumbers on the left, the convention for IR and Raman. */
    void setReversed(bool reversed) { p_reversed = reversed; }
    bool reversed() const { return p_reversed; }

    /** 0 at the left edge of the plot, 1 at the right. */
    double toFraction(double wavenumber) const;
    double fromFraction(double fraction) const;

    /** Show [a, b] (either order), clipped to the full range. */
    void zoomTo(double a, double b);
    /** Scale the window by factor (<1 zooms in) about a wavenumber. */
    void zoomAbout(double centre, double factor);
    /** Move the window by a wavenumber difference, staying in range. */
    void pan(double delta);
    void reset();

    /** Narrowest window allowed for wavenumbers, cm-1. */
    static double minSpan() { return 20.0; }
    /** Narrowest window for another unit (eV, nm); default minSpan(). */
    void setMinSpan(double span) { p_minSpan = span; }

  private:
    void clamp();

    double p_fullLo, p_fullHi, p_lo, p_hi;
    bool   p_reversed;
    double p_minSpan;
};

/**
 * What the x axis of a VibSpectrum measures.  Wavenumbers are the IR and
 * Raman case; the electronic (UV-vis) spectrum stores energies in eV and can
 * be drawn against energy or wavelength (#383). NMR positions are signed ppm.
 */
enum SpectrumXUnit { X_WAVENUMBER = 0, X_EV = 1, X_NM = 2, X_PPM = 3 };

/** Tick positions for an axis: round numbers, 1, 2 or 5 times 10^n. */
struct SpectrumTicks
{
    vector<double> values;
    double         step;
    int            decimals;     // digits after the point a label needs
};

/** Ticks inside [lo, hi], at most about `target` of them. */
SpectrumTicks niceTicks(double lo, double hi, int target);

/**
 * A y axis from 0 up: `top` is the first tick at or above the maximum,
 * so the tallest feature is never clipped.
 */
struct SpectrumYAxis
{
    double top;
    SpectrumTicks ticks;
};
SpectrumYAxis niceYAxis(double maximum, int target);

/** One mode, with the quantities drawn for it. */
struct VibStick
{
    int    mode;            // zero-based row of the frequency table
    double wavenumber;      // scaled, cm-1; negative if imaginary
    double intensity;       // as drawn (see VibSpectrum::unitLabel)
    string irrep;
    bool   imaginary;
};

enum LineShape { LINE_GAUSSIAN, LINE_LORENTZIAN };

class VibSpectrum
{
  public:
    VibSpectrum();

    /**
     * Make this an electronic spectrum (#383): the "modes" are excited
     * states whose positions, given to setModes in eV, are drawn against
     * eV or nm (hc/E), the intensities are oscillator strengths ("f") and
     * the width is in eV.  The envelope is evaluated in eV whatever the axis,
     * so a wavelength axis shows the same curve, not a Jacobian-stretched one.
     * Electronic and NMR spectra drop the vibrational conventions: no
     * near-zero or imaginary modes, no frequency scale.
     */
    void setXUnit(SpectrumXUnit unit) { p_x = unit; }
    SpectrumXUnit xUnit() const { return p_x; }
    bool electronic() const { return p_x == X_EV || p_x == X_NM; }
    bool nmr() const { return p_x == X_PPM; }

    /** Energy in eV of a position on the current axis, and the reverse. */
    double toEv(double x) const;
    double fromEv(double ev) const;
    /** hc in eV nm. */
    static double evNm() { return 1239.8419843320026; }

    /** The unit's name for labels, UTF-8: "cm⁻¹", "eV" or "nm". */
    string positionUnit() const;
    /** Axis title under the plot, e.g. "Wavenumber (cm⁻¹, scaled by 0.96)". */
    string xTitle() const;
    /** Title of the broadened curve's axis, e.g. "IR envelope (km/mol per cm⁻¹)". */
    string envelopeTitle(VibKind kind) const;
    /** "Mode" or "State". */
    string itemWord() const;
    /** Hover line for a stick's position: "1789.3 cm⁻¹", "4.018 eV (308.5 nm)". */
    string positionText(const VibStick& stick) const;
    /** Prefix of the hover's intensity line: "IR  ", "Raman  " or "f  ". */
    string intensityName(VibKind kind) const;
    /** "IR", "Raman", "VCD", or "UV-vis" and "ECD" for excited states. */
    string kindName(VibKind kind) const;
    /** What the plot says when it has nothing to draw. */
    string emptyMessage() const;
    /** Free text per mode for the exports (excited-state transitions). */
    void setNotes(const vector<string>& notes) { p_notes = notes; }
    string note(int i) const
    { return i >= 0 && i < (int)p_notes.size() ? p_notes[i] : string(); }

    /**
     * The modes, from VIBFREQ and (optionally) VIBSYM.  Clears any
     * intensities.  `irreps` may be empty or shorter than the list.
     */
    void setModes(const vector<double>& wavenumbers,
                  const vector<string>& irreps);

    /**
     * Intensities for every mode, in the code's own `units` as written
     * in the property (e.g. "KM/Mole", "A^4/AMU").  A units string that
     * is not recognised makes the spectrum relative: drawn scaled so
     * its largest stick is 1.
     */
    void setIntensities(VibKind kind, const vector<double>& values,
                        const string& units);

    bool has(VibKind kind) const { return p_has[kind]; }
    /** The first spectrum there is; VIB_IR when there is none. */
    VibKind firstKind() const
    {
      for (int k = 0; k < VIB_KINDS; k++) if (p_has[k]) return (VibKind)k;
      return VIB_IR;
    }
    int  modeCount() const { return (int)p_freq.size(); }

    /** Axis title for the pane, e.g. "IR intensity (km/mol)". */
    string axisLabel(VibKind kind) const;
    /** Just the unit, UTF-8: "km/mol", "Å⁴/amu", "relative". */
    string unitLabel(VibKind kind) const;
    bool   relative(VibKind kind) const { return p_relative[kind]; }

    /** Frequency scaling factor, applied to every wavenumber. */
    void   setScale(double scale)
    {
      p_scale = scale > 0 ? scale : 1.0;
      for (Other& o : p_cmp) o.spec->p_scale = p_scale;
    }
    double scale() const { return p_scale; }

    /**
     * Full width at half maximum of the broadening, cm-1.  0 means
     * sticks only.
     */
    void   setFwhm(double fwhm)
    {
      p_fwhm = fwhm > 0 ? fwhm : 0.0;
      for (Other& o : p_cmp) o.spec->p_fwhm = p_fwhm;
    }
    double fwhm() const { return p_fwhm; }
    void      setLineShape(LineShape shape)
    {
      p_shape = shape;
      for (Other& o : p_cmp) o.spec->p_shape = shape;
    }
    LineShape lineShape() const { return p_shape; }

    /**
     * Wavenumbers below this magnitude are the translations and
     * rotations some codes list among the modes (ORCA prints 0.00, NWChem
     * values of 1e-5).  They are not vibrations, so they get no stick.
     */
    static double zeroTolerance() { return VibFrequency::IMAG_THRESHOLD; }

    /** Scaled wavenumber of mode i. */
    double wavenumber(int i) const
    {
      const double v = p_freq[i] * p_scale;
      return p_x == X_NM ? fromEv(v) : v;     // the position on the axis
    }
    bool   isVibration(int i) const;
    bool   isImaginary(int i) const;

    /**
     * The sticks of one spectrum: real vibrations and imaginary modes,
     * not the near-zero ones.  A mode whose intensity is zero stays in
     * the list, so it can still be hovered and so the table row it
     * belongs to is known.
     */
    vector<VibStick> sticks(VibKind kind) const;

    /**
     * The broadened spectrum at a wavenumber, in intensity per cm-1:
     * each real mode contributes an area-normalised line, so the
     * integral of a band is its stick intensity whatever the width and
     * overlapping bands add.  Imaginary modes contribute nothing.
     */
    double envelope(VibKind kind, double wavenumber) const;

    /** Largest stick height with wavenumber in [lo, hi]; 0 if none. */
    double maxStick(VibKind kind, double lo, double hi) const;
    /** Largest envelope value in [lo, hi] (0 when fwhm is 0). */
    double maxEnvelope(VibKind kind, double lo, double hi) const;

    /**
     * The wavenumber range worth showing by default: the modes plus a
     * margin, on round numbers.  Reaches below zero only when there is
     * an imaginary mode.
     */
    void defaultRange(double *lo, double *hi) const;

    /** Area-normalised line shape, 1/cm-1, centred on zero. */
    static double lineValue(LineShape shape, double offset, double fwhm);

    /** What this spectrum is called in a key and a CSV header. */
    void setLabel(const string& label) { p_label = label; }
    const string& label() const { return p_label; }

    /**
     * Spectra of other calculations, drawn and exported beside this one
     * (#173, #562), in the order added.  Each takes this one's scaling factor, line width and
     * shape, so the curves differ only in what was calculated.  Where
     * one of them has a known unit and the other only relative numbers,
     * the other is scaled so its tallest stick matches (compareFactor).
     */
    static const int MAX_COMPARE = 5;
    /** The only other spectrum, replacing any there. */
    void setCompare(const VibSpectrum& other, const string& label,
                    const string& code = string());
    /** One more; false when there are MAX_COMPARE already. */
    bool addCompare(const VibSpectrum& other, const string& label,
                    const string& code = string());
    void clearCompare() { p_cmp.clear(); }
    int  compareCount() const { return (int)p_cmp.size(); }
    /** True when any other spectrum / the i-th one has this kind. */
    bool hasCompare(VibKind kind) const { return differenceIndex(kind) >= 0; }
    bool hasCompare(VibKind kind, int i) const
    { return i >= 0 && i < compareCount() && p_cmp[i].spec->p_has[kind]; }
    string compareLabel(int i = 0) const
    { return i >= 0 && i < compareCount() ? p_cmp[i].label : string(); }
    string compareCode(int i = 0) const
    { return i >= 0 && i < compareCount() ? p_cmp[i].code : string(); }
    /** Sticks / envelope of the i-th other spectrum, in this one's scale. */
    vector<VibStick> compareSticks(VibKind kind, int i = 0) const;
    double compareEnvelope(VibKind kind, double wavenumber, int i = 0) const;
    double compareFactor(VibKind kind, int i = 0) const;

    /**
     * The difference curve (#707): the envelope of the first other spectrum
     * with this kind (differenceIndex, -1 for none) minus this one's, at a position.  Shown and exported only when switched on.
     */
    void setDifference(bool on) { p_diff = on; }
    bool difference() const { return p_diff && !p_cmp.empty(); }
    int  differenceIndex(VibKind kind) const
    {
      for (int i = 0; i < compareCount(); i++)
        if (p_cmp[i].spec->p_has[kind]) return i;
      return -1;
    }
    double differenceEnvelope(VibKind kind, double x) const
    { return compareEnvelope(kind, x, differenceIndex(kind)) - envelope(kind, x); }

    /**
     * An experimental spectrum (#707), absorbance against wavenumber in
     * ascending order.  It is drawn scaled so its largest value in [lo, hi]
     * equals the largest value of this spectrum's envelope on a 1 cm-1 grid
     * over [lo, hi] (experimentalFactor); the frequency scale does not touch
     * it.  experimentalValue is NaN outside the data.
     */
    void setExperimental(const vector<double>& x, const vector<double>& a,
                         const string& label);
    void clearExperimental() { p_expX.clear(); p_expY.clear(); }
    bool hasExperimental() const { return p_expX.size() > 1; }
    const string& experimentalLabel() const { return p_expLabel; }
    double experimentalFactor(VibKind kind, double lo, double hi) const;
    double experimentalValue(double x, double factor) const;

    /** Whether the code's units string is one we know how to label. */
    static bool knownIntensityUnits(VibKind kind, const string& units);

  private:
    double drawn(VibKind kind, int i) const;
    void electronicRange(double minPos, double maxPos, bool any,
                         double *lo, double *hi) const;
    /** Position in the unit the stored values are in (cm-1 or eV), scaled. */
    double nativeOf(double x) const { return p_x == X_NM ? toEv(x) : x; }

    SpectrumXUnit  p_x;
    vector<string> p_notes;
    vector<double> p_freq;
    vector<string> p_irrep;
    vector<double> p_inten[VIB_KINDS];
    bool           p_has[VIB_KINDS];
    bool           p_relative[VIB_KINDS];
    string         p_units[VIB_KINDS];
    double         p_scale, p_fwhm;
    LineShape      p_shape;
    string         p_label, p_expLabel;
    bool           p_diff = false;
    vector<double> p_expX, p_expY;
    struct Other { std::shared_ptr<VibSpectrum> spec; string label, code; };
    vector<Other>  p_cmp;
};

/** What the CSV header says about where the spectrum came from. */
struct SpectrumCsvInfo
{
    string calculation;
    string code;
};

/**
 * The spectrum as CSV text (#392): '#' header lines, the stick table (every
 * mode, scaled wavenumber, the intensities present, symmetry), a blank line,
 * then the broadened curve of `kind` as x, y on a grid of `step` cm-1 from
 * lo to hi (no curve when the width is 0).  Numbers are written in the C
 * locale, so a decimal comma never splits a field.  With other
 * spectra set (VibSpectrum::addCompare) the sticks of each follow in a block
 * of their own and each curve is a further column, headed by the names.
 */
string vibSpectrumCsv(const VibSpectrum& spectrum, VibKind kind,
                      const SpectrumCsvInfo& info,
                      double lo, double hi, double step);

/**
 * The spectrum of `kind` as JCAMP-DX 4.24 (#986): a LINK file with the
 * broadened curve as XYDATA=(X++(Y..Y)) (AFFN; width, shape and scaling
 * factor in ##$ lines) and the sticks as a PEAK TABLE=(XY..XY) block, one
 * peak per line with its mode number as a $$ comment.  With width 0 there is
 * only the peak block.  Reads back through scripts/jcampdx.py.
 */
string vibSpectrumJcamp(const VibSpectrum& spectrum, VibKind kind,
                        const SpectrumCsvInfo& info,
                        double lo, double hi, double step);

#endif
