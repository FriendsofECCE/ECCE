/**
 * @file
 * ECCE's internal results model (results.h5, format_version 1): plain
 * structs, HDF5 read/write, converters, and the invariants that say
 * whether a conversion kept the physics.  No wx, no ECCE object graph.
 * Layout, units and the canonical AO order:
 * docs/claude/codereg/results-h5-format.md
 *
 * Two purposes drive the design: a later calculation in any code can
 * start from what an earlier one left (geometry, Hessian, orbitals as a
 * guess), and one small file replaces bulky ones (.chk, .gbw).
 *
 * Atomic units throughout (bohr, hartree, e).  Frequencies are in cm-1.
 */
#ifndef RESULTSH5_HH
#define RESULTSH5_HH

#include <cmath>
#include <map>
#include <string>
#include <vector>

struct EspBasisFunction;

namespace resultsh5 {

using std::string;
using std::vector;

const int FORMAT_VERSION = 1;
const char* const CONVERTER_VERSION = "resultsh5-1";

struct Shell {
  int atom = 0;              // 0-based index into Model::atomicNumber
  int l = 0;
  bool cartesian = false;    // false: real spherical (2l+1), true: Cartesian
  int n = 0;                 // STO principal quantum number, 0 for GTO
  vector<double> exponent;   // GTO exponent or STO zeta
  vector<double> coef;       // on UNNORMALISED primitives; each AO is
                             // renormalised to 1, so only ratios matter
};

struct Basis {
  string type = "GTO";       // GTO | STO | none (plane waves)
  bool orthonormal = false;  // semiempirical: S = 1, not computable
  string name;
  vector<Shell> shells;
  size_t nao() const;
};

// ECP, GTH or other pseudopotential (parameters only, never interpreted
// by the invariants).
struct Ecp {
  string kind;               // "ECP" | "GTH" | "PP"
  vector<int> atom;
  vector<string> name;
  vector<int> ncore;
  vector<double> params;     // flattened, kind specific
};

struct Mos {
  int spin = 0;              // 0 alpha, 1 beta
  int geometry = 0;
  size_t nmo = 0, nao = 0;
  vector<double> coef;       // nmo x nao, MO-major, canonical AO order,
                             // AOs unit-normalised
  vector<double> energy, occupation;
  vector<string> symmetry;   // empty when the source had none
};

struct Hessian  { int geometry = 0; string method; vector<double> upper; };  // 3N(3N+1)/2, row-wise upper triangle
struct Gradient { int geometry = 0; vector<double> g; };
struct Charges  { string scheme; int geometry = 0; vector<double> q; };
struct Multipoles { int geometry = 0; vector<double> dipole, quadrupole; };  // 3; 6 (xx xy xz yy yz zz)
struct Tensor   { string name; int geometry = 0; vector<long long> dims; vector<double> data; };

struct Vib {
  vector<double> frequency, irIntensity, reducedMass;
  vector<double> ramanActivity;   // as the code prints it (A^4/amu)
  vector<double> mode;       // nmodes x 3N, Cartesian displacements as the
                             // code printed them (each code normalises its own way)
  int geometry = 0;
};

// Plane-wave codes: bands only, never wavefunctions.  NAN = not known.
struct Bands {
  vector<double> kpoint, weight;       // nk*3 (fractional), nk
  vector<double> distance;             // along a path, 1/bohr
  vector<string> label;                // names of the path's corners, "-" between
  size_t nspin = 1, nk = 0, nband = 0;
  vector<double> energy, occupation;   // [spin][k][band]
  double fermi = 0;
  bool hasFermi = false;
  int filled[2] = {0, 0};              // bands filled at every k, per spin; 0 = metal
  double gap = NAN;
};

// Density of states per cell.  nset 1: both spins; 3: total, alpha, beta.
struct Dos {
  size_t nset = 1;
  vector<double> energy;               // n, hartree
  vector<double> density, integral;    // nset x n: states/hartree, states below
  double fermi = NAN, valenceTop = NAN, conductionBottom = NAN;
};

// One path through configuration space (#883): an optimisation, a scan, an
// IRC, an MD run or an ensemble.  Every array has one entry per point;
// absent quantities stay empty.
struct Trace {
  string name;               // optimization | scan | irc | md | ensemble
  vector<double> coord;      // npoint x natoms x 3, bohr
  vector<double> energy;     // hartree
  vector<double> value;      // scan/IRC coordinate (bohr, radian or as valueUnit)
  string valueUnit;
  vector<double> gradient;   // npoint x natoms x 3, hartree/bohr
  vector<double> cell;       // npoint x 3 x 3, rows a,b,c, bohr
  vector<double> time;       // MD, ps
  size_t npoint(size_t natoms) const { return natoms ? coord.size()/(3*natoms) : 0; }
};

struct TrajectoryRef { string file, sha256; long long nframes = 0; double dt = 0; };
struct Series { string name, unit; vector<double> time, value; };

struct Model {
  int formatVersion = FORMAT_VERSION;
  std::map<string,string> provenance;   // code, code_version, method,
                                        // basis_name, source_file,
                                        // source_sha256, converter_version
  vector<int> atomicNumber;
  vector<double> nuclearCharge;         // effective (ECP) charge; empty = Z
  vector<double> mass;                  // amu, the ones the code used; empty = standard
  vector<string> label;
  // nframes x natoms x 3, bohr; energy per frame (hartree)
  vector<double> coord, geomEnergy;
  bool hasCell = false;
  double lattice[9] = {0,0,0,0,0,0,0,0,0};   // rows a,b,c, bohr
  int pbc[3] = {0,0,0};

  Basis basis;
  Ecp ecp;
  vector<Mos> mos;
  vector<Hessian> hessian;
  vector<Gradient> gradient;
  vector<Charges> charges;
  vector<Multipoles> multipoles;
  vector<Vib> vib;
  vector<Tensor> tensor;
  Bands bands;                          // along a path
  Bands bandsScf;                       // at the k-points of the SCF
  Dos dos;
  vector<TrajectoryRef> trajectory;
  vector<Series> series;
  vector<Trace> trace;
  int nelectron[2] = {-1,-1};           // alpha, beta; -1 unknown
  // Root attribute: "ok: ..." or "failed: ..." from the checks made when
  // ECCE wrote the file; empty for files from the converters.  Readers that
  // feed views ignore a file marked failed.
  string checks;

  size_t natoms() const { return atomicNumber.size(); }
  size_t nframes() const { return natoms() ? coord.size()/(3*natoms()) : 0; }
};

// false only to measure what compression saves (size table in the docs)
extern bool compression;
bool writeFile(const string& path, const Model& m, string& err);
bool readFile(const string& path, Model& m, string& err);

// Converters; false with err set on failure.
bool readMolden(const string& path, Model& m, string& err);
bool writeMolden(const string& path, const Model& m, string& err);
bool readFchk(const string& path, Model& m, string& err);
bool readOrcaHess(const string& path, Model& m, string& err);   // merges into m
bool readCp2kOutput(const string& path, Model& m, string& err); // merges into m
// MOPAC's .aux (AUX(PRECISION=9,MOS=99999)): replaces m.  Hessian and modes
// are turned into the orientation of the orbitals.
bool readMopacAux(const string& path, Model& m, string& err);

// Rigid structures.  R takes `from` onto `to` (row-major, proper).
bool rigidRotation(const vector<double>& from, const vector<double>& to, double R[9]);
void rotateVectors(vector<double>& v, const double R[9]);
vector<double> rotatedHessian(vector<double> H, size_t n, const double R[9]);  // upper triangle
// Translations and rotations, mass-weighted and orthonormal: 6, 5 for a linear
// molecule (atoms within about offAxis bohr of the axis), 3 for an atom.
vector<vector<double> > rigidMotions(const vector<double>& coord, const vector<double>& mass, double offAxis = 1e-3);
// Turn a one-frame model with s, p and d functions onto other coordinates
// of the same structure (bohr).
bool reorient(Model& m, const vector<double>& target, string& err);

string sha256File(const string& path);

// Overlap of two functions of a model, summed over the images of b in a
// periodic cell (the Gamma point).
double cellOverlap(const Model& m, const EspBasisFunction& a, const EspBasisFunction& b);
// Canonical AOs (unit self-overlap) at one geometry frame.
bool buildAos(const Model& m, int geometry, vector<EspBasisFunction>& aos, string& err);
bool overlapMatrix(const Model& m, int geometry, vector<double>& S, string& err);

struct Invariants {
  bool haveMos = false;
  double traceErr[2] = {0,0};   // |tr(P S) - N| per spin
  bool haveValence = false;
  double charge = 0;            // with an ECP: sum of the charges left - electrons
  double orthoErr = 0;          // max |C^T S C - 1| over occupied MOs
  bool haveHessian = false;
  bool haveFreq = false;
  double freqDiff = 0;          // cm-1, Hessian-derived against stored
  string report;
  bool ok = true;
};
Invariants check(const Model& m);
// cm-1, negative = imaginary; masses chosen from provenance code
bool frequenciesFromHessian(const Model& m, const Hessian& h, vector<double>& freq, double offAxis = 1e-3);

}
#endif
