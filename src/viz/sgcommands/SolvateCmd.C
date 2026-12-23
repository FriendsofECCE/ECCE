#include <algorithm>
#include <cstdio>
#include <iostream>
#include <sstream>
  using namespace std;

#include "util/Ecce.H"
#include "util/EventDispatcher.H"
#include "util/Event.H"
using namespace ecce;

#include "tdat/LatticeDef.H"
#include "tdat/Residue.H"
#include "tdat/Solvate.H"
#include "tdat/TAtm.H"

#include "viz/SolvateCmd.H"
#include "viz/SGFragment.H"
#include "viz/SGContainer.H"

SolvateCmd::SolvateCmd(const string& name, Receiver * receiver,
                       SGFragment *base)
    : PBCCmd(name, receiver, base), p_molecules(0), p_atoms(0), p_density(0.0), p_cell(true)
{
   init();
}

SolvateCmd::~SolvateCmd()
{
}

void SolvateCmd::init()
{
   addParameter(new CommandParameter("solvent", string("water216")));
   addParameter(new CommandParameter("margin", 10.0));
   addParameter(new CommandParameter("scale", 1.0));
   // fill: box (the cell), shell (thickness A round the solute, no cell) or
   // number (count molecules, seeded so a run can be repeated)
   addParameter(new CommandParameter("fill", string("box")));
   addParameter(new CommandParameter("thickness", 5.0));
   addParameter(new CommandParameter("count", 50));
   addParameter(new CommandParameter("seed", 1));
}

bool SolvateCmd::execute()
{
   SGContainer *sg = dynamic_cast<SGContainer*>(getReceiver());
   SGFragment *frag = sg->getFragment();
   if (!frag) { setErrorMessage("there is no structure"); return false; }
   if (frag->lengthUnit() == Fragment::REDUCED) {
      setErrorMessage("the solvent is in Angstrom and cannot go into a "
                      "structure in reduced units (sigma)");
      return false;
   }

   solvate::SolventBox box;
   string err;
   const string solvent = getParameter("solvent")->getString();
   // A name is a shipped box; anything with a slash is a file of the user's.
   const string path = solvent.find('/') != string::npos ? solvent :
       string(Ecce::ecceDataPath()) + "/client/solvents/" + solvent + ".xyz";
   if (solvent.empty() || !solvate::readSolventBox(path, box, &err)) {
      setErrorMessage(err.empty() ? "unknown solvent " + solvent : err);
      return false;
   }

   const string mode = getParameter("fill")->getString();
   if (mode != "box" && mode != "shell" && mode != "number") {
      setErrorMessage("fill is box, shell or number");
      return false;
   }
   p_note.clear();
   vector<string> symbols;
   vector<solvate::Vec> xyz;
   for (size_t i = 0; i < frag->numAtoms(); ++i) {
      TAtm *a = frag->atomRef(i);
      if (a->atomicSymbol() == "Nub") continue;
      symbols.push_back(a->atomicSymbol());
      const double *p = a->coordinates();
      xyz.push_back(solvate::Vec{{p[0], p[1], p[2]}});
   }

   solvate::Cell cell;
   solvate::Vec shift = {{0, 0, 0}};
   LatticeDef *lattice = frag->getLattice();
   // box and number-with-a-cell work in the periodic cell; shell and
   // number-without-one leave the structure and add no cell.
   const bool useCell = mode == "box" || (mode == "number" && lattice);
   if (lattice && useCell) {
      vector<MPoint> *vec = lattice->toVectors();
      for (int k = 0; k < 3; ++k) {
         cell[k][0] = (*vec)[k].x();
         cell[k][1] = (*vec)[k].y();
         cell[k][2] = (*vec)[k].z();
      }
      delete vec;
   } else if (mode == "box") {
      if (xyz.empty()) {
         setErrorMessage("an empty structure needs a periodic cell to fill");
         return false;
      }
      solvate::marginCell(xyz, getParameter("margin")->getDouble(), cell, shift);
      for (solvate::Vec& p : xyz)
         for (int k = 0; k < 3; ++k) p[k] += shift[k];
   } else if (xyz.empty()) {
      setErrorMessage("this needs a structure to put the solvent round");
      return false;
   }
   const bool newCell = mode == "box" && !lattice;

   solvate::Options opt;
   opt.scale = getParameter("scale")->getDouble();
   opt.margin = getParameter("margin")->getDouble();
   solvate::Result res;
   int requested = 0;
   bool ok;
   if (mode == "shell") {
      ok = solvate::shell(symbols, xyz, getParameter("thickness")->getDouble(),
                          box, opt, res, &err);
   } else if (mode == "number") {
      requested = getParameter("count")->getInteger();
      if (requested < 1) {
         setErrorMessage("the number of molecules must be at least 1");
         return false;
      }
      int fitted = 0;
      ok = solvate::insert(symbols, xyz, lattice ? &cell : 0, requested, box,
                           opt, static_cast<unsigned>(getParameter("seed")->getInteger()),
                           res, fitted, &err);
      if (ok && fitted < requested) {
         std::ostringstream m;
         m << fitted << " of the " << requested << " molecules fitted; there "
           << "is no room for more at this overlap scale.";
         p_note = m.str();
      }
   } else {
      ok = solvate::fill(symbols, xyz, cell, box, opt, res, &err);
   }
   if (!ok) {
      setErrorMessage(err);
      return false;
   }
   if (res.molecules == 0) {
      setErrorMessage(mode == "box" ? "no solvent molecule fits in the box" :
                      "no solvent molecule fits round the structure");
      return false;
   }

   cloneFragment(frag);   // for undo

   if (newCell) {
      for (size_t i = 0; i < frag->numAtoms(); ++i) {
         TAtm *a = frag->atomRef(i);
         const double *p = a->coordinates();
         a->coordinates(p[0] + shift[0], p[1] + shift[1], p[2] + shift[2]);
      }
      LatticeDef *cellDef = new LatticeDef(1., 1., 1., 90., 90., 90.);
      cellDef->assign(MPoint(cell[0][0], 0, 0), MPoint(0, cell[1][1], 0),
                      MPoint(0, 0, cell[2][2]));
      frag->setLattice(cellDef);
   }

   // Every atom needs a residue, or the PDB written for GROMACS Prepare
   // drops it; and the Fragment copy behind undo needs residues in atom
   // order.  A solute without residues becomes one residue.
   if (frag->numAtoms() > 0 && frag->numResidues() == 0) {
      Residue *mol = new Residue("MOL ", 1);
      frag->addResidue(mol);
      mol->firstAtomPtr(frag->atomRef(0));
      for (size_t i = 0; i < frag->numAtoms(); ++i)
         frag->atomRef(i)->atomResidue(mol);
   }
   int resNum = 0;
   for (size_t i = 0; i < frag->numResidues(); ++i)
      resNum = std::max(resNum, frag->residue(i)->number());
   const bool water = solvate::isWater(box);
   static const char *waterNames[3] = {" OW ", " HW1", " HW2"};
   const bool firstSolvent = frag->getFirstSolventAtomIndex() < 0;
   const int start = static_cast<int>(frag->numAtoms());
   for (int m = 0; m < res.molecules; ++m) {
      if (++resNum >= 10000) resNum = 1;
      Residue *r = new Residue(water ? "HOH " : "SOL ", resNum);
      frag->addResidue(r);
      int real = 0;
      for (int a = 0; a < box.molSize; ++a) {
         const int idx = m * box.molSize + a;
         if (res.virt[idx]) continue;   // a force-field site, not an atom
         frag->addAtom(res.symbols[idx], res.xyz[idx].data());
         TAtm *atm = frag->atomRef(frag->numAtoms() - 1);
         atm->atomType(res.types[idx].c_str());
         if (water) atm->atomName(waterNames[real]);
         atm->atomResidue(r);
         if (real++ == 0) r->firstAtomPtr(atm);
      }
   }
   if (firstSolvent) frag->setFirstSolventAtomIndex(start);
   frag->setSolventNumAtoms(box.realAtoms());
   p_cell = frag->getLattice() != 0;
   p_molecules = res.molecules;
   p_atoms = static_cast<int>(frag->numAtoms()) - start;
   p_density = useCell ? solvate::density(res.symbols, cell) : 0.0;   // sites weigh nothing

   frag->addCovalentBonds();
   frag->touchNumbers();
   sg->touchChemDisplay();
   sg->touchLattice();
   EventDispatcher::getDispatcher().publish(Event("GeomChange"));
   if (frag->getLattice()) EventDispatcher::getDispatcher().publish(Event("LatticeChange"));
   return true;
}

bool SolvateCmd::shouldAutoReplicate() const
{
   // A shell or a cluster of inserted molecules has no cell to replicate.
   return p_cell;
}

bool SolvateCmd::shouldAutoReplicateOnUndo() const
{
   return true;
}
