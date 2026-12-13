#include "tdat/DockSetup.H"
#include "tdat/Fragment.H"
#include "tdat/LigandSelect.H"
#include "tdat/Residue.H"
#include "tdat/TAtm.H"
#include "dock/ResidueContacts.H"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <memory>
#include <set>
#include <vector>

namespace DockSetup {

static std::string trimmed(std::string s)
{
  while (!s.empty() && s.back() == ' ') s.pop_back();
  while (!s.empty() && s.front() == ' ') s.erase(s.begin());
  return s;
}

bool looksLikeProtein(const Fragment& f)
{
  static const char *const aa[] = {"ALA","ARG","ASN","ASP","CYS","GLN","GLU","GLY","HIS","ILE",
                                   "LEU","LYS","MET","PHE","PRO","SER","THR","TRP","TYR","VAL"};
  std::set<const Residue*> seen;
  int n = 0;
  for (int i = 0; i < f.numAtoms(); i++) {
    const Residue *r = f.atomRef(i)->getResidue();
    if (!r || !seen.insert(r).second) continue;
    const std::string nm = trimmed(r->name());
    for (const char *a : aa) if (nm == a) { n++; break; }
  }
  return n >= 20;
}

static std::string grouped(int n)
{
  std::string s = std::to_string(n);
  for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert(i, ",");
  return s;
}

std::string receptorFacts(const Fragment& f)
{
  std::set<char> chains;
  for (int i = 0; i < f.numAtoms(); i++)
    if (const Residue *r = f.atomRef(i)->getResidue())
      if (r->chain() != ' ' && r->chain() != 0) chains.insert(r->chain());
  std::string s = grouped(f.numAtoms()) + " atoms";
  if (!chains.empty())
    s += ", " + std::to_string(chains.size()) + (chains.size() == 1 ? " chain" : " chains");
  return s;
}

bool ligandNetCharge(const Fragment& f, int& net, std::string& why)
{
  const int n = f.numAtoms();
  std::vector<int> el, all, formal;
  for (int i = 0; i < n; i++) { el.push_back(f.atomRef(i)->atomicNumber()); all.push_back(i); }
  std::vector<ResidueContacts::LigandBond> bonds;
  std::unique_ptr<IBondList> bl(f.bondIndices());
  for (size_t b = 0; bl && b < bl->mnumBonds; b++) {
    ResidueContacts::LigandBond lb;
    lb.i = bl->matomIndices[2*b]; lb.j = bl->matomIndices[2*b+1]; lb.order = bl->mbondOrders[b];
    bonds.push_back(lb);
  }
  if (!ResidueContacts::ligandFormalCharges(el, all, bonds, formal, why)) return false;
  net = 0;
  for (int q : formal) net += q;
  return true;
}

std::string summaryLine(const std::string& rn, const Fragment* rec,
                        const std::string& ln, const Fragment* lig)
{
  std::string s = "Receptor ";
  s += rec ? rn + " (" + receptorFacts(*rec) + ")" : "none chosen";
  s += " - Ligand ";
  if (!lig) return s + "none chosen";
  s += ln + " (" + grouped(lig->numAtoms()) + " atoms, ";
  int net = 0;
  std::string why;
  if (ligandNetCharge(*lig, net, why)) s += "net charge " + std::to_string(net) + ")";
  else s += "net charge cannot be decided: " + why + ")";
  return s;
}

//  One list of water names for the whole tree: a second copy here went out of
//  step with LigandSelect's and let T3P waters pass unseen.
static bool isWaterName(const std::string& name)
{
  std::string nm = trimmed(name);
  for (char& c : nm) c = toupper((unsigned char)c);
  return LigandSelect::isWaterName(nm);
}

static int waterResidues(const Fragment& f, const std::set<int>& skip)
{
  std::set<const Residue*> seen;
  int n = 0;
  for (int i = 0; i < f.numAtoms(); i++) {
    if (skip.count(i)) continue;
    const Residue *r = f.atomRef(i)->getResidue();
    if (!r || !seen.insert(r).second) continue;
    if (isWaterName(r->name())) n++;
  }
  return n;
}

//  Hydrogens that are not a water's own: a receptor of bare heavy atoms with
//  crystal waters written as H2O still has no hydrogens where it matters.
static int hydrogens(const Fragment& f, const std::set<int>& skip)
{
  int n = 0;
  for (int i = 0; i < f.numAtoms(); i++) {
    if (skip.count(i) || f.atomRef(i)->atomicNumber() != 1) continue;
    const Residue *r = f.atomRef(i)->getResidue();
    if (r && isWaterName(r->name())) continue;
    n++;
  }
  return n;
}

static std::string note(int water, bool recH, bool ligH, bool haveLigand)
{
  if (water == 0 && recH && ligH) return "";
  (void)haveLigand;
  std::string s;
  if (water > 0)
    s = "The receptor keeps " + grouped(water) + " crystal water" +
        (water == 1 ? "" : "s") + ".";
  if (!recH || !ligH) {
    if (!s.empty()) s += " ";
    s += !recH && !ligH ? "Neither structure has hydrogens."
       : !recH ? "The receptor has no hydrogens."
       : "The ligand has no hydrogens.";
    //  Launch does add the polar hydrogens to the PDBQT files it writes
    //  (ecce-pdbqt, unless --no-add-hydrogens), so saying they go unscored
    //  would be false.  What is true is that they are placed from geometry
    //  alone, unseen, and are not kept.
    s += "  Launch adds the polar ones to the file it gives Vina, placed from "
         "the geometry alone and not saved; adding them yourself in the "
         "Builder lets you see and keep what is used.";
  }
  if (water > 0) {
    //  The order matters: Add Hydrogens on a structure that still has its
    //  waters leaves open bonds behind (#1443).
    s += recH && ligH
       ? "  Vina scores no water: delete the solvent in the Builder if it is "
         "not meant to be part of the receptor."
       : "  In the Builder, delete the solvent first, then Tools > Add "
         "Hydrogens -- in that order.";
  } else {
    s += "  Run Tools > Add Hydrogens in the Builder to add them yourself.";
  }
  return s;
}

std::string preparationNote(const Fragment& receptor, const Fragment* ligand)
{
  const std::set<int> none;
  return note(waterResidues(receptor, none), hydrogens(receptor, none) > 0,
              !ligand || hydrogens(*ligand, none) > 0, ligand != 0);
}

std::string preparationNote(const Fragment& both, const std::vector<int>& ligandAtoms)
{
  std::set<int> lig(ligandAtoms.begin(), ligandAtoms.end());
  std::set<int> rec;
  int ligH = 0;
  for (int i = 0; i < both.numAtoms(); i++)
    if (lig.count(i) && both.atomRef(i)->atomicNumber() == 1) ligH++;
  //  Waters belong to the receptor side whatever the ligand range says.
  return note(waterResidues(both, lig), hydrogens(both, lig) > 0,
              lig.empty() || ligH > 0, !lig.empty());
}

void ligandShift(const Fragment& f, int first, double d[3])
{
  const double GAP = 5.0;
  double rlo[3] = {1e30, 1e30, 1e30}, rhi[3] = {-1e30, -1e30, -1e30};
  double llo[3] = {1e30, 1e30, 1e30}, lhi[3] = {-1e30, -1e30, -1e30};
  for (int i = 0; i < f.numAtoms(); i++) {
    const double *p = f.atomRef(i)->coordinates();
    double *lo = i < first ? rlo : llo, *hi = i < first ? rhi : lhi;
    for (int k = 0; k < 3; k++) { lo[k] = std::min(lo[k], p[k]); hi[k] = std::max(hi[k], p[k]); }
  }
  d[0] = rhi[0] + GAP - llo[0];
  d[1] = (rlo[1] + rhi[1]) / 2 - (llo[1] + lhi[1]) / 2;
  d[2] = (rlo[2] + rhi[2]) / 2 - (llo[2] + lhi[2]) / 2;
}

Fragment *combine(const Fragment& receptor, const Fragment& ligand, int& first, int& count)
{
  Fragment *out = new Fragment(receptor);
  first = out->numAtoms();
  count = ligand.numAtoms();
  out->merge(ligand);
  double d[3];
  ligandShift(*out, first, d);
  for (int i = first; i < out->numAtoms(); i++) {
    const double *p = out->atomRef(i)->coordinates();
    out->atomRef(i)->coordinates(p[0] + d[0], p[1] + d[1], p[2] + d[2]);
  }
  return out;
}

std::string ligandAtomSpec(int first, int count)
{
  std::vector<int> idx;
  for (int i = 0; i < count; i++) idx.push_back(first + i);
  return LigandSelect::atomRangeString(idx);
}

}
