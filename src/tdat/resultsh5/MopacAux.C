// MOPAC's .aux file (keyword AUX) -> Model.  The orbitals are those of the
// NDDO Hamiltonian: orthonormal as they stand (Loewdin sense), so the file
// says basis/orthonormal and S = 1 is the overlap that applies to them.
#include "tdat/ResultsH5.H"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace resultsh5 {

namespace {

const double BOHR = 0.529177210903, EV = 27.211386245988, KCAL = 627.509474063;
const double DEBYE = 2.541746473;
const double MDYN = 15.5691412;       // mdyn/Angstrom in one Eh/bohr2
//  More orbitals than this are left out: the matrix alone is 200 MB.
const size_t MAX_AO = 5000;

const char* const SYM[] = {"X","H","He","Li","Be","B","C","N","O","F","Ne","Na","Mg","Al","Si","P","S","Cl","Ar",
  "K","Ca","Sc","Ti","V","Cr","Mn","Fe","Co","Ni","Cu","Zn","Ga","Ge","As","Se","Br","Kr",
  "Rb","Sr","Y","Zr","Nb","Mo","Tc","Ru","Rh","Pd","Ag","Cd","In","Sn","Sb","Te","I","Xe",
  "Cs","Ba","La","Ce","Pr","Nd","Pm","Sm","Eu","Gd","Tb","Dy","Ho","Er","Tm","Yb","Lu","Hf","Ta","W","Re",
  "Os","Ir","Pt","Au","Hg","Tl","Pb","Bi"};

int elementNumber(const string& s) {
  for (size_t z = 1; z < sizeof SYM/sizeof SYM[0]; z++) if (s == SYM[z]) return int(z);
  return 0;
}

//  Fixed-width columns may touch ("-1.5-20.3") and have D exponents.
void numbersIn(const string& line, vector<double>& out) {
  string t;
  for (size_t i = 0; i <= line.size(); i++) {
    char c = i < line.size() ? line[i] : ' ';
    if (c == 'D' || c == 'd') c = 'E';
    const bool sign = (c == '-' || c == '+') && !t.empty() && t.back() != 'E';
    if (isspace((unsigned char)c) || sign) {
      if (!t.empty()) out.push_back(atof(t.c_str()));
      t.clear();
      if (sign) t = c;
    } else t += c;
  }
}

//  " NAME:UNIT[count]=rest".  Data lines have no '='.
bool header(const string& line, string& name, string& rest) {
  const size_t eq = line.find('=');
  if (eq == string::npos || line.size() < 2 || line[0] != ' ' || !isupper((unsigned char)line[1])) return false;
  name = line.substr(1, eq - 1);
  const size_t cut = name.find_first_of(":[ ");
  if (cut != string::npos) name.erase(cut);
  rest = line.substr(eq + 1);
  return true;
}

string unquoted(string s) {
  s.erase(std::remove(s.begin(), s.end(), '"'), s.end());
  const size_t a = s.find_first_not_of(" \r"), b = s.find_last_not_of(" \r");
  return a == string::npos ? "" : s.substr(a, b - a + 1);
}

//  Component of a MOPAC function in the canonical order of its shell.
bool component(const string& t, int& l, int& k) {
  static const struct { const char* name; int l, k; } known[] = {
    {"S",0,0}, {"PX",1,0}, {"PY",1,1}, {"PZ",1,2},
    {"Z2",2,0}, {"XZ",2,1}, {"YZ",2,2}, {"X2",2,3}, {"XY",2,4}};
  for (const auto& e : known) if (t == e.name) { l = e.l; k = e.k; return true; }
  return false;
}

}  // namespace

bool readMopacAux(const string& path, Model& m, string& err) {
  std::ifstream in(path.c_str(), std::ios::binary);
  if (!in) { err = "cannot open " + path; return false; }

  std::map<string, vector<double> > num;
  std::map<string, vector<string> > txt;
  std::map<string, string> one;
  Trace path_;
  vector<double> stepX, stepG;
  //  Only these are kept; the overlap and density matrices are passed over.
  static const char* const numeric[] = {"ATOM_CORE", "AO_ATOMINDEX", "AO_ZETA", "ATOM_PQN",
    "ATOM_X", "ATOM_X_OPT", "ATOM_CHARGES", "AO_CHARGES", "GRADIENTS", "DIP_VEC", "EIGENVECTORS",
    "ALPHA_EIGENVECTORS", "BETA_EIGENVECTORS", "EIGENVALUES", "ALPHA_EIGENVALUES",
    "BETA_EIGENVALUES", "MOLECULAR_ORBITAL_OCCUPANCIES", "ALPHA_MOLECULAR_ORBITAL_OCCUPANCIES",
    "BETA_MOLECULAR_ORBITAL_OCCUPANCIES", "ORIENTATION_ATOM_X", "ISOTOPIC_MASSES", "VIB._FREQ",
    "NORMAL_MODES", "HESSIAN_MATRIX", "VIB._RED_MASS", "ATOM_X_UPDATED", "GRADIENTS_UPDATED"};
  static const char* const named[] = {"ATOM_EL", "ATOM_SYMTYPE", "M.O.SYMMETRY_LABELS",
    "ALPHA_M.O.SYMMETRY_LABELS", "BETA_M.O.SYMMETRY_LABELS"};
  auto isOne = [](const char* const* list, size_t n, const string& s) {
    for (size_t i = 0; i < n; i++) if (s == list[i]) return true;
    return false;
  };

  string line, name, rest;
  vector<double>* values = 0;
  vector<string>* labels = 0;
  bool complete = false, moLimit = false;
  while (std::getline(in, line)) {
    if (line.compare(0, 21, " END OF MOPAC PROGRAM") == 0 || line.compare(0, 18, " END OF MOPAC FILE") == 0) {
      complete = true; values = 0; labels = 0; continue;
    }
    if (line.size() > 1 && line[1] == '#') { if (line.find("###") != string::npos) { values = 0; labels = 0; } continue; }
    if (header(line, name, rest)) {
      values = 0; labels = 0;
      if (name == "ATOM_EL") {          // the next data set of the same file
        num.clear(); txt.clear(); moLimit = false; complete = false;
      }
      //  A new final structure: what belonged to the one before is void.
      if (name == "ATOM_X_OPT")
        for (const char* old : {"EIGENVECTORS", "ALPHA_EIGENVECTORS", "BETA_EIGENVECTORS", "GRADIENTS",
                                "HESSIAN_MATRIX", "VIB._FREQ", "NORMAL_MODES", "ATOM_CHARGES"}) num.erase(old);
      if (isOne(numeric, sizeof numeric/sizeof numeric[0], name)) {
        const size_t nao = num["AO_ATOMINDEX"].size();
        if (name.find("EIGENVECTORS") != string::npos && nao > MAX_AO) { moLimit = true; continue; }
        values = &num[name];
        values->clear();
        numbersIn(rest, *values);
      } else if (isOne(named, sizeof named/sizeof named[0], name)) {
        labels = &txt[name];
        labels->clear();
      } else one[name] = unquoted(rest);
      if (name == "HEAT_OF_FORM_UPDATED") {
        string v = rest;
        std::replace(v.begin(), v.end(), 'D', 'E');
        path_.energy.push_back(atof(v.c_str())/KCAL);
      }
      continue;
    }
    if (values) {
      numbersIn(line, *values);
      const size_t n3 = 3*txt["ATOM_EL"].size();
      if (values->size() == n3 && values == &num["ATOM_X_UPDATED"]) stepX.insert(stepX.end(), values->begin(), values->end());
      if (values->size() == n3 && values == &num["GRADIENTS_UPDATED"]) stepG.insert(stepG.end(), values->begin(), values->end());
    } else if (labels) {
      std::istringstream is(line);
      string t;
      while (is >> t) labels->push_back(t);
    }
  }
  if (one["MOPAC_VERSION"].empty() || txt["ATOM_EL"].empty()) { err = "not a MOPAC .aux file: " + path; return false; }
  if (!complete) { err = "the .aux file ends early (the run did not finish): " + path; return false; }

  m = Model();
  const size_t N = txt["ATOM_EL"].size();
  for (const string& s : txt["ATOM_EL"]) {
    const int z = elementNumber(s);
    if (z == 0) { err = "unknown element " + s + " in " + path; return false; }
    m.atomicNumber.push_back(z);
    m.label.push_back(s);
  }
  const vector<double>& x = num["ATOM_X_OPT"].size() == 3*N ? num["ATOM_X_OPT"] : num["ATOM_X"];
  if (x.size() != 3*N) { err = "no coordinates in " + path; return false; }
  for (double v : x) m.coord.push_back(v/BOHR);
  if (num["ATOM_CORE"].size() == N) m.nuclearCharge = num["ATOM_CORE"];

  m.provenance["code"] = "MOPAC";
  m.provenance["code_version"] = one["MOPAC_VERSION"];
  m.provenance["method"] = one["METHOD"];
  m.provenance["source_file"] = path.substr(path.find_last_of("/\\") + 1);
  m.provenance["source_sha256"] = sha256File(path);
  m.provenance["converter_version"] = CONVERTER_VERSION;
  const string kw = " " + one["KEYWORDS"] + " ";
  const size_t eps = kw.find(" EPS=");
  if (eps != string::npos)
    m.provenance["solvent"] = "COSMO, " + kw.substr(eps + 1, kw.find(' ', eps + 1) - eps - 1);
  if (one.count("HEAT_OF_FORMATION")) {
    string v = one["HEAT_OF_FORMATION"];
    std::replace(v.begin(), v.end(), 'D', 'E');
    m.geomEnergy.assign(1, atof(v.c_str())/KCAL);
    m.provenance["energy"] = "heat of formation, not a total energy";
  }
  if (num["ATOM_CHARGES"].size() == N) {
    Charges c; c.scheme = "mopac"; c.q = num["ATOM_CHARGES"]; m.charges.push_back(c);
  }
  if (num["DIP_VEC"].size() == 3) {
    Multipoles p;
    for (double v : num["DIP_VEC"]) p.dipole.push_back(v/DEBYE);
    m.multipoles.push_back(p);
  }
  //  A gradient in internal coordinates has the same heading; only Cartesian
  //  components add up to nothing.
  if (num["GRADIENTS"].size() == 3*N) {
    Gradient g;
    double sum[3] = {0,0,0}, size = 0;
    for (size_t i = 0; i < 3*N; i++) {
      g.g.push_back(num["GRADIENTS"][i]*BOHR/KCAL);
      sum[i%3] += num["GRADIENTS"][i]; size = std::max(size, std::fabs(num["GRADIENTS"][i]));
    }
    if (std::fabs(sum[0]) + std::fabs(sum[1]) + std::fabs(sum[2]) < 0.05 + 1e-3*size) m.gradient.push_back(g);
  }

  // ---- basis and orbitals
  const vector<double>& atomOf = num["AO_ATOMINDEX"];
  const vector<string>& type = txt["ATOM_SYMTYPE"];
  const size_t nao = atomOf.size();
  vector<size_t> to(nao);
  bool basisOk = nao > 0 && type.size() == nao && num["AO_ZETA"].size() == nao && num["ATOM_PQN"].size() == nao;
  for (size_t i = 0; basisOk && i < nao; ) {
    Shell s;
    int k = 0;
    basisOk = component(type[i], s.l, k) && atomOf[i] >= 1 && atomOf[i] <= N && i + (2*s.l + 1) <= nao;
    if (!basisOk) break;
    s.atom = int(atomOf[i]) - 1;
    s.n = int(num["ATOM_PQN"][i]);
    s.exponent.assign(1, num["AO_ZETA"][i]);
    s.coef.assign(1, 1.0);
    const size_t first = i;
    for (int c = 0; c < 2*s.l + 1; c++, i++) {
      int l = -1;
      if (!component(type[i], l, k) || l != s.l || atomOf[i] != s.atom + 1) { basisOk = false; break; }
      to[i] = first + k;
    }
    m.basis.shells.push_back(s);
  }
  if (!basisOk) { m.basis.shells.clear(); m.basis.type = "none"; return true; }
  m.basis.type = "STO";
  m.basis.orthonormal = true;
  m.basis.name = one["METHOD"];
  m.provenance["ao_convention"] = "orbitals of an NDDO Hamiltonian: coefficients refer to Loewdin-orthonormal "
    "functions, the overlap that applies is S = 1 (not that of the Slater functions)";

  string spin = one["SPIN_COMPONENT"];
  std::replace(spin.begin(), spin.end(), 'D', 'E');
  const double ne = atof(one["NUM_ELECTRONS"].c_str()), ms = atof(spin.c_str());
  if (ne > 0) { m.nelectron[0] = int(std::floor(ne/2 + ms + 0.5)); m.nelectron[1] = int(ne + 0.5) - m.nelectron[0]; }

  const bool open = !num["ALPHA_EIGENVECTORS"].empty();
  string why = moLimit ? "more than " + std::to_string(MAX_AO) + " functions" : "";
  vector<double> onAo(nao, 0.0);
  for (int sp = 0; sp < (open ? 2 : 1) && why.empty(); sp++) {
    const string pre = !open ? "" : sp == 0 ? "ALPHA_" : "BETA_";
    const vector<double>& c = num[pre + "EIGENVECTORS"];
    if (c.empty()) { why = "none in the .aux file"; break; }
    Mos mo;
    mo.spin = sp;
    mo.nao = nao;
    mo.nmo = c.size()/nao;
    mo.occupation = num[pre + "MOLECULAR_ORBITAL_OCCUPANCIES"];
    for (double e : num[pre + "EIGENVALUES"]) mo.energy.push_back(e/EV);
    if (c.size() != mo.nmo*nao || mo.occupation.size() != mo.nmo || mo.energy.size() != mo.nmo) {
      why = "their numbers do not agree"; break;
    }
    mo.coef.assign(c.size(), 0.0);
    for (size_t i = 0; i < mo.nmo; i++)
      for (size_t a = 0; a < nao; a++) {
        mo.coef[i*nao + to[a]] = c[i*nao + a];
        onAo[a] += mo.occupation[i]*c[i*nao + a]*c[i*nao + a];
      }
    const vector<string>& sym = txt[pre + "M.O.SYMMETRY_LABELS"];
    if (sym.size() == mo.nmo) mo.symmetry = sym;
    m.mos.push_back(mo);
  }
  //  Orbitals and occupations have to give MOPAC's own population of every
  //  function: a part of the orbitals or a C.I. state does not.
  if (why.empty() && num["AO_CHARGES"].size() == nao)
    for (size_t a = 0; a < nao; a++)
      if (std::fabs(onAo[a] - num["AO_CHARGES"][a]) > 1e-3) {
        why = "orbitals and occupations do not give the populations MOPAC prints (part of the orbitals, or C.I.)";
        break;
      }
  if (!why.empty()) { m.mos.clear(); m.provenance["orbitals"] = "not stored: " + why; }

  // ---- force constants: another orientation, turned back to the orbitals'
  const size_t n = 3*N;
  const vector<double>& h = num["HESSIAN_MATRIX"];
  const vector<double>& mass = num["ISOTOPIC_MASSES"];
  const vector<double>& f = num["VIB._FREQ"];
  if (mass.size() == N) m.mass = mass;
  double R[9];
  vector<double> from;
  for (double v : num["ORIENTATION_ATOM_X"]) from.push_back(v/BOHR);
  if (m.mass.size() == N && f.size() == n && from.size() == n && rigidRotation(from, m.coord, R)) {
    if (h.size() == n*(n + 1)/2) {
      vector<double> H(n*n);
      size_t k = 0;
      for (size_t i = 0; i < n; i++)
        for (size_t j = 0; j <= i; j++, k++)
          H[i*n + j] = H[j*n + i] = h[k]*std::sqrt(mass[i/3]*mass[j/3])/MDYN;
      Hessian hs;
      hs.method = one["METHOD"];
      hs.upper = rotatedHessian(H, n, R);
      m.hessian.push_back(hs);
    }
    //  MOPAC lists the vibrations first, then the free rotations and
    //  translations: five of them for a linear molecule, else six.
    const size_t nv = n - (N == 1 ? 3 : linearMolecule(m.coord) ? 5 : 6);
    Vib v;
    v.frequency.assign(f.begin(), f.begin() + nv);
    if (num["VIB._RED_MASS"].size() == n)
      v.reducedMass.assign(num["VIB._RED_MASS"].begin(), num["VIB._RED_MASS"].begin() + nv);
    if (num["NORMAL_MODES"].size() == n*n) {
      v.mode.assign(num["NORMAL_MODES"].begin(), num["NORMAL_MODES"].begin() + nv*n);
      rotateVectors(v.mode, R);
    }
    if (nv > 0) m.vib.push_back(v);
  }

  const bool dynamics = kw.find(" IRC") != string::npos || kw.find(" DRC") != string::npos;
  if (!dynamics && stepX.size() >= 2*n && path_.energy.size() == stepX.size()/n) {
    path_.name = "optimization";
    for (double v : stepX) path_.coord.push_back(v/BOHR);
    if (stepG.size() == stepX.size()) for (double v : stepG) path_.gradient.push_back(v*BOHR/KCAL);
    m.trace.push_back(path_);
  }
  return true;
}

// ---- rigid rotations -------------------------------------------------------

namespace {
void centre(const vector<double>& x, double c[3]) {
  c[0] = c[1] = c[2] = 0;
  for (size_t i = 0; i < x.size(); i++) c[i%3] += x[i]/(x.size()/3);
}
}

//  Horn's quaternion method: a proper rotation, also for flat and linear
//  molecules.  False when the two are not the same rigid structure.
bool rigidRotation(const vector<double>& from, const vector<double>& to, double R[9]) {
  if (from.size() != to.size() || from.empty()) return false;
  double a[3], b[3], S[3][3] = {{0}};
  centre(from, a); centre(to, b);
  for (size_t i = 0; i < from.size(); i += 3)
    for (int p = 0; p < 3; p++) for (int q = 0; q < 3; q++) S[p][q] += (from[i+p] - a[p])*(to[i+q] - b[q]);
  double A[4][4] = {
    {S[0][0]+S[1][1]+S[2][2], S[1][2]-S[2][1], S[2][0]-S[0][2], S[0][1]-S[1][0]},
    {0, S[0][0]-S[1][1]-S[2][2], S[0][1]+S[1][0], S[2][0]+S[0][2]},
    {0, 0, -S[0][0]+S[1][1]-S[2][2], S[1][2]+S[2][1]},
    {0, 0, 0, -S[0][0]-S[1][1]+S[2][2]}};
  double V[4][4] = {{1,0,0,0},{0,1,0,0},{0,0,1,0},{0,0,0,1}};
  for (int i = 0; i < 4; i++) for (int j = 0; j < i; j++) A[i][j] = A[j][i];
  for (int sweep = 0; sweep < 60; sweep++)
    for (int p = 0; p < 4; p++) for (int q = p + 1; q < 4; q++) {
      if (std::fabs(A[p][q]) < 1e-300) continue;
      const double th = (A[q][q] - A[p][p])/(2*A[p][q]);
      const double t = (th >= 0 ? 1 : -1)/(std::fabs(th) + std::sqrt(th*th + 1));
      const double c = 1/std::sqrt(t*t + 1), s = t*c;
      for (int k = 0; k < 4; k++) { const double x = A[k][p], y = A[k][q]; A[k][p] = c*x - s*y; A[k][q] = s*x + c*y; }
      for (int k = 0; k < 4; k++) { const double x = A[p][k], y = A[q][k]; A[p][k] = c*x - s*y; A[q][k] = s*x + c*y; }
      for (int k = 0; k < 4; k++) { const double x = V[k][p], y = V[k][q]; V[k][p] = c*x - s*y; V[k][q] = s*x + c*y; }
    }
  int best = 0;
  for (int i = 1; i < 4; i++) if (A[i][i] > A[best][best]) best = i;
  const double w = V[0][best], x = V[1][best], y = V[2][best], z = V[3][best];
  const double r[9] = {w*w+x*x-y*y-z*z, 2*(x*y-w*z), 2*(x*z+w*y),
                       2*(x*y+w*z), w*w-x*x+y*y-z*z, 2*(y*z-w*x),
                       2*(x*z-w*y), 2*(y*z+w*x), w*w-x*x-y*y+z*z};
  std::copy(r, r + 9, R);
  for (size_t i = 0; i < from.size(); i += 3)
    for (int p = 0; p < 3; p++) {
      double v = b[p] - to[i+p];
      for (int q = 0; q < 3; q++) v += R[3*p+q]*(from[i+q] - a[q]);
      if (std::fabs(v) > 2e-3) return false;
    }
  return true;
}

void rotateVectors(vector<double>& v, const double R[9]) {
  for (size_t i = 0; i + 2 < v.size(); i += 3) {
    const double a[3] = {v[i], v[i+1], v[i+2]};
    for (int p = 0; p < 3; p++) v[i+p] = R[3*p]*a[0] + R[3*p+1]*a[1] + R[3*p+2]*a[2];
  }
}

vector<double> rotatedHessian(vector<double> H, size_t n, const double R[9]) {
  rotateVectors(H, R);                              // the column index of every row
  for (size_t i = 0; i < n; i++) for (size_t j = 0; j < i; j++) std::swap(H[i*n+j], H[j*n+i]);
  rotateVectors(H, R);
  vector<double> up;
  up.reserve(n*(n + 1)/2);
  for (size_t i = 0; i < n; i++) for (size_t j = i; j < n; j++) up.push_back(H[i*n+j]);
  return up;
}

bool linearMolecule(const vector<double>& x) {
  if (x.size() < 9) return x.size() == 6;
  double c[3], far = 0, u[3] = {0,0,0};
  centre(x, c);
  for (size_t i = 0; i < x.size(); i += 3) {
    double d = 0;
    for (int k = 0; k < 3; k++) d += (x[i+k]-c[k])*(x[i+k]-c[k]);
    if (d > far) { far = d; for (int k = 0; k < 3; k++) u[k] = (x[i+k]-c[k])/std::sqrt(d); }
  }
  for (size_t i = 0; i < x.size(); i += 3) {
    double d = 0, p = 0;
    for (int k = 0; k < 3; k++) { d += (x[i+k]-c[k])*(x[i+k]-c[k]); p += (x[i+k]-c[k])*u[k]; }
    if (d - p*p > 1e-6*far) return false;
  }
  return true;
}

//  d functions turn as the symmetric traceless matrix they are the
//  components of; MOPAC has no higher ones.
bool reorient(Model& m, const vector<double>& target, string& err) {
  double R[9];
  if (m.nframes() != 1 || !rigidRotation(m.coord, target, R)) { err = "not the same rigid structure"; return false; }
  for (const Shell& s : m.basis.shells) if (s.cartesian || s.l > 2) { err = "only s, p and d functions can be turned"; return false; }
  const double r3 = std::sqrt(3.0);
  for (Mos& mo : m.mos)
    for (size_t i = 0; i < mo.nmo; i++) {
      size_t o = i*mo.nao;
      for (const Shell& s : m.basis.shells) {
        double* c = &mo.coef[o];
        if (s.l == 1) { vector<double> v(c, c + 3); rotateVectors(v, R); std::copy(v.begin(), v.end(), c); }
        if (s.l == 2) {
          //  c.d(r) = r'Mr with d(z2) = (2zz-xx-yy)/2, d(xz) = r3 xz, d(x2-y2) = r3/2 (xx-yy)
          const double xx = -c[0]/2 + r3/2*c[3], yy = -c[0]/2 - r3/2*c[3];
          const double M[9] = {xx, r3/2*c[4], r3/2*c[1], r3/2*c[4], yy, r3/2*c[2], r3/2*c[1], r3/2*c[2], c[0]};
          double T[9] = {0};
          for (int p = 0; p < 3; p++) for (int q = 0; q < 3; q++)
            for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) T[3*p+q] += R[3*p+a]*M[3*a+b]*R[3*q+b];
          c[0] = T[8]; c[1] = 2/r3*T[2]; c[2] = 2/r3*T[5]; c[3] = (T[0] - T[4])/r3; c[4] = 2/r3*T[1];
        }
        o += 2*s.l + 1;
      }
    }
  const size_t n = 3*m.natoms();
  for (Hessian& h : m.hessian) {
    vector<double> H(n*n);
    size_t k = 0;
    for (size_t i = 0; i < n; i++) for (size_t j = i; j < n; j++, k++) H[i*n+j] = H[j*n+i] = h.upper[k];
    h.upper = rotatedHessian(H, n, R);
  }
  for (Gradient& g : m.gradient) rotateVectors(g.g, R);
  for (Vib& v : m.vib) rotateVectors(v.mode, R);
  for (Multipoles& p : m.multipoles) rotateVectors(p.dipole, R);
  m.trace.clear();                                  // in the old orientation
  m.coord = target;
  return true;
}

}  // namespace resultsh5
