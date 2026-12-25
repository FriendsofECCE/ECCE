#ifndef DIFFRACTION_H
#define DIFFRACTION_H

#include <vector>

//  Sums over atoms and reflections behind ecce-xrd.  Lengths in Angstrom,
//  reciprocal lengths (g = 1/d) in 1/Angstrom, 2theta in degrees, B in Angstrom^2.
namespace Diffraction {

typedef std::vector<double> Row;

//  f(s) = sum a exp(-b s^2) + c with s = sin(theta)/lambda
struct FormFactor {
  double a[4], b[4], c;
  double at(double s) const;
};

struct Atoms {
  std::vector<FormFactor> kinds;
  std::vector<int> kind;        // of each atom
};

struct Crystal : Atoms {
  double lattice[3][3];         // rows a, b, c
  Row    frac, occ;             // x y z per atom
};

//  Which reflections of the sphere 0 < g <= gmax are wanted
struct Sphere {
  double gmax;
  bool   hasZone, hasLine;
  double zone[3], offset;       // u h + v k + w l = offset
  double d, dtol, s;            // |1/g - d| <= dtol; f is taken at s
  Sphere() : gmax(0), hasZone(false), hasLine(false), offset(0), d(0), dtol(0), s(0) {}
};

struct Reflections {
  Row hkl, g, f2;               // hkl: three per reflection
};

//  |F|^2 = |sum occ f exp(-B s^2) exp(2 pi i h.x)|^2
Reflections reflections(const Crystal& c, const Sphere& which, double bfactor);
Row structureFactors2(const Crystal& c, const Row& hkl, const Row& s, double bfactor);
double strongest(const Crystal& c, double gmax, double bfactor);

struct PowderOptions {
  double wavelength, ttMin, ttMax, bfactor, dtol;
  bool   hasPref;               // March-Dollase about the direction pref
  double pref[3], prefR;
  PowderOptions() : wavelength(1.5406), ttMin(5), ttMax(90), bfactor(0), dtol(1e-4), hasPref(false), prefR(1) {}
};

struct PowderLines {
  Row hkl, d, tt, f, mult, intensity;   // by 2theta; f: root mean square of |F|
};

PowderLines powder(const Crystal& c, const PowderOptions& o);

//  A pseudo-Voigt of unit height times intensity at each position on the grid
//  tt (rising); eta 1 is Lorentzian.
Row peaks(const Row& tt, const Row& position, const Row& intensity, double fwhm, double eta);

//  sum_ij f_i f_j sinc(q r_ij) with q = 4 pi s.  binWidth > 0: distances are
//  counted in bins of that width; 0: every pair on its own.
Row debye(const Atoms& atoms, const Row& xyz, const Row& occ, const Row& q, double bfactor, double binWidth);

//  J_0..J_nmax
void bessel(double x, int nmax, double* out);

//  Atoms in cylindrical coordinates about the fibre axis
struct Model : Atoms {
  Row r, phi, z;
};

struct Helix {
  double repeat, weight;
  int    units, turns;
  Helix() : repeat(0), weight(0), units(0), turns(0) {}     // units 0: no helix
};

//  Cylindrically averaged |F|^2, rs x zs (rows: R)
Row cylinder(const Model& m, const Row& rs, const Row& zs, double bfactor);
//  Weights of a helix's layer lines, rs x layers
Row layerLines(const Model& m, const Helix& h, const Row& rs, const Row& layers, double bfactor);
//  The lines broadened along Z by a fibre of this length (0: not), rs x zs
Row helixGrid(const Model& m, const Helix& h, const Row& rs, const Row& zs, double bfactor, double length);

struct FibreOptions {
  bool   film;                  // a flat film; else the (R, Z) plane
  int    pixels;
  double wavelength, distance, size, tilt;      // film: mm, degrees
  double rmax, zmax;                            // plane
  double bfactor, length, misalignment, step;
  FibreOptions() : film(true), pixels(400), wavelength(1.5418), distance(30), size(40), tilt(0), rmax(0.5),
                   zmax(0.5), bfactor(20), length(100), misalignment(8), step(0.005) {}
};

struct FibreImage {
  Row r, z, intensity;          // pixels x pixels, the top row first
};

FibreImage fibre(const Model& m, const Helix& h, const FibreOptions& o);

struct FrameOptions {
  int    pixels;
  double size, distance, mosaic, gamma;
  bool   noise, beamstop, dark;
  unsigned long long seed;
  FrameOptions() : pixels(1000), size(150), distance(90), mosaic(0), gamma(0.8), noise(true), beamstop(true),
                   dark(false), seed(1) {}
};

//  Detector counts of spots at x, y (mm, y up)
Row frame(const Row& x, const Row& y, const Row& intensity, const FrameOptions& o);
//  The counts as red, green, blue bytes
std::vector<unsigned char> frameColours(const Row& counts, double gamma, bool dark);

}

#endif
