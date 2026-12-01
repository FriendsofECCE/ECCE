#include "tdat/DockSetup.H"
#include "tdat/Fragment.H"
#include "tdat/LigandSelect.H"
#include "tdat/Residue.H"
#include "tdat/TAtm.H"
#include "dock/ResidueContacts.H"

#include <algorithm>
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

Fragment *combine(const Fragment& receptor, const Fragment& ligand, int& first, int& count)
{
  Fragment *out = new Fragment(receptor);
  first = out->numAtoms();
  count = ligand.numAtoms();
  Fragment lig(ligand);
  double rlo[3] = {1e30, 1e30, 1e30}, rhi[3] = {-1e30, -1e30, -1e30};
  double llo[3] = {1e30, 1e30, 1e30}, lhi[3] = {-1e30, -1e30, -1e30};
  for (int i = 0; i < out->numAtoms(); i++) {
    const double *p = out->atomRef(i)->coordinates();
    for (int k = 0; k < 3; k++) { rlo[k] = std::min(rlo[k], p[k]); rhi[k] = std::max(rhi[k], p[k]); }
  }
  for (int i = 0; i < lig.numAtoms(); i++) {
    const double *p = lig.atomRef(i)->coordinates();
    for (int k = 0; k < 3; k++) { llo[k] = std::min(llo[k], p[k]); lhi[k] = std::max(lhi[k], p[k]); }
  }
  const double d[3] = {rhi[0] + 5.0 - llo[0], (rlo[1] + rhi[1]) / 2 - (llo[1] + lhi[1]) / 2,
                       (rlo[2] + rhi[2]) / 2 - (llo[2] + lhi[2]) / 2};
  for (int i = 0; i < lig.numAtoms(); i++) {
    const double *p = lig.atomRef(i)->coordinates();
    lig.atomRef(i)->coordinates(p[0] + d[0], p[1] + d[1], p[2] + d[2]);
  }
  out->merge(lig);
  return out;
}

std::string ligandAtomSpec(int first, int count)
{
  std::vector<int> idx;
  for (int i = 0; i < count; i++) idx.push_back(first + i);
  return LigandSelect::atomRangeString(idx);
}

}
