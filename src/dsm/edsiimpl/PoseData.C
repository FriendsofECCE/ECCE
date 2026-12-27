/**
 * @file PoseData.C
 * The stored poses of a docking calculation, read once (#1373).
 */
#include "dsm/PoseData.H"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <istream>
#include <map>
#include <memory>
#include <set>

#include "dock/DockSplit.H"
#include "dsm/ICalculation.H"
#include "dsm/JCode.H"
#include "dsm/PropertyTask.H"
#include "dsm/ScanPoint.H"
#include "tdat/Fragment.H"
#include "tdat/GUIValues.H"
#include "tdat/PropTSVecTable.H"
#include "tdat/Residue.H"
#include "tdat/TAtm.H"
#include "tdat/TBond.H"
#include "tdat/TPerTab.H"

using std::string;
using std::vector;


PoseData::PoseData(PropertyTask *calc) : p_calc(calc)
{
}


void PoseData::clear(void)
{
  p_geometry.clear();
  p_contacts.clear();
  p_refReady = false;
  p_ligandReady = false;
  p_inputRead = false;
  p_deckRead = false;
  p_ref = ResidueContacts::Reference();
}


void PoseData::referenceRank(int rank)
{
  if (rank == p_refRank) return;
  p_refRank = rank;
  p_refReady = false;
  p_ligandReady = false;
  p_contacts.clear();
}


//  The deck's box is what the run searched; before a launch the stored
//  settings are, and only when they place the box themselves.
ResidueContacts::Box PoseData::searchBox(ICalculation *ic)
{
  ResidueContacts::Box box;
  if (!ic) return box;
  static const char *const keys[6] = {"center_x", "center_y", "center_z",
                                      "size_x", "size_y", "size_z"};
  double v[6];
  int found = 0;
  std::unique_ptr<std::istream> in(ic->getDataFile(JCode::PRIMARY_INPUT));
  if (in) for (string line; std::getline(*in, line); )
    for (int k = 0; k < 6; k++)
      if (line.compare(0, strlen(keys[k]), keys[k]) == 0 && line.find('=') != string::npos) {
        v[k] = atof(line.c_str() + line.find('=') + 1);
        found |= 1 << k;
      }
  if (found != 63) {
    std::unique_ptr<GUIValues> g(ic->guiparams());
    auto num = [&](const char *key, double& out) {
      GUIValue *x = g ? g->get(string("ES.Runtype.Vina.") + key) : 0;
      if (!x || x->getValueAsString().empty()) return false;
      out = atof(x->getValueAsString().c_str());
      return true;
    };
    GUIValue *autoBox = g ? g->get("ES.Runtype.Vina.BoxAuto") : 0;
    const bool manual = autoBox && autoBox->getValueAsString() == "0";
    found = 0;
    static const char *const names[6] = {"BoxCenterX", "BoxCenterY", "BoxCenterZ",
                                         "BoxSizeX", "BoxSizeY", "BoxSizeZ"};
    if (manual)
      for (int k = 0; k < 6; k++) if (num(names[k], v[k])) found |= 1 << k;
  }
  if (found == 63) {
    box.valid = true;
    for (int k = 0; k < 3; k++) { box.centre[k] = v[k]; box.size[k] = v[k + 3]; }
  }
  return box;
}


const PoseData::Geometry& PoseData::geometry(int rank)
{
  auto found = p_geometry.find(rank);
  if (found != p_geometry.end()) return found->second;
  Geometry g;
  string why;
  const string spec = "c" + std::to_string(rank);
  const int frame = ScanPoint::frame(p_calc, spec, why);
  PropTSVecTable *trace = p_calc
      ? dynamic_cast<PropTSVecTable*>(p_calc->getProperty("GEOMTRACE")) : 0;
  std::unique_ptr<Fragment> f;
  //  Row labels carry the ensemble's own elements (including added protons).
  //  Taking the geometry from the cached property data keeps a pass over 200
  //  poses from fetching the calculation's input fragment 200 times.
  if (trace && frame >= 0 && trace->rowLabels() &&
      trace->rowLabels()->size() * 3 == trace->values(frame).size()) {
    TPerTab pt;
    f.reset(new Fragment);
    const vector<double>& xyz = trace->values(frame);
    const vector<string>& labels = *trace->rowLabels();
    for (size_t i = 0; i < labels.size(); i++) {
      const size_t dash = labels[i].find('-');
      const string el = dash == string::npos ? labels[i] : labels[i].substr(dash+1);
      if (!pt.isValid(el)) { f.reset(); break; }
      f->addAtom(el, &xyz[3*i]);
    }
  }
  if (!f) f.reset(ScanPoint::fragment(p_calc, spec, why));
  if (f) {
    f->deleteAllBonds();
    f->addCovalentBonds();
    for (int i = 0; i < f->numAtoms(); i++) {
      const TAtm *a = f->atomRef(i);
      g.elements.push_back(a->atomicNumber());
      for (int k = 0; k < 3; k++) g.xyz.push_back(a->coordinates()[k]);
    }
    std::unique_ptr<vector<TBond*> > bonds(f->bonds());
    for (const TBond *b : *bonds)
      g.bonds.push_back(std::make_pair(b->atom1()->index(), b->atom2()->index()));
  }
  return p_geometry.emplace(rank, std::move(g)).first->second;
}


//  Fetched once: the input fragment is a data-server round trip.
void PoseData::readReference(void)
{
  if (p_refReady) return;
  p_refReady = true;
  p_ref = ResidueContacts::Reference();
  p_inElements.clear(); p_inXyz.clear(); p_inResidueOf.clear(); p_inResidues.clear();
  p_inNames.clear(); p_inBonds.clear();
  p_multiChain = false;
  if (!p_calc || p_refRank <= 0) {
    p_ref.why = "the pose and the input structure do not have matching atoms";
    return;
  }
  std::unique_ptr<Fragment> in(p_calc->fragment());
  if (in) {
    std::map<const Residue*, int> index;
    std::set<char> chains;
    for (int i = 0; i < in->numAtoms(); i++) {
      const TAtm *a = in->atomRef(i);
      p_inElements.push_back(a->atomicNumber());
      string nm = a->atomName();
      nm.erase(std::remove(nm.begin(), nm.end(), ' '), nm.end());
      p_inNames.push_back(nm);
      for (int k = 0; k < 3; k++) p_inXyz.push_back(a->coordinates()[k]);
      const Residue *r = a->getResidue();
      int ri = -1;
      if (r) {
        auto f = index.find(r);
        if (f == index.end()) {
          ResidueContacts::Residue x;
          x.name = r->name();
          while (!x.name.empty() && x.name.back() == ' ') x.name.pop_back();
          x.number = r->number(); x.chain = r->chain();
          chains.insert(x.chain);
          f = index.insert(std::make_pair(r, (int)p_inResidues.size())).first;
          p_inResidues.push_back(x);
        }
        ri = f->second;
      }
      p_inResidueOf.push_back(ri);
    }
    p_multiChain = chains.size() > 1;
    std::unique_ptr<IBondList> bl(in->bondIndices());
    for (size_t b = 0; bl && b < bl->mnumBonds; b++) {
      ResidueContacts::LigandBond lb;
      lb.i = bl->matomIndices[2*b]; lb.j = bl->matomIndices[2*b+1];
      lb.order = bl->mbondOrders[b];
      p_inBonds.push_back(lb);
    }
  }
  ICalculation *ic = dynamic_cast<ICalculation*>(p_calc);
  const Geometry& pose = geometry(p_refRank);
  p_ref = ResidueContacts::inputReference(searchBox(ic), p_inElements, p_inXyz,
                                          pose.elements, ligandAtoms());
  if (!p_ref.ok && p_ref.atoms.empty() && p_ref.why.empty())
    p_ref.why = "the pose and the input structure do not have matching atoms";
}


const vector<int>& PoseData::ligandAtoms(void)
{
  if (p_ligandReady) return p_ligand;
  p_ligandReady = true;
  p_ligand.clear();
  p_ligandGuessed = false;
  p_ligandRoute.clear();
  if (!p_calc || p_refRank <= 0) return p_ligand;
  ICalculation *ic = dynamic_cast<ICalculation*>(p_calc);
  GUIValues *g = ic ? ic->guiparams() : 0;
  GUIValue *v = g ? g->get("ES.Runtype.Docking.LigandAtoms") : 0;
  string spec = v ? v->getValueAsString() : "";
  delete g;
  //  The deck the job ran carries the split ai.vina actually made
  //  (#| LIGAND_ATOMS=), which beats re-deriving it from the poses: a tight
  //  contact or a metal ion fuses the ligand into the receptor there (#1409).
  bool fromDeck = false;
  if (spec.empty() && ic) {
    if (!p_deckRead) {
      p_deckRead = true;
      std::unique_ptr<std::istream> in(ic->getDataFile(JCode::PRIMARY_INPUT));
      for (string line; in && std::getline(*in, line); )
        if (line.compare(0, 16, "#| LIGAND_ATOMS=") == 0) {
          p_deckLigand = line.substr(16);
          while (!p_deckLigand.empty() &&
                 (p_deckLigand.back() == '\r' || p_deckLigand.back() == ' '))
            p_deckLigand.erase(p_deckLigand.size() - 1);
          break;
        }
    }
    spec = p_deckLigand;
    fromDeck = !spec.empty();
  }
  const Geometry& geo = geometry(p_refRank);
  const int n = (int)geo.elements.size();
  TPerTab pt;
  vector<DockSplitAtom> atoms(n);
  for (int i = 0; i < n && 3 * i + 2 < (int)geo.xyz.size(); i++) {
    atoms[i].element = pt.atomicSymbol(geo.elements[i]);
    atoms[i].x = geo.xyz[3*i]; atoms[i].y = geo.xyz[3*i+1]; atoms[i].z = geo.xyz[3*i+2];
  }
  //  The poses carry no residue names; the stored input fragment has them in
  //  the job's atom order, which is what ai.vina split.  Without it (or when
  //  its atoms differ, e.g. added protons) the element and size rules apply.
  readInputAtoms();
  string why;
  if (p_inputAtoms.empty()) why = "the stored input fragment is unavailable";
  const bool resid = !p_inputAtoms.empty() && DockSplit::applyResidues(atoms, p_inputAtoms, &why);
  p_ligandRoute = fromDeck ? "stored deck"
                : !spec.empty() ? "stored field"
                : resid ? "residue-aware split"
                : "fallback (element and size rules): " + why;
  p_ligandGuessed = !resid && spec.empty();
  DockSplitResult r = DockSplit::split(atoms, spec);
  if (r.ok) p_ligand = r.ligand;
  return p_ligand;
}


//  Elements and residues of the stored input fragment in the job's atom
//  order, which is the order the poses are in.
void PoseData::readInputAtoms(void)
{
  if (p_inputRead) return;
  p_inputRead = true;
  p_inputAtoms.clear();
  std::unique_ptr<Fragment> in(p_calc ? p_calc->fragment() : 0);
  for (int i = 0; in && i < in->numAtoms(); i++) {
    TAtm *at = in->atomRef(i);
    DockSplitAtom a;
    a.element = at->atomicSymbol();
    if (Residue *r = at->getResidue()) {
      a.resName = r->name();
      a.resNum = std::to_string(at->residueNumber());
      a.chain = string(1, r->chain());
    }
    p_inputAtoms.push_back(a);
  }
}


const string& PoseData::ligandRoute(void)
{
  ligandAtoms();
  return p_ligandRoute;
}


bool PoseData::ligandGuessed(void)
{
  ligandAtoms();
  return p_ligandGuessed;
}


const ResidueContacts::Reference& PoseData::reference(void)
{
  readReference();
  return p_ref;
}


const vector<double>& PoseData::inputXyz(void)
{
  readReference();
  return p_inXyz;
}


bool PoseData::multiChain(void)
{
  readReference();
  return p_multiChain;
}


bool PoseData::poseMatchesInput(int rank)
{
  readReference();
  const Geometry& g = geometry(rank);
  return !g.elements.empty() && g.elements == p_inElements;
}


const ResidueContacts::Result& PoseData::contacts(int rank, double hbondDistance,
                                                  double hbondAngle)
{
  //  The cut-offs are part of the answer, so a second caller asking with other
  //  ones must not be given the first caller's result (agy, 12-25).
  if (hbondDistance != p_hbDistance || hbondAngle != p_hbAngle) {
    p_contacts.clear();
    p_hbDistance = hbondDistance;
    p_hbAngle = hbondAngle;
  }
  auto f = p_contacts.find(rank);
  if (f != p_contacts.end()) return f->second;
  readReference();
  ResidueContacts::Result r;
  const Geometry& g = geometry(rank);
  if (poseMatchesInput(rank)) {
    //  Charges from the stored bonding, as the stored fragment carries no
    //  formal charge.
    const vector<int> lig = ligandAtoms();
    const ResidueContacts::Charges ch = ResidueContacts::makeCharges(
        g.elements, p_inNames, p_inResidueOf, p_inResidues, lig, p_inBonds);
    r = ResidueContacts::ligandContactsAddingH(g.elements, g.xyz, p_inResidueOf, p_inResidues,
          p_inNames, lig, hbondDistance, hbondAngle,
          ResidueContacts::kDistance, &ch, &p_inBonds);
  }
  return p_contacts[rank] = r;
}
