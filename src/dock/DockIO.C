#include "dock/DockPrep.H"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <vector>

namespace {

std::string trim(const std::string& s)
{
  size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return "";
  size_t b = s.find_last_not_of(" \t\r\n");
  return s.substr(a, b-a+1);
}

// A V3000 line, with its "M  V30 " prefix taken off and any continuation
// (a line ending in "-") joined on.  Returns false at end of file.
bool v3000Line(std::istream& is, std::string& out)
{
  out.clear();
  std::string line;
  while (std::getline(is, line)) {
    std::string t = trim(line);
    if (t.compare(0, 7, "M  V30 ") == 0) t = t.substr(7);
    else if (t.compare(0, 6, "M  V30") == 0) t = t.substr(6);
    if (!t.empty() && t[t.size()-1] == '-') { out += t.substr(0, t.size()-1); continue; }
    out += t;
    return true;
  }
  return !out.empty();
}

// The value of a V3000 "KEY=value" field, or "" when the atom line has none.
std::string v3000Attr(const std::vector<std::string>& w, size_t from,
                      const std::string& key)
{
  for (size_t i = from; i < w.size(); i++)
    if (w[i].compare(0, key.size(), key) == 0 && w[i].size() > key.size() &&
        w[i][key.size()] == '=')
      return w[i].substr(key.size() + 1);
  return "";
}

std::vector<std::string> words(const std::string& s)
{
  std::vector<std::string> w;
  std::istringstream ss(s);
  std::string t;
  while (ss >> t) w.push_back(t);
  return w;
}

std::string col(const std::string& line, size_t from, size_t len)
{
  if (line.size() <= from) return "";
  return trim(line.substr(from, std::min(len, line.size()-from)));
}

}

// ------------------------------------------------------------------ SDF ---

// A V3000 molfile, which is what a writer must use past 999 atoms: Open Babel
// hands us one whenever it converts a protein-sized file, so this is the
// ordinary case for a receptor, not an exotic one (#1383).
static bool readSdfV3000(std::istream& is, DockMol& mol, std::string& err)
{
  mol.atoms.clear(); mol.bonds.clear();
  mol.formalChargesKnown = true;
  std::map<int,int> byId;            // V3000 indices need not run 1..n
  std::string line, section;
  int na = 0, nb = 0;
  bool sawCounts = false;
  while (v3000Line(is, line)) {
    if (line.compare(0, 5, "BEGIN") == 0) { section = trim(line.substr(5)); continue; }
    if (line.compare(0, 3, "END") == 0) {
      std::string what = trim(line.substr(3));
      if (what == "CTAB" || what.empty()) break;
      section.clear();
      continue;
    }
    if (line == "M  END" || line.compare(0, 4, "$$$$") == 0) break;
    std::vector<std::string> w = words(line);
    if (w.empty()) continue;
    if (w[0] == "COUNTS") {
      if (w.size() >= 3) { na = atoi(w[1].c_str()); nb = atoi(w[2].c_str()); }
      sawCounts = true;
    } else if (section == "ATOM" && w.size() >= 6) {
      DockAtom a;
      byId[atoi(w[0].c_str())] = (int)mol.atoms.size();
      a.z  = DockMol::elementFromSymbol(w[1]);
      a.x  = atof(w[2].c_str());
      a.y  = atof(w[3].c_str());
      a.zc = atof(w[4].c_str());
      std::string chg = v3000Attr(w, 6, "CHG");
      if (!chg.empty()) a.formalCharge = atoi(chg.c_str());
      a.resName = "UNL";
      mol.atoms.push_back(a);
    } else if (section == "BOND" && w.size() >= 4) {
      std::map<int,int>::const_iterator i = byId.find(atoi(w[2].c_str()));
      std::map<int,int>::const_iterator j = byId.find(atoi(w[3].c_str()));
      if (i == byId.end() || j == byId.end()) continue;
      int o = atoi(w[1].c_str());
      // 5 to 8 are query orders ("single or double", "any"); the docking
      // code has no place for those, so they count as a plain single bond.
      if (o < 1 || o > 4) o = 1;
      mol.addBond(i->second, j->second, o);
    }
  }
  if (!sawCounts) { err = "no COUNTS line in the V3000 molfile"; return false; }
  if (mol.atoms.empty()) { err = "no atoms in the V3000 molfile"; return false; }
  if (na && (int)mol.atoms.size() != na) {
    err = "the V3000 molfile says " + std::to_string(na) + " atoms but holds " +
          std::to_string((int)mol.atoms.size());
    return false;
  }
  if (nb && (int)mol.bonds.size() > nb) {
    err = "the V3000 molfile says " + std::to_string(nb) + " bonds but holds more";
    return false;
  }
  mol.perceive(false);
  return true;
}

bool DockReader::readSdf(const std::string& path, DockMol& mol, std::string& err)
{
  std::ifstream is(path.c_str());
  if (!is) { err = "cannot open " + path; return false; }
  std::string l1, l2, l3, counts;
  std::getline(is, l1); std::getline(is, l2); std::getline(is, l3);
  std::getline(is, counts);
  if (counts.size() < 6) { err = "short counts line in " + path; return false; }
  if (counts.find("V3000") != std::string::npos) return readSdfV3000(is, mol, err);
  int na = atoi(counts.substr(0,3).c_str());
  int nb = atoi(counts.substr(3,3).c_str());
  if (na <= 0) { err = "no atoms in " + path; return false; }

  mol.atoms.clear(); mol.bonds.clear();
  mol.formalChargesKnown = true;
  for (int i = 0; i < na; i++) {
    std::string line;
    if (!std::getline(is, line)) { err = "truncated atom block"; return false; }
    if (line.size() < 30) {
      err = "truncated molfile: atom line " + std::to_string(5 + i) + " of " + path +
            " is shorter than 30 characters";
      return false;
    }
    DockAtom a;
    a.x  = atof(line.substr(0,10).c_str());
    a.y  = atof(line.substr(10,10).c_str());
    a.zc = atof(line.substr(20,10).c_str());
    a.z  = DockMol::elementFromSymbol(col(line, 31, 3));
    // The old charge code in columns 37-39: 1 means +3 down to 7 meaning -3.
    int cc = (line.size() >= 39) ? atoi(line.substr(36,3).c_str()) : 0;
    if (cc >= 1 && cc <= 7 && cc != 4) a.formalCharge = 4 - cc;
    a.resName = "UNL";
    mol.atoms.push_back(a);
  }
  for (int i = 0; i < nb; i++) {
    std::string line;
    if (!std::getline(is, line)) { err = "truncated bond block"; return false; }
    if (line.size() < 9) {
      err = "truncated molfile: bond line " + std::to_string(5 + na + i) + " of " + path +
            " is shorter than 9 characters";
      return false;
    }
    int ai = atoi(line.substr(0,3).c_str()) - 1;
    int aj = atoi(line.substr(3,3).c_str()) - 1;
    int o  = atoi(line.substr(6,3).c_str());
    if (ai < 0 || aj < 0 || ai >= na || aj >= na) continue;
    mol.addBond(ai, aj, o);
  }
  // M  CHG overrides the old charge column.
  std::string line;
  while (std::getline(is, line)) {
    if (line.compare(0, 6, "M  CHG") == 0) {
      std::istringstream ss(line.substr(6));
      int cnt; ss >> cnt;
      for (int k = 0; k < cnt; k++) {
        int idx, ch; ss >> idx >> ch;
        if (idx >= 1 && idx <= na) mol.atoms[idx-1].formalCharge = ch;
      }
    }
    if (line.compare(0, 4, "$$$$") == 0) break;
    if (line.compare(0, 6, "M  END") == 0) break;
  }
  mol.perceive(false);
  return true;
}

// ----------------------------------------------------------------- MOL2 ---

namespace {

// Element for a SYBYL type ("C.ar", "Cl", "N.am") or, for the dummy types,
// from the atom name; 0 means the atom is not a real one and is skipped.
int mol2Element(const std::string& type, const std::string& name)
{
  std::string el = type.substr(0, type.find('.'));
  if (el == "LP") return 0;
  if (el == "Du" || el == "Any" || el == "Hal" || el == "Het" || el == "Hev") {
    if (el != "Du") return 0;
    // "Fe", "FE1" -> Fe, "C12", "CD1" -> C: a two-letter reading counts only
    // when it is spelt as a symbol or names a metal, so carbon names stay C.
    if (name.size() >= 2 && isalpha((unsigned char)name[1])) {
      int z = DockMol::elementFromSymbol(name.substr(0, 2));
      if (z && (islower((unsigned char)name[1]) || DockMol::isMetal(z)))
        return z;
    }
    return name.empty() ? 0 :
      DockMol::elementFromSymbol(std::string(1, name[0]));
  }
  return DockMol::elementFromSymbol(el);
}

}

bool DockReader::readMol2(const std::string& path, DockMol& mol,
                          std::string& err)
{
  std::ifstream is(path.c_str());
  if (!is) { err = "cannot open " + path; return false; }
  mol.atoms.clear(); mol.bonds.clear();
  std::map<int,int> byId;
  std::string line, section;
  int nmol = 0;
  while (std::getline(is, line)) {
    std::string t = trim(line);
    if (t.empty() || t[0] == '#') continue;
    if (t.compare(0, 9, "@<TRIPOS>") == 0) {
      section = t.substr(9);
      if (section == "MOLECULE" && ++nmol > 1) break;   // first molecule only
      continue;
    }
    std::istringstream ss(t);
    if (section == "ATOM") {
      int id; std::string name, type; DockAtom a;
      if (!(ss >> id >> name >> a.x >> a.y >> a.zc >> type)) continue;
      a.z = mol2Element(type, name);
      if (a.z == 0) continue;
      a.name = name;
      int subst; std::string sname; double q;
      if (ss >> subst >> sname) {
        a.resSeq = subst; a.resName = sname.substr(0, 3);
        if (ss >> q) a.charge = q;
      }
      byId[id] = (int)mol.atoms.size();
      mol.atoms.push_back(a);
    } else if (section == "BOND") {
      int id, a1, a2; std::string ty;
      if (!(ss >> id >> a1 >> a2 >> ty)) continue;
      std::map<int,int>::const_iterator i1 = byId.find(a1), i2 = byId.find(a2);
      if (i1 == byId.end() || i2 == byId.end()) continue;
      int o = 1;
      if (ty == "2") o = 2;
      else if (ty == "3") o = 3;
      else if (ty == "ar") o = 4;
      else if (ty == "nc") continue;
      mol.addBond(i1->second, i2->second, o);
    }
  }
  if (mol.atoms.empty()) { err = "no atoms in " + path; return false; }
  mol.perceive(false);
  return true;
}

// ---------------------------------------------------------------- PDBQT ---

namespace {

// AutoDock atom type -> element; 0 for the G0-G3 macrocycle dummies.
int pdbqtElement(const std::string& adtype)
{
  std::string t;
  for (size_t i = 0; i < adtype.size(); i++)
    t += (char)toupper((unsigned char)adtype[i]);
  if (t.size() == 2 && t[0] == 'G' && isdigit((unsigned char)t[1])) return 0;
  if (t == "A" || t == "C" || (t.size() == 3 && t.compare(0, 2, "CG") == 0))
    return 6;
  if (t == "NA" || t == "NS") return 7;     // not sodium
  if (t == "OA" || t == "OS") return 8;
  if (t == "SA") return 16;
  if (t == "HD" || t == "HS") return 1;
  return DockMol::elementFromSymbol(t);
}

}

bool DockReader::readPdbqt(const std::string& path, DockMol& mol,
                           std::string& err)
{
  std::ifstream is(path.c_str());
  if (!is) { err = "cannot open " + path; return false; }
  mol.atoms.clear(); mol.bonds.clear();
  std::string line;
  while (std::getline(is, line)) {
    if (line.compare(0, 6, "ENDMDL") == 0) break;     // first model only
    if (line.compare(0, 4, "ATOM") != 0 && line.compare(0, 6, "HETATM") != 0)
      continue;
    if (line.size() < 54) continue;
    DockAtom a;
    a.name    = col(line, 12, 4);
    a.resName = col(line, 17, 3);
    a.chain   = col(line, 21, 1);
    a.resSeq  = atoi(col(line, 22, 4).c_str());
    a.x  = atof(line.substr(30, 8).c_str());
    a.y  = atof(line.substr(38, 8).c_str());
    a.zc = atof(line.substr(46, 8).c_str());
    if (line.size() >= 76) a.charge = atof(col(line, 70, 6).c_str());
    a.adType = col(line, 76, 4);
    a.z = pdbqtElement(a.adType);
    if (a.z == 0) continue;
    mol.atoms.push_back(a);
  }
  if (mol.atoms.empty()) { err = "no atoms in " + path; return false; }
  mol.perceive(true);
  return true;
}

// ------------------------------------------------------------------ PDB ---

bool DockReader::readPdb(const std::string& path, DockMol& mol,
                         PdbRole role, const std::string& hetSelect,
                         std::string& err)
{
  std::ifstream is(path.c_str());
  if (!is) { err = "cannot open " + path; return false; }
  mol.atoms.clear(); mol.bonds.clear();

  // The same list means different things per role, so the role is passed
  // rather than guessed from an empty list (#1363).
  const bool receptor = (role == PdbReceptor);
  std::set<std::string> want;
  { std::string s = hetSelect; size_t p;
    while (!(s = trim(s)).empty()) {
      p = s.find(',');
      want.insert(trim(s.substr(0, p)));
      if (p == std::string::npos) break;
      s = s.substr(p+1);
    } }

  std::string line;
  std::map<int,int> bySerial;
  while (std::getline(is, line)) {
    if (line.compare(0, 6, "ENDMDL") == 0) break;
    bool isAtom = line.compare(0, 4, "ATOM") == 0;
    bool isHet  = line.compare(0, 6, "HETATM") == 0;
    if (!isAtom && !isHet) continue;
    if (line.size() < 54) continue;
    std::string resName = col(line, 17, 3);
    // Waters are dropped unless the caller named them.
    if ((resName == "HOH" || resName == "WAT" || resName == "DOD") &&
        !want.count(resName)) continue;
    if (receptor) {
      if (isHet && !want.count(resName)) continue;   // protein + named extras
    } else {
      if (isAtom) continue;                          // ligand: HETATM only
      if (!want.count(resName)) continue;
    }
    // Keep only the first alternate location.
    std::string alt = col(line, 16, 1);
    if (!alt.empty() && alt != "A") continue;

    DockAtom a;
    a.name    = col(line, 12, 4);
    a.resName = resName;
    a.chain   = col(line, 21, 1);
    a.resSeq  = atoi(col(line, 22, 4).c_str());
    a.x  = atof(line.substr(30, 8).c_str());
    a.y  = atof(line.substr(38, 8).c_str());
    a.zc = atof(line.substr(46, 8).c_str());
    std::string sym = (line.size() >= 78) ? col(line, 76, 2) : "";
    if (sym.empty() || DockMol::elementFromSymbol(sym) == 0) {
      // Fall back to the atom name; a leading digit is a hydrogen counter.
      std::string n = a.name;
      size_t p = n.find_first_not_of("0123456789");
      if (p != std::string::npos) n = n.substr(p);
      sym = n.substr(0, (n.size() > 1 && isalpha(n[1]) && n.size() == 2) ? 2 : 1);
    }
    a.z = DockMol::elementFromSymbol(sym);
    if (a.z == 0) continue;
    bySerial[atoi(col(line, 6, 5).c_str())] = (int)mol.atoms.size();
    mol.atoms.push_back(a);
  }
  if (mol.atoms.empty()) { err = "no atoms selected from " + path; return false; }
  mol.perceive(true);
  return true;
}

// --------------------------------------------------------------- PDBQT ----

bool DockReader::readPdbqtModels(const std::string& path,
                                 std::vector< std::vector<double> >& coords,
                                 std::vector<double>& scores,
                                 std::string& err)
{
  std::ifstream is(path.c_str());
  if (!is) { err = "cannot open " + path; return false; }
  coords.clear(); scores.clear();
  std::vector<double> cur;
  std::string line;
  bool inModel = false;
  while (std::getline(is, line)) {
    if (line.compare(0, 5, "MODEL") == 0) { inModel = true; cur.clear(); continue; }
    if (line.compare(0, 6, "ENDMDL") == 0) {
      if (inModel) coords.push_back(cur);
      inModel = false; continue;
    }
    if (line.compare(0, 6, "REMARK") == 0 &&
        line.find("VINA RESULT") != std::string::npos) {
      std::istringstream ss(line.substr(line.find("RESULT:") + 7));
      double v; ss >> v; scores.push_back(v);
      continue;
    }
    if ((line.compare(0, 4, "ATOM") == 0 || line.compare(0, 6, "HETATM") == 0)
        && line.size() >= 54) {
      cur.push_back(atof(line.substr(30, 8).c_str()));
      cur.push_back(atof(line.substr(38, 8).c_str()));
      cur.push_back(atof(line.substr(46, 8).c_str()));
    }
  }
  if (coords.empty()) { err = "no MODEL records in " + path; return false; }
  return true;
}

// -------------------------------------------------------- protonation ----

namespace {

/**
 * Polar hydrogens of the standard residues at pH 7: Asp and Glu are
 * deprotonated, Lys and Arg are protonated, His is the neutral N-epsilon
 * tautomer, Cys stays as the thiol.  Per-residue edits go through the same
 * table, so changing a state is a data change, not a code change.
 */
struct PolarH { const char* res; const char* atom; int n; bool sp2; };

const PolarH POLAR_H[] = {
  {"*",   "N",   1, true },   // backbone amide, except proline and the N terminus
  {"SER", "OG",  1, false},
  {"THR", "OG1", 1, false},
  {"TYR", "OH",  1, false},
  {"CYS", "SG",  1, false},
  {"LYS", "NZ",  3, false},
  {"ARG", "NE",  1, true },
  {"ARG", "NH1", 2, true },
  {"ARG", "NH2", 2, true },
  {"ASN", "ND2", 2, true },
  {"GLN", "NE2", 2, true },
  {"HIS", "NE2", 1, true },
  {"HIE", "NE2", 1, true },
  {"HID", "ND1", 1, true },
  {"HIP", "ND1", 1, true },
  {"HIP", "NE2", 1, true },
  {"TRP", "NE1", 1, true }
};
const int NPOLAR = (int)(sizeof(POLAR_H)/sizeof(PolarH));

/** Formal charges of the standard residues at pH 7. */
struct ResCharge { const char* res; const char* atom; int q; };
const ResCharge RES_CHARGE[] = {
  {"LYS", "NZ",  +1}, {"ARG", "NH1", +1}, {"HIP", "ND1", +1},
  {"ASP", "OD2", -1}, {"GLU", "OE2", -1}
};
/** Nitrogens a residue only ever donates from: ammonium and guanidinium. */
const ResCharge RES_DONOR[] = {
  {"LYS", "NZ", 1}, {"ARG", "NE", 1}, {"ARG", "NH1", 1}, {"ARG", "NH2", 1}
};
const int NRESD = (int)(sizeof(RES_DONOR)/sizeof(ResCharge));
const int NRESQ = (int)(sizeof(RES_CHARGE)/sizeof(ResCharge));

void norm(double v[3])
{
  double n = sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);
  if (n > 1e-9) { v[0]/=n; v[1]/=n; v[2]/=n; }
}

void cross(const double a[3], const double b[3], double o[3])
{
  o[0] = a[1]*b[2]-a[2]*b[1];
  o[1] = a[2]*b[0]-a[0]*b[2];
  o[2] = a[0]*b[1]-a[1]*b[0];
}

double bondLen(int z) { return (z == 8) ? 0.96 : (z == 16 ? 1.34 : 1.01); }

}

static int addPolarH(DockMol& mol, bool byTemplate);

int DockProtonator::addPolarHydrogens(DockMol& mol)
{ return addPolarH(mol, true); }

int DockProtonator::completePolarHydrogens(DockMol& mol)
{ return addPolarH(mol, false); }

// One table, lowest valence first: normalValence is the first entry (what hydrogen
// placement needs), allowedValences the whole list (hypervalent S and P, for charges).
static std::vector<int> valenceTable(int z)
{
  switch (z) {
    case 1: case 9: case 17: case 35: case 53: return {1};
    case 8: return {2};
    case 16: return {2, 4, 6};
    case 15: return {3, 5};
    case 7: return {3};
    case 6: return {4};
    default: return {};
  }
}

std::vector<int> DockProtonator::allowedValences(int z)
{ return valenceTable(z); }

int DockProtonator::normalValence(int z)
{
  const std::vector<int> v = valenceTable(z);
  return v.empty() ? 0 : v[0];
}

static int addPolarH(DockMol& mol, bool byTemplate)
{
  int n0 = mol.numAtoms();
  if (byTemplate)
    for (int i = 0; i < n0; i++)
      for (int r = 0; r < NRESQ; r++)
        if (mol.atoms[i].resName == RES_CHARGE[r].res &&
            mol.atoms[i].name == RES_CHARGE[r].atom)
          mol.atoms[i].formalCharge = RES_CHARGE[r].q;
  if (byTemplate)
    for (int i = 0; i < n0; i++)
      for (int r = 0; r < NRESD; r++)
        if (mol.atoms[i].resName == RES_DONOR[r].res &&
            mol.atoms[i].name == RES_DONOR[r].atom)
          mol.atoms[i].donorOnly = true;
  std::vector<DockAtom> add;
  std::vector< std::pair<int,int> > addBonds;   // (heavy, index into add)

  for (int i = 0; i < n0; i++) {
    const DockAtom& a = mol.atoms[i];
    if (a.z != 7 && a.z != 8 && a.z != 16) continue;
    // Already has a hydrogen in the file: trust the file.
    bool hasH = false;
    const std::vector<int>& nb = mol.neighbors(i);
    for (size_t k = 0; k < nb.size(); k++) if (mol.atoms[nb[k]].z == 1) hasH = true;
    if (hasH) continue;

    int need = 0; bool sp2 = true;
    if (!byTemplate) {
      const int want = DockProtonator::normalValence(a.z);
      need = want - mol.valence(i) + a.formalCharge;
      // An aromatic ring atom's missing bond order is the ring's, not a
      // hydrogen's: only a five-ring N-H is a real donor here.
      if (a.aromatic && mol.connections(i) >= 2) {
        bool fiveRing = false;
        for (size_t r = 0; r < mol.rings().size(); r++)
          if (mol.rings()[r].size() == 5)
            for (size_t m = 0; m < mol.rings()[r].size(); m++)
              if (mol.rings()[r][m] == i) fiveRing = true;
        if (!(fiveRing && a.z == 7 && mol.connections(i) == 2)) need = 0;
      }
      sp2 = (a.hybrid == DOCK_HYB_SP2);
      if (need > 0) {
        std::vector<int> hv0 = mol.heavyNeighbors(i);
        if ((int)hv0.size() + need > 4) need = 4 - (int)hv0.size();
      }
    }
    for (int r = 0; byTemplate && r < NPOLAR; r++) {
      if (a.name != POLAR_H[r].atom) continue;
      if (std::string(POLAR_H[r].res) != "*" && a.resName != POLAR_H[r].res) continue;
      need = POLAR_H[r].n; sp2 = POLAR_H[r].sp2;
    }
    if (byTemplate && a.name == "N" && a.resName == "PRO") need = 0;
    if (need == 0) continue;

    std::vector<int> hv = mol.heavyNeighbors(i);
    if (hv.empty()) continue;
    if ((int)hv.size() + need > 4) need = 4 - (int)hv.size();
    if (need <= 0) continue;
    double L = bondLen(a.z);

    double u[3][3];
    for (size_t k = 0; k < hv.size() && k < 3; k++) {
      u[k][0] = mol.atoms[hv[k]].x  - a.x;
      u[k][1] = mol.atoms[hv[k]].y  - a.y;
      u[k][2] = mol.atoms[hv[k]].zc - a.zc;
      norm(u[k]);
    }

    std::vector< std::vector<double> > dirs;
    if (hv.size() >= 2) {
      // Two heavy neighbours: the hydrogen bisects them on the far side.
      double d[3] = {-(u[0][0]+u[1][0]), -(u[0][1]+u[1][1]), -(u[0][2]+u[1][2])};
      norm(d);
      dirs.push_back(std::vector<double>(d, d+3));
    } else {
      // One heavy neighbour: build a local frame from a second-shell atom so
      // the hydrogen is staggered rather than eclipsing.
      double ref[3] = {0.0, 0.0, 1.0};
      std::vector<int> hv2 = mol.heavyNeighbors(hv[0]);
      for (size_t k = 0; k < hv2.size(); k++) {
        if (hv2[k] == i) continue;
        ref[0] = mol.atoms[hv2[k]].x  - mol.atoms[hv[0]].x;
        ref[1] = mol.atoms[hv2[k]].y  - mol.atoms[hv[0]].y;
        ref[2] = mol.atoms[hv2[k]].zc - mol.atoms[hv[0]].zc;
        break;
      }
      double perp[3], tmp[3];
      cross(u[0], ref, tmp); norm(tmp);
      if (fabs(tmp[0])+fabs(tmp[1])+fabs(tmp[2]) < 1e-6) { tmp[0]=1; tmp[1]=0; tmp[2]=0; }
      cross(tmp, u[0], perp); norm(perp);
      double theta = sp2 ? (120.0*M_PI/180.0) : (109.5*M_PI/180.0);
      for (int h = 0; h < need; h++) {
        double phi = (need == 1) ? (sp2 ? M_PI : M_PI)
                                 : (2.0*M_PI*h/need + (sp2 ? 0.0 : M_PI));
        double ax[3];
        cross(u[0], perp, ax); norm(ax);
        double d[3];
        for (int c = 0; c < 3; c++)
          d[c] = -cos(theta)*u[0][c]
                 + sin(theta)*(cos(phi)*perp[c] + sin(phi)*ax[c]);
        norm(d);
        dirs.push_back(std::vector<double>(d, d+3));
      }
    }

    for (size_t k = 0; k < dirs.size() && (int)k < need; k++) {
      DockAtom h;
      h.z = 1;
      h.x  = a.x  + L*dirs[k][0];
      h.y  = a.y  + L*dirs[k][1];
      h.zc = a.zc + L*dirs[k][2];
      h.resName = a.resName; h.chain = a.chain; h.resSeq = a.resSeq;
      h.name = "H" + a.name.substr(a.name.size() > 1 ? 1 : 0);
      if (h.name.size() > 4) h.name = h.name.substr(0, 4);
      addBonds.push_back(std::make_pair(i, (int)add.size()));
      add.push_back(h);
    }
  }

  for (size_t k = 0; k < add.size(); k++) mol.atoms.push_back(add[k]);
  for (size_t k = 0; k < addBonds.size(); k++)
    mol.addBond(addBonds[k].first, n0 + addBonds[k].second, 1);
  return (int)add.size();
}

// ----------------------------------------------------------------- frag ---

bool DockReader::readFrag(const std::string& path, DockMol& mol,
                          std::string& err)
{
  std::ifstream is(path.c_str());
  if (!is) { err = "cannot open " + path; return false; }
  mol.atoms.clear(); mol.bonds.clear();
  int natoms = 0, nbonds = 0;
  bool haveBonds = false;
  std::string line;
  while (std::getline(is, line)) {
    std::string t = trim(line);
    if (t.compare(0, 10, "num_atoms:") == 0) natoms = atoi(t.substr(10).c_str());
    else if (t.compare(0, 10, "num_bonds:") == 0) nbonds = atoi(t.substr(10).c_str());
    else if (t.compare(0, 10, "atom_list:") == 0) {
      for (int i = 0; i < natoms && std::getline(is, line); i++) {
        std::istringstream ss(line);
        std::string sym; DockAtom a;
        ss >> sym >> a.x >> a.y >> a.zc;
        a.z = DockMol::elementFromSymbol(sym);
        a.resName = "UNL";
        mol.atoms.push_back(a);
      }
    }
    else if (t.compare(0, 10, "bond_list:") == 0) {
      for (int i = 0; i < nbonds && std::getline(is, line); i++) {
        std::istringstream ss(line);
        int ai, aj; double o = 1.0;
        ss >> ai >> aj >> o;
        if (ai < 1 || aj < 1 || ai > (int)mol.atoms.size() ||
            aj > (int)mol.atoms.size()) continue;
        int order = (int)(o + 0.5);
        if (o > 1.4 && o < 1.6) order = 4;        // ECCE's aromatic order 1.5
        if (order < 1) order = 1;
        mol.addBond(ai-1, aj-1, order);
      }
      haveBonds = true;
    }
  }
  if (mol.atoms.empty()) { err = "no atoms in " + path; return false; }
  mol.perceive(!haveBonds);
  return true;
}
