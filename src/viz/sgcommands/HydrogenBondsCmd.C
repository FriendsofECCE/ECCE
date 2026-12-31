/**
 * @file
 *
 *
 */
#include <iostream>
  using namespace std;

#include <set>
  using std::set;
#include <algorithm>
  using std::find;
#include <cmath>
#include <chrono>
#include "tdat/LatticeDef.H"

#include "util/EventDispatcher.H"
#include "util/Event.H"
using namespace ecce;

#include "util/HBondRule.H"
#include "tdat/TPerTab.H"
#include "tdat/TBond.H"
#include "tdat/TPerTab.H"

#include "inv/SbLinear.H"
#include "inv/nodes/SoLineSet.H"
#include "inv/nodes/SoVertexProperty.H"

#include "viz/HydrogenBondsCmd.H"
#include "viz/SGFragment.H"
#include "viz/SGContainer.H"
#include "viz/AtomMeasureDist.H"

HydrogenBondsCmd::HydrogenBondsCmd(const string& name, Receiver * receiver)
    : Command(name, receiver)
{
   init();
}



/**
 * Destructor.
 * Deletes undo related data.
 */
HydrogenBondsCmd::~HydrogenBondsCmd()
{

}



double HydrogenBondsCmd::p_maxDist = HBondRule::kMaxDistance;
double HydrogenBondsCmd::p_maxAngle = HBondRule::kMaxAngle;
int HydrogenBondsCmd::p_lastCount = 0;
bool HydrogenBondsCmd::p_halides = true;

void HydrogenBondsCmd::setHalideAcceptors(bool on) { p_halides = on; }
bool HydrogenBondsCmd::halideAcceptors() { return p_halides; }
vector<Contacts::HBond> HydrogenBondsCmd::p_lastBonds;
const vector<Contacts::HBond>& HydrogenBondsCmd::lastBonds() { return p_lastBonds; }

void HydrogenBondsCmd::setCriteria(double dist, double angle)
{
   if (dist > 0.0) p_maxDist = dist;
   if (angle > 0.0) p_maxAngle = angle;
}
double HydrogenBondsCmd::maxDistance() { return p_maxDist; }
double HydrogenBondsCmd::maxAngle() { return p_maxAngle; }
int HydrogenBondsCmd::lastCount() { return p_lastCount; }
double HydrogenBondsCmd::lastSearchMs() { return p_searchMs; }
double HydrogenBondsCmd::lastDrawMs() { return p_drawMs; }
double HydrogenBondsCmd::p_searchMs = 0.0;
double HydrogenBondsCmd::p_drawMs = 0.0;


void HydrogenBondsCmd::init()
{
   setHelpMessage("HydrogenBondsCmd");
   addParameter(new CommandParameter("switch", true));
}


vector<Contacts::Atom> HydrogenBondsCmd::atoms(SGContainer *sg)
{
   vector<Contacts::Atom> out;
   SGFragment *frag = sg ? sg->getFragment() : 0;
   if (!frag) return out;
   const int n = frag->numAtoms();
   out.reserve(n);
   for (int i = 0; i < n; i++) {
      TAtm *a = frag->atomRef(i);
      const double *c = a->coordinates();
      // A nub ("Nub") would read as nitrogen.
      out.push_back(Contacts::Atom{a->atomicNumber() > 0 ?
            Contacts::element(a->atomicSymbol()) : string(), c[0], c[1], c[2]});
   }
   return out;
}


Contacts::HBondOptions HydrogenBondsCmd::options(SGContainer *sg)
{
   Contacts::HBondOptions opt;
   opt.maxDistance = p_maxDist;
   opt.maxAngle = p_maxAngle;
   opt.halides = p_halides;
   SGFragment *frag = sg ? sg->getFragment() : 0;
   if (!frag) return opt;
   const int n = frag->numAtoms();
   opt.hidden.assign(n, 0);
   opt.bonds.assign(n, vector<int>());
   for (int i = 0; i < n; i++) {
      TAtm *a = frag->atomRef(i);
      if (!a->displayStyle().isDisplayed() || sg->isHiddenWater(i)) opt.hidden[i] = 1;
      // A hydrogen's donor is a bond of order 1 or more; any bond to the
      // donor rules an acceptor out, and any bond at all a halide.
      const bool h = a->atomicNumber() == 1;
      const vector<TBond*> bl = a->bondList();
      for (size_t j = 0; j < bl.size(); j++) {
         if (h && bl[j]->order() <= 0.99) continue;
         TAtm *o = bl[j]->atom1() == a ? bl[j]->atom2() : bl[j]->atom1();
         opt.bonds[i].push_back(o->index());
      }
   }
   if (LatticeDef *lat = frag->getLattice()) {
      vector<MPoint> *v = lat->toVectors();
      if (v->size() == 3)
         for (int i = 0; i < 3; i++) {
            opt.lattice.push_back((*v)[i].x());
            opt.lattice.push_back((*v)[i].y());
            opt.lattice.push_back((*v)[i].z());
         }
      delete v;
   }
   return opt;
}


bool HydrogenBondsCmd::execute()
{
   SGContainer *sg = dynamic_cast<SGContainer*>(getReceiver());
   SGFragment *frag = sg->getFragment();

   typedef std::chrono::steady_clock Clock;
   const Clock::time_point t0 = Clock::now();
   sg->getTopHBonds()->removeAllChildren();
   p_lastCount = 0;
   p_lastBonds.clear();
   p_searchMs = p_drawMs = 0.0;

   if (!getParameter("switch")->getBoolean() || !frag || frag->numAtoms() < 2)
      return true;

   const vector<Contacts::Atom> at = atoms(sg);
   p_lastBonds = Contacts::hbonds(at, options(sg));
   p_lastCount = p_lastBonds.size();

   // One node for all bonds: a node per bond made the redraw take seconds.
   // The line goes to the acceptor's nearest image, not across the box.
   const Clock::time_point d1 = Clock::now();
   if (!p_lastBonds.empty()) {
      vector<SbVec3f> pts;
      pts.reserve(2 * p_lastBonds.size());
      for (const Contacts::HBond& b : p_lastBonds) {
         const Contacts::Atom &h = at[b.h], &d = at[b.donor];
         pts.push_back(SbVec3f(h.x, h.y, h.z));
         pts.push_back(SbVec3f(d.x + b.image[0], d.y + b.image[1], d.z + b.image[2]));
      }
      const int nb = pts.size() / 2;
      SoVertexProperty *vp = new SoVertexProperty;
      vp->vertex.setValues(0, pts.size(), &pts[0]);
      SoLineSet *ls = new SoLineSet;
      ls->setName("HBondLines");
      ls->vertexProperty.setValue(vp);
      ls->numVertices.setNum(nb);
      int32_t *nv = ls->numVertices.startEditing();
      for (int i = 0; i < nb; i++) nv[i] = 2;
      ls->numVertices.finishEditing();
      sg->getTopHBonds()->addChild(ls);
   }
   const Clock::time_point d2 = Clock::now();
   p_drawMs = std::chrono::duration<double, std::milli>(d2 - d1).count();
   p_searchMs = std::chrono::duration<double, std::milli>(d1 - t0).count();
   return true;
}



bool HydrogenBondsCmd::isUndoable() const
{
   return false;
}



void HydrogenBondsCmd::undo()
{
}
