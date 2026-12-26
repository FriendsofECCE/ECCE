#ifndef BANDPLOT__H
#define BANDPLOT__H

#include <cmath>
#include <string>
#include <vector>

/**
 * What a band structure plot needs, from the stored properties of any
 * plane-wave code (BANDS, BANDPATH, EFERMI, BANDFILL, BANDGAP), without wx.
 * Energies in eV, distances along the path in the unit they were stored in.
 */
struct BandPlotInput
{
  std::vector<double> distance;          // one per k-point
  std::vector<std::vector<double>> k;    // fractional k per point; may be empty
  std::vector<std::string> labels;       // corner names, "-" between corners
  int bands = 0;
  std::vector<double> energies;          // k-points x bands
  double fermi = NAN;                    // NaN: not stored
  int filled = 0;                        // bands filled at every k; 0: not stored
  double reportedGap = NAN;              // the program's own gap, NaN: none
};

class BandPlot
{
  public:
    enum Zero { AS_STORED, FERMI, VALENCE_TOP };
    struct Corner { double x; std::string label; };
    /** First and last point of a stretch without a jump in k. */
    struct Segment { int from, to; };

    explicit BandPlot(const BandPlotInput& in);

    /** Empty, or why there is nothing to draw. */
    const std::string& problem() const { return p_problem; }
    int points() const { return (int)p_in.distance.size(); }
    int bands() const { return p_in.bands; }
    double x(int point) const { return p_in.distance[point]; }
    /** Relative to the zero of the plot. */
    double energy(int point, int band) const { return raw(point, band) - p_zero; }
    Zero zero() const { return p_zeroKind; }
    double zeroEnergy() const { return p_zero; }
    std::string axisLabel() const;

    /** Labelled points; the two sides of a jump share one, "U|K". */
    const std::vector<Corner>& corners() const { return p_corners; }
    const std::vector<Segment>& segments() const { return p_segments; }

    /** Bands that lie wholly below the gap; 0 without a gap. */
    int filled() const { return hasGap() ? p_filled : 0; }
    bool hasGap() const { return p_gap > 0; }
    double gap() const { return p_gap; }
    double directGap() const { return p_direct; }
    /** Equal within the last printed digit. */
    bool isDirect() const { return hasGap() && p_direct - p_gap < 2.5e-5; }
    int topAt() const { return p_topAt; }
    int bottomAt() const { return p_bottomAt; }
    int directAt() const { return p_directAt; }
    /** Zero-based bands with energies on both sides of the Fermi level. */
    const std::vector<int>& crossing() const { return p_crossing; }

    /** Stored energy up to which states are filled: the middle of the gap, or
        the Fermi level without one; NaN when neither is known. */
    double fillLevel() const;
    /** The same for one band, +-infinity for a band wholly filled or empty.
        With a gap bands are counted, so a level close to a band edge does not
        cut it.  All filled when nothing is known. */
    double fillLevel(int band) const;
    /** A curve cut where its energy y passes the level (interpolated), so
        that neighbouring pieces meet. */
    struct Piece { bool filled; std::vector<double> x, y; };
    static std::vector<Piece> split(const std::vector<double>& x, const std::vector<double>& y, double level);

    /** "G", "80 % of the way from G to X", with Greek names as such (UTF-8). */
    std::string place(int point) const;
    /** The gap, or the lack of one, in a sentence or two (UTF-8). */
    std::string words() const;
    /** The energy range to open with: valence bands without deep semicore
        levels, and some empty bands. */
    void defaultRange(double *lo, double *hi) const;
    void fullRange(double *lo, double *hi) const;

    std::string csv() const;

    static std::string display(const std::string& label);

  private:
    double raw(int point, int band) const { return p_in.energies[(size_t)point * p_in.bands + band]; }
    bool isCorner(int point) const { return p_in.labels[point] != "-"; }
    void findPath();
    void findGap();

    BandPlotInput p_in;
    std::string p_problem;
    Zero p_zeroKind = AS_STORED;
    double p_zero = 0;
    std::vector<Corner> p_corners;
    std::vector<Segment> p_segments;
    std::vector<int> p_crossing;
    int p_filled = 0;
    bool p_overlap = false;    // an empty band reaches below a filled one
    double p_gap = 0, p_direct = 0;
    int p_topAt = -1, p_bottomAt = -1, p_directAt = -1;
};

#endif
