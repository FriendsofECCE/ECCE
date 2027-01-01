#include <iostream>
using std::ios;
using std::cout;
using std::endl;

#include <stdio.h>
#include <string.h>

#include <array>
#include <cmath>
#include <unordered_map>
#include <vector>

#include "util/STLUtil.H"

#include "tdat/FragmentSummary.H"
#include "tdat/TAtm.H"
#include "tdat/Fragment.H"
#include "tdat/LigandSelect.H"

/**
 * Initialize all values to something harmless
 */
FragmentSummary::FragmentSummary()
{
  init();
}

FragmentSummary::~FragmentSummary()
{
}

void FragmentSummary::init()
{
  p_xmin = 0.0;
  p_xmax = 0.0;
  p_ymin = 0.0;
  p_ymax = 0.0;
  p_zmin = 0.0;
  p_zmax = 0.0;
  p_natom = 0;
  p_iatm1 = -1;
  p_iatm2 = -1;
  p_iatm3 = -1;
  p_iparent1 = -1;
  p_iparent2 = -1;
  p_iparent3 = -1;
  p_atnam1 = "";
  p_atnam2 = "";
  p_atnam3 = "";

  // The following are not part of the streams and so don't need to 
  // be in update() either.
  p_selectedModel = 1;
  p_altLocation = "";
  p_chain = "";
  p_name = "";
  p_periodic = false;
}

void FragmentSummary::update(Fragment *frag, vector<int> selection)
{
  init();
  double dims[6];
  frag->getBoxDimensions(dims);
  p_xmin = dims[0];
  p_xmax = dims[1];
  p_ymin = dims[2];
  p_ymax = dims[3];
  p_zmin = dims[4];
  p_zmax = dims[5];

  p_natom = selection.size();

  p_iatm1 = -1;
  p_iparent1 = -1;
  p_atnam1 = "";
  p_iatm2 = -1;
  p_iparent2 = -1;
  p_atnam2 = "";
  p_iatm3 = -1;
  p_iparent3 = -1;
  p_atnam3 = "";

  // Assign atoms 1,2, and 3 if 3 or less atoms are selected.
  if (p_natom > 0 && p_natom <= 3) {
    int idx = selection[0];
    TAtm *atm = frag->atomRef(idx);
    p_iatm1 = idx;
    p_atnam1 = atm->atomName();
    if (frag->numResidues() > 0) {
      p_iparent1 = atm->residueNumber();
    }
  }
  if (p_natom > 1 && p_natom <= 3) {
    int idx = selection[1];
    TAtm *atm = frag->atomRef(idx);
    p_iatm2 = idx;
    p_atnam2 = atm->atomName();
    if (frag->numResidues() > 0) {
      p_iparent2 = atm->residueNumber();
    }
  }
  if (p_natom == 3) {
    int idx = selection[2];
    TAtm *atm = frag->atomRef(idx);
    p_iatm3 = idx;
    p_atnam3 = atm->atomName();
    if (frag->numResidues() > 0) {
      p_iparent3 = atm->residueNumber();
    }
  }

  // Assign atoms 1 and 2 to the smallest and largest index of the
  // atoms selected if selection is 4 or more. Start by finding the
  // largest and smallest indices in selection
  int imin, imax;
  if (p_natom > 3) {
    imin = selection[0];
    imax = imin;
    for (int i=1; i<p_natom; i++) {
      if (selection[i] < imin)
        imin = selection[i];
      if (selection[i] > imax)
        imax = selection[i];
    }
    int idx = imin;
    TAtm *atm = frag->atomRef(idx);
    p_iatm1 = idx;
    p_atnam1 = atm->atomName();
    if (frag->numResidues() > 0) {
      p_iparent1 = atm->residueNumber();
    }

    // Get last selected atom
    idx = imax;
    atm = frag->atomRef(idx);
    p_iatm2 = idx;
    p_atnam2 = atm->atomName();
    if (frag->numResidues() > 0) {
      p_iparent2 = atm->residueNumber();
    }
  }
}

/**
 * Accessors
 */
void FragmentSummary::getDimensions(double *dimensions) const
{
  dimensions[0] = p_xmin;
  dimensions[1] = p_xmax;
  dimensions[2] = p_ymin;
  dimensions[3] = p_ymax;
  dimensions[4] = p_zmin;
  dimensions[5] = p_zmax;
}

int FragmentSummary::getNumSelected() const
{
  return p_natom;
}

int FragmentSummary::getAtom(int idx) const
{
  if (idx == 0) {
    return p_iatm1;
  } else if (idx == 1) {
    return p_iatm2;
  } else {
    return p_iatm3;
  }
}

int FragmentSummary::getParent(int idx) const
{
  if (idx == 0) {
    return p_iparent1;
  } else if (idx == 1) {
    return p_iparent2;
  } else {
    return p_iparent3;
  }
}

string FragmentSummary::getAtomName(int idx) const
{
  if (idx == 0) {
    return p_atnam1;
  } else if (idx == 1) {
    return p_atnam2;
  } else {
    return p_atnam3;
  }
}

string FragmentSummary::getAtomString(int idx) const
{
  string ret, tmpStr;
  int ires;
  char buf[120];
  if (idx == 0) {
    tmpStr = p_atnam1;
    ires = p_iparent1;
  } else if (idx == 1) {
    tmpStr = p_atnam2;
    ires = p_iparent2;
  } else {
    tmpStr = p_atnam3;
    ires = p_iparent3;
  }
  if (tmpStr[0] == ' ') tmpStr[0] = '_';
  sprintf(buf,"%d:%s",ires,tmpStr.c_str());
  ret = buf;
  return ret;
}

int FragmentSummary::getSelectedModel() const
{
   return p_selectedModel;
}
string FragmentSummary::getAltLocation() const
{
   return p_altLocation;
}
string FragmentSummary::getChain() const
{
   return p_chain;
}
string FragmentSummary::getName() const
{
   return p_name;
}
bool FragmentSummary::bondedAcrossCell() const
{
   return p_acrossCell;
}


namespace {

/**
 * Follows the bonds from atom to atom and counts the cell walls passed: an
 * atom reached twice with different counts belongs to an endless molecule.
 * Every pair closer than 2.45 A counts as a bond.  A close contact taken for
 * one does no harm, as a chain of them would have to run round the whole cell.
 */
bool endlessMolecule(const std::vector<std::array<double, 3> >& xyz,
                     const double cell[6])
{
  const double BOND = 2.45, RAD = acos(-1.0) / 180.0;
  const double a = cell[0], b = cell[1], c = cell[2];
  const double ca = cos(cell[3] * RAD), cb = cos(cell[4] * RAD),
               cg = cos(cell[5] * RAD), sg = sin(cell[5] * RAD);
  if (a < 2 || b < 2 || c < 2 || fabs(sg) < 1e-3) return false;
  const double cy = c * (ca - cb * cg) / sg;
  const double cz2 = c * c * (1 - cb * cb) - cy * cy;
  if (cz2 <= 1) return false;
  const double cz = sqrt(cz2), bx = b * cg, by = b * sg, cx = c * cb;
  // Distances between opposite faces.
  const double volume = a * by * cz;
  const double height[3] = {volume / (b * c * fabs(sin(cell[3] * RAD))),
                            volume / (a * c * fabs(sin(cell[4] * RAD))), cz};
  // A small unit cell is one bin wide: its neighbour bins are then its own
  // images, so an atom also meets copies of itself and of one atom twice.
  int n[3], reach[3];
  for (int k = 0; k < 3; k++) {
    if (height[k] < 1) return false;
    n[k] = std::max(1, std::min(1000, (int)(height[k] / BOND)));
    reach[k] = (int)ceil(BOND * n[k] / height[k]);
  }

  const size_t count = xyz.size();
  std::vector<std::array<double, 3> > frac(count);
  std::unordered_map<long, std::vector<size_t> > bins;
  auto binOf = [&](size_t i, int *q) {
    for (int k = 0; k < 3; k++)
      q[k] = std::min(n[k] - 1, (int)(frac[i][k] * n[k]));
  };
  auto key = [&](int i, int j, int k) {
    return ((long)i * n[1] + j) * n[2] + k;
  };
  for (size_t i = 0; i < count; i++) {
    const double w = xyz[i][2] / cz, v = (xyz[i][1] - w * cy) / by;
    frac[i] = {(xyz[i][0] - v * bx - w * cx) / a, v, w};
    for (int k = 0; k < 3; k++) frac[i][k] -= floor(frac[i][k]);
    int q[3];
    binOf(i, q);
    bins[key(q[0], q[1], q[2])].push_back(i);
  }

  std::vector<std::array<int, 3> > image(count);
  std::vector<char> seen(count, 0);
  std::vector<size_t> stack;
  for (size_t start = 0; start < count; start++) {
    if (seen[start]) continue;
    seen[start] = 1;
    image[start] = {0, 0, 0};
    stack.push_back(start);
    while (!stack.empty()) {
      const size_t i = stack.back();
      stack.pop_back();
      int q[3];
      binOf(i, q);
      int m[3];
      for (m[0] = q[0] - reach[0]; m[0] <= q[0] + reach[0]; m[0]++)
      for (m[1] = q[1] - reach[1]; m[1] <= q[1] + reach[1]; m[1]++)
      for (m[2] = q[2] - reach[2]; m[2] <= q[2] + reach[2]; m[2]++) {
        int walls[3], in[3];
        for (int k = 0; k < 3; k++) {
          walls[k] = (int)floor((double)m[k] / n[k]);
          in[k] = m[k] - walls[k] * n[k];
        }
        const auto bin = bins.find(key(in[0], in[1], in[2]));
        if (bin == bins.end()) continue;
        for (size_t j : bin->second) {
          std::array<int, 3> at;
          double d[3];
          for (int k = 0; k < 3; k++) {
            d[k] = frac[j][k] + walls[k] - frac[i][k];
            at[k] = image[i][k] + walls[k];
          }
          const double x = d[0] * a + d[1] * bx + d[2] * cx,
                       y = d[1] * by + d[2] * cy, z = d[2] * cz;
          if (x * x + y * y + z * z > BOND * BOND) continue;
          if (!seen[j]) {
            seen[j] = 1;
            image[j] = at;
            stack.push_back(j);
          } else if (image[j] != at) {
            return true;
          }
        }
      }
    }
  }
  return false;
}

/** An atom record's columns [from, from + len) without blanks and digits. */
string letters(const char *line, size_t from, size_t len)
{
  string out;
  for (size_t i = from; i < from + len && i < strlen(line); i++)
    if (isalpha((unsigned char)line[i])) out += toupper((unsigned char)line[i]);
  return out;
}

string residueName(const char *line)
{
  string out = strlen(line) > 17 ? string(line + 17).substr(0, 4) : "";
  STLUtil::stripLeadingAndTrailingWhiteSpace(out);
  return out;
}

/** The element's column, or the atom's name in files that leave it out. */
string elementOf(const char *line)
{
  const string element = letters(line, 76, 2);
  return element.empty() ? letters(line, 12, 4) : element;
}

bool isCarbon(const char *line)
{
  const string element = elementOf(line);
  return element[0] == 'C' && element != "CL" && element != "CS";
}

enum BondKind { NO_BONDS, ALKALI, BONDS };

/**
 * What an atom may add to an endless molecule.  Hydrogen, deuterium and the
 * water models' extra sites would join molecules by their hydrogen bonds.
 */
BondKind bondKind(const char *line)
{
  const string name = letters(line, 12, 4);
  const string element = elementOf(line);
  if (element[0] == 'H' || element == "D" || element == "X") return NO_BONDS;
  if (name == "DW" || name == "MW" || name == "LP" || name == "EP" ||
      name == "EPW") return NO_BONDS;
  // Without an element, D and a position is deuterium (DW1, DA, D2).
  if (letters(line, 76, 2).empty() && name[0] == 'D' && name != "DY")
    return NO_BONDS;
  // A GROMACS file's lithium in a mineral arrives with the element L.
  if (element == "L" && name.compare(0, 2, "LI") == 0) return ALKALI;
  if (element == "LI" || element == "NA" || element == "K" ||
      element == "RB" || element == "CS") return ALKALI;
  return BONDS;
}

}  // namespace


bool FragmentSummary::isPeriodic() const
{
   return p_periodic;
}

/**
 * Modifiers
 */
void FragmentSummary::setDimensions(double *dimensions)
{
  p_xmin = dimensions[0];
  p_xmax = dimensions[1];
  p_ymin = dimensions[2];
  p_ymax = dimensions[3];
  p_zmin = dimensions[4];
  p_zmax = dimensions[5];
}

void FragmentSummary::setNumSelected(int num)
{
  p_natom = num;
}

void FragmentSummary::setAtom(int iatm, int idx)
{
  if (idx == 0) {
    p_iatm1 = iatm;
  } else if (idx == 1) {
    p_iatm2 = iatm;
  } else {
    p_iatm3 = iatm;
  }
}

void FragmentSummary::setParent(int ires, int idx)
{
  if (idx == 0) {
    p_iparent1 = ires;
  } else if (idx == 1) {
    p_iparent2 = ires;
  } else {
    p_iparent3 = ires;
  }
}

void FragmentSummary::setAtomName(string name, int idx)
{
  if (idx == 0) {
    p_atnam1 = name;
  } else if (idx == 1) {
    p_atnam2 = name;
  } else {
    p_atnam3 = name;
  }
}

void FragmentSummary::setSelectedModel(int model)
{
   p_selectedModel = model;
}
void FragmentSummary::setAltLocation(const string& loc)
{
   p_altLocation = loc;
}
void FragmentSummary::setChain(const string& chain)
{
   p_chain = chain;
}
void FragmentSummary::setName(const string& name)
{
   p_name = name;
}


/**
 * Do a quick scan of a PDB file to initialize FragmentSummary
 */
bool FragmentSummary::scanPDB(istream& infile)
{
  bool ret = true;
  char* cptr;
  char buf[81] = "";
  char record[7];
  char d8[9];
  double x,y,z;
  bool notFirst = false;
  p_xmin = 0.0;
  p_xmax = 0.0;
  p_ymin = 0.0;
  p_ymax = 0.0;
  p_zmin = 0.0;
  p_zmax = 0.0;

  record[6] = '\0';
  d8[8] = '\0';

  infile.seekg(0, ios::beg);
  infile.clear();
  if (!infile.good() || infile.eof()) return false;
 
  double cell[6] = {0, 0, 0, 90, 90, 90};
  std::vector<std::array<double, 3> > heavy, alkali;
  bool firstModel = true, liquid = false;
  char altLocation = ' ';
  p_acrossCell = false;

  // All fields read are in the first 80 columns; short lines are padded.
  string line;
  while (std::getline(infile, line)) {
    strncpy(buf, line.c_str(), sizeof(buf)-1);
    cptr = buf;
    strncpy(record,cptr,6);
    cptr += 6;

    // Models and alternate locations lie on top of each other.
    if (strncmp(record,"ENDMDL",6) == 0) firstModel = false;

    if (strncmp(record,"CRYST1",6) == 0 && atof(cptr) > 1.0) {
      p_periodic = true;
      sscanf(cptr, "%9lf%9lf%9lf%7lf%7lf%7lf", &cell[0], &cell[1], &cell[2],
             &cell[3], &cell[4], &cell[5]);
    }

// Check to see if first six characters correspond to any of the records
// currently being supported (ATOM, HETATM)

    if (strncmp(record,"ATOM  ",6) == 0 ||
        strncmp(record,"HETATM",6) == 0) {

      /*  cptr += 6;
        cptr += 4;
        cptr += 1;
        cptr += 4;
        cptr += 1;
        cptr += 4;
        cptr += 4; */
        cptr += 24;
        strncpy(d8,cptr,8);
        x = atof(d8);
        cptr += 8;
        strncpy(d8,cptr,8);
        y = atof(d8);
        cptr += 8;
        strncpy(d8,cptr,8);
        z = atof(d8);
        cptr += 8;
        if (firstModel) {
          const char alt = strlen(buf) > 16 ? buf[16] : ' ';
          // Capitals only: mineral files run names like Fet2 into this column.
          const bool marked = isupper((unsigned char)alt);
          if (marked && altLocation == ' ') altLocation = alt;
          const bool other = marked && alt != altLocation;
          if (LigandSelect::isWaterName(residueName(buf))) {
            liquid = true;
          } else if (!other) {
            const BondKind kind = bondKind(buf);
            if (kind == BONDS) heavy.push_back({x, y, z});
            if (kind == ALKALI) alkali.push_back({x, y, z});
            if (isCarbon(buf)) liquid = true;
          }
        }
        if (notFirst) {
          if (x < p_xmin) p_xmin = x;
          if (x > p_xmax) p_xmax = x;
          if (y < p_ymin) p_ymin = y;
          if (y > p_ymax) p_ymax = y;
          if (z < p_zmin) p_zmin = z;
          if (z > p_zmax) p_zmax = z;
        } else {
          notFirst = true;
          p_xmax = x;
          p_xmin = x;
          p_ymax = y;
          p_ymin = y;
          p_zmax = z;
          p_zmin = z;
        }
    }
  }
  // Li+ or Na+ in a brine or a polymer electrolyte links molecules that are
  // not bonded; in a salt or an oxide it belongs to the crystal.
  if (!liquid) heavy.insert(heavy.end(), alkali.begin(), alkali.end());
  if (p_periodic) p_acrossCell = endlessMolecule(heavy, cell);

  return ret;
}

/**
 * Overwrite streaming operators to import and export internal FragmentSummary
 * state
 */
ostream& operator<<(ostream& os, const FragmentSummary& summary)
{
  double dimensions[6];
  summary.getDimensions(dimensions);
  int natom = summary.getNumSelected();
  os <<dimensions[0]<<" "<<dimensions[1]<<" ";
  os <<dimensions[2]<<" "<<dimensions[3]<<" ";
  os <<dimensions[4]<<" "<<dimensions[5]<<" ";
  os <<natom;
  /**
   * Add underscores around atom name to protect against blank names
   * and replace remaining blanks with underscores
   */
  if (natom > 0) {
    string atom = summary.getAtomName(0);
    for (int i=0; i<atom.size(); i++) {
      if (atom[i] == ' ') atom[i] = '_';
    }
    os <<" "<<summary.getAtom(0)<<" "<<summary.getParent(0)
       <<" _"<<atom<<"_";
  }
  if (natom > 1) {
    string atom = summary.getAtomName(1);
    for (int i=0; i<atom.size(); i++) {
      if (atom[i] == ' ') atom[i] = '_';
    }
    os <<" "<<summary.getAtom(1)<<" "<<summary.getParent(1)
       <<" _"<<atom<<"_";
  }
  if (natom == 3) {
    string atom = summary.getAtomName(2);
    for (int i=0; i<atom.size(); i++) {
      if (atom[i] == ' ') atom[i] = '_';
    }
    os <<" "<<summary.getAtom(2)<<" "<<summary.getParent(2)
       <<" _"<<atom<<"_";
  }
  os <<endl;
  return os;
}

istream& operator>>(istream& is, FragmentSummary& summary)
{
  double dimensions[6];
  int natom;
  is >> dimensions[0] >> dimensions[1];
  is >> dimensions[2] >> dimensions[3];
  is >> dimensions[4] >> dimensions[5];
  is >> natom;
  summary.setDimensions(dimensions);
  summary.setNumSelected(natom);
  if (natom > 0) {
    int idx, iparent;
    string name;
    is >> idx >> iparent >> name;
    /**
     * Remove underscores from end either end of name
     */
    string newName;
    if (name.size() > 2) {
      newName = name.substr(1,name.size()-2);
    } else {
      newName = "";
    }
    summary.setAtom(idx,0);
    summary.setParent(iparent,0);
    /**
     * Replace remaining underscores with blanks
     */
    for (int i=0; i<newName.size(); i++) {
      if (newName[i] == '_') newName[i] = ' ';
    }
    summary.setAtomName(newName,0);
  }
  if (natom > 1) {
    int idx, iparent;
    string name;
    is >> idx >> iparent >> name;
    /**
     * Remove underscores from end either end of name
     */
    string newName;
    if (name.size() > 2) {
      newName = name.substr(1,name.size()-2);
    } else {
      newName = "";
    }
    summary.setAtom(idx,1);
    summary.setParent(iparent,1);
    /**
     * Replace remaining underscores with blanks
     */
    for (int i=0; i<newName.size(); i++) {
      if (newName[i] == '_') newName[i] = ' ';
    }
    summary.setAtomName(newName,1);
  }
  if (natom == 3) {
    int idx, iparent;
    string name;
    is >> idx >> iparent >> name;
    /**
     * Remove underscores from end either end of name
     */
    string newName;
    if (name.size() > 2) {
      newName = name.substr(1,name.size()-2);
    } else {
      newName = "";
    }
    summary.setAtom(idx,2);
    summary.setParent(iparent,2);
    /**
     * Replace remaining underscores with blanks
     */
    for (int i=0; i<newName.size(); i++) {
      if (newName[i] == '_') newName[i] = ' ';
    }
    summary.setAtomName(newName,2);
  }
  is.clear(ios::badbit|is.rdstate());             // clear read error, if any
  return is;
}
