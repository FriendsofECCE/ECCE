#include "util/FrameTiming.H"
#include <cmath>
#include <iostream>
  using std::cout;
  using std::endl;

#include "util/InternalException.H"

#include "util/EventDispatcher.H"
#include "util/Event.H"
  using namespace ecce;

#include "dsm/IPropCalculation.H"
#include "dsm/ICalculation.H"
#include "dsm/MdTask.H"
#include "dsm/MdTrace.H"

#include "tdat/ResultsFromCalc.H"
#include "tdat/PropTSVecTable.H"
#include "tdat/LatticeDef.H"


#include "viz/GTStepCmd.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"


GTStepCmd::GTStepCmd(const string& name, Receiver *receiver,
        IPropCalculation *calc)
  : PropCmd(name,receiver,calc)
{
  init();
}


GTStepCmd::~GTStepCmd()
{
}


void GTStepCmd::init()
{
  addParameter(new CommandParameter("Index", 0));
  addParameter(new CommandParameter("PropKey", "GEOMTRACE"));
  // The property with the bonds of each frame; empty keeps the bonds there are.
  addParameter(new CommandParameter("BondKey", ""));
  // 1 keeps the stored positions of a periodic MD run (paths through the box wall).
  addParameter(new CommandParameter("Unwrapped", 0));
}


// The bonds of a run in which they form and break: rows of two atoms, from 1,
// and rows of zeros behind them.
static void bondsOfStep(SGFragment& frag, const PropTSVecTable& bonds, int step)
{
  if (bonds.columns() < 2) return;
  const int natoms = frag.numAtoms();
  frag.deleteAllBonds();
  for (int r = 0; r < bonds.rows(); r++) {
    const int a = (int)bonds.value(step, r, 0) - 1;
    const int b = (int)bonds.value(step, r, 1) - 1;
    if (a < 0 || b < 0) break;
    if (a < natoms && b < natoms && a != b) frag.addBond(a, b, 1.0);
  }
  frag.touchNumbers();
  // Marked bonds are kept by number, and the numbers are new.
  frag.m_bondHighLight.clear();
}


bool GTStepCmd::execute()
{
  frametiming::Scope tStep("gtstep");
  SGContainer *sg = dynamic_cast<SGContainer*>(getReceiver());
  SGFragment *sgfrag = (SGFragment*)sg->getFragment();
  LatticeDef *lattice = sgfrag->getLattice();
  IPropCalculation *calc = getCalculation();

  // parameter info
  int step = getParameter("Index")->getInteger();

  // Get the property 
  string propKey = getParameter("PropKey")->getString();
  double tProp = frametiming::enabled() ? frametiming::now() : 0;
  PropTSVecTable *trace = dynamic_cast<PropTSVecTable*>(ResultsFromCalc::property(calc, propKey));
  INTERNALEXCEPTION(trace,"trace table pointer is null");

  PropTSVecTable *latticeprop = (PropTSVecTable*)calc->getProperty("LATTICEVEC");
  if (frametiming::enabled()) frametiming::add("property", frametiming::now() - tProp);
 
  // Could be null if data exists but is corrupted.  So we try not to crash...
  if (trace) {
    // Nearest frame for a step the trace has no frame for.
    const int lastStep = step;
    step = trace->nearestTable(step);
    if (step < 0) return false;
    if (step != lastStep) cout << "GTStepCmd: step " << lastStep
         << " has no frame, using " << step << endl;
    // loop through all the atoms and replace with coordinates for this step 
    int natoms = sgfrag->numAtoms() ;
    double tCoords = frametiming::enabled() ? frametiming::now() : 0;
    // MOPAC and Gaussian leave dummy atoms out of their geometry tables; the
    // rows then belong to the non-dummy atoms in order, and a dummy keeps
    // its position.
    int ndummy = 0;
    for (int j = 0; j < natoms; j++)
      if (sgfrag->atomRef(j)->isDummy()) ndummy++;
    const bool skipDummies = ndummy > 0 && trace->rows() == natoms - ndummy;
    // A protonation ensemble's frames carry one more atom than the input
    // (CREST appends the proton): add the missing atoms from the row labels
    // so the protomer is shown whole, not as the input structure.
    if (ndummy == 0 && trace->rows() > natoms && trace->rowLabels() &&
        (int)trace->rowLabels()->size() == trace->rows()) {
      for (int r = natoms; r < trace->rows(); r++) {
        const string& lab = (*trace->rowLabels())[r];
        const size_t dash = lab.find('-');
        const string el = dash == string::npos ? lab : lab.substr(dash + 1);
        double xyz[] = {trace->value(step, r, 0), trace->value(step, r, 1),
                        trace->value(step, r, 2)};
        sgfrag->addAtom(el, xyz);
      }
      sgfrag->deleteAllBonds();
      sgfrag->addCovalentBonds();
      sgfrag->touchNumbers();
      natoms = sgfrag->numAtoms();
    }
    int row = 0;
    for (int j = 0; j < natoms; j++) {
      if (skipDummies && sgfrag->atomRef(j)->isDummy()) continue;
      double coords[] = {
        trace->value(step,row,0),
        trace->value(step,row,1),
        trace->value(step,row,2)
      };
      row++;
      sgfrag->atomRef(j)->coordinates(coords);
    }
    if (frametiming::enabled()) frametiming::add("coords", frametiming::now() - tCoords);
    const string bondKey = getParameter("BondKey")->getString();
    if (!bondKey.empty()) {
      frametiming::Scope t("bonds");
      PropTSVecTable *bonds = dynamic_cast<PropTSVecTable*>(calc->getProperty(bondKey));
      // While a job runs the bonds of the newest frame can still be on their way.
      if (bonds && bonds->nearestTable(step) == step) bondsOfStep(*sgfrag, *bonds, step);
    }
    std::vector<double> cell;
    if (MdTrace::cellOfStep(latticeprop, step, cell)) {
         MPoint v[3];
         for (int k = 0; k < 3; k++)
            v[k].xyz(cell[3*k], cell[3*k+1], cell[3*k+2]);
         if (lattice) {
            v[0].print("a1");
            v[1].print("a2");
            v[2].print("a3");
            lattice->assign(v[0],v[1],v[2]);
            sg->touchLattice() ;
         } else {
            // A box the run made around a structure without a cell.  Frames
            // are stored with the box from (0,0,0), so it is not centred on
            // the atoms; their centre only places a compact GROMACS cell.
            LatticeDef box(1., 1., 1., 90., 90., 90.);
            box.assign(v[0],v[1],v[2]);
            box.setCentering(false);
            double c[3] = {0., 0., 0.};
            for (int j = 0; j < natoms; j++)
               for (int k = 0; k < 3; k++)
                  c[k] += sgfrag->atomRef(j)->coordinates()[k] / natoms;
            box.setFragCenter(c[0], c[1], c[2]);
            sg->setFrameBox(&box);
         }
    } else if (!lattice) {
         sg->setFrameBox(0);
    }

    // MD frames are stored unwrapped (right for diffusion, wrong for a box
    // drawn as the system) and older GROMACS ones hold the brick: draw them
    // in the compact cell, molecules whole, unless asked for the stored ones.
    ICalculation *ic = dynamic_cast<ICalculation*>(calc);
    const bool mdRun = dynamic_cast<MdTask*>(calc) ||
                       (ic && ic->runtype().name() == "Molecular Dynamics");
    if (lattice && mdRun && !getParameter("Unwrapped")->getInteger())
    {
      frametiming::Scope t("wrap");
      sgfrag->wrapIntoCompactCell(false);
    }

    // ChemDisplay nodes hold a raw pointer to their ChemData, not an
    // SoSFNode field, so sgfrag->touch() alone doesn't reach their render
    // cache -- touchChemDisplay() re-assigns the display's own
    // atomIndex/bondIndex fields, which is what actually invalidates it
    // and forces a redraw.
    //
    // Without this, stepping through a geometry trace moved the atoms in
    // the data model and published StepChange (so the atom table and any
    // other pull-model reader followed along perfectly) while the 3-D
    // view never changed at all. GeomTracePropertyPanel::processStep()
    // does call sg.touchChemDisplay(), but only inside its `p_recompute`
    // branch, so with bond recomputation off nothing ever invalidated
    // the display. Confirmed live on an ORCA GeoVib job, 2026-09-21:
    // "table changes but the 3D view stays static".
    //
    // This is the identical fix already applied to the vibration-mode
    // sibling in NModeStepCmd.C, whose own comment even cites geometry-
    // trace stepping as the precedent -- the geometry-trace stepper
    // itself was simply never updated to match.
    {
      frametiming::Scope t("touch");
      sg->touchChemDisplay(sgfrag);
      sgfrag->touch() ;
    }
    {
      frametiming::Scope t("measures");
      sg->adjustMeasures();
    }

    // Diagnostic for issue #74 ("table updates, 3-D view stays static").
    // Adding touchChemDisplay() above did not fix it in live testing, and
    // rather than guess again this reports what actually happens on a
    // step: set ECCE_DEBUG_GEOMTRACE=1 before launching builder.
    //
    // What the output tells you:
    //  - no lines at all when stepping => this command is not running,
    //    so the problem is upstream (the panel's step control isn't
    //    reaching processStep()), not in the redraw at all.
    //  - lines appear with a changing step and changing coords => the
    //    data path and the display invalidation both ran, so the fault
    //    is in the render/repaint layer (suspect SoWxRenderArea's
    //    p_inPaint/p_redrawPending path).
    //  - steps=1 => there is only one frame, so nothing can visibly
    //    move and this is not a bug at all.
    if (getenv("ECCE_DEBUG_GEOMTRACE") != 0) {
      std::cerr << "[GEOMTRACE] step=" << step
           << " steps=" << trace->tables()
           << " natoms=" << natoms
           << " traceRows=" << trace->rows()
           << " atom0=(" << trace->value(step,0,0)
           << "," << trace->value(step,0,1)
           << "," << trace->value(step,0,2) << ")"
           << std::endl;
    }
    //TODO send the appropriate message - do we need a latticechange??
    //if not, may need to have a look at StepChange handling
    frametiming::Scope t("stepchange");
    EventDispatcher::getDispatcher().publish(Event("StepChange"));
  }

  return true;
}

