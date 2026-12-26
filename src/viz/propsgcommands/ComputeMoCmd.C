///////////////////////////////////////////////////////////////////////////////
// SOURCE FILENAME: ComputeMoCmd.C
//
//
// DESIGN:
//   This file contains methods dealing with the computation of a 
//   MO-type field.
//
// Verification:
//   There is a test page at http://www.emsl.pnl.gov/ecce/testing/MO.html
//   which outlines the verification process.
//
// IMPLEMENTATION NOTES:
//   (from Theresa)
//     ToDo:
//     1. accommodating sphericals
//
//   (from Hugh)
//   The radial versus angular stuff does not appear in the current code, it
//   is just the functional form of a basis function.  
//   So a Cartesian dxy function, which would have the form 
//       A * x * y * SUM(i) Ci exp(ai * r * r)
//   where A is some normalization constant and Ci is the ith contraction
//   coefficient, and ai is the associated "exponent" coefficient, could be
//   written as a 
//      "radial part"  SUM(i) Ci exp(ai * r * r) * angular part x * y.  
//   The normalization A could go into either term, as convenient.
//   This is important because 
//      -all of the cost is in computing the contracted radial part, and it
//       is the same for all functions in the shell
//      - the problem of Cartesians vs Sphericals only involves the angular
//        part of the problem.
//   So if you are calculating a d shell, the radial part is done first, then
//   the 5 or six angular parts, then they can be combined.
//   (from Theresa)
//   The radial versus angular part is in place.  The spherical part still
//   needs to be taken care of.
//
/////////////////////////////////////////////////////////////////////////////
//#define DEBUG

#include <math.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>
#include <exception>
#include <iostream>
#include <memory>
  using std::cout;
  using std::endl;

#include "util/ErrMsg.H"
#include "util/InternalException.H"
#include "util/CancelException.H"
#include "util/Receiver.H"
#include "util/ProgressMonitor.H"

#include "tdat/TGBSAngFunc.H"
#include "tdat/EspField.H"
#include "tdat/DensityPlane.H"
#include "tdat/DensityFields.H"
#include "tdat/Fukui.H"
#include "tdat/BasisFlatten.H"
#include "tdat/MoAoBasis.H"
#include "tdat/MoAoOrder.H"
#include "tdat/PropTable.H"
#include "tdat/PropVector.H"
#include "tdat/SingleGrid.H"

#include "dsm/TGaussianBasisSet.H"
#include "dsm/TGBSConfig.H"
#include "dsm/JCode.H"
#include "dsm/CodeFactory.H"
#include "dsm/ICalcUtils.H"
#include "dsm/ICalculation.H"
#include "dsm/IPropCalculation.H"

#include "viz/ComputeMoCmd.H"
#include "viz/SGFragment.H"
#include "viz/SGContainer.H"

// ESP progress and diagnostics, only with ECCE_ESP_DEBUG set; warnings
// (a declined or fallen-back potential) print regardless.
static bool espDebug() { static const bool on = getenv("ECCE_ESP_DEBUG") != 0; return on; }
#define ESP_LOG if (!espDebug()) {} else cerr

//  Density (kind 0), spin density (1) or orbital `mo` (2, 1-based) from the
//  evaluator onto the grid, planes dealt out to threads; returns false when
//  the monitor reports a cancel.  The grid points are placed as the
//  per-atom walk places them.
static bool fillFromEvaluator(const DensityPlane::Evaluator& ev,
                              SingleGrid *grid, float *out, int kind, int mo,
                              bool beta, ProgressMonitor *monitor,
                              const string& title)
{
  const int nx = grid->dimensions()[0], ny = grid->dimensions()[1],
            nz = grid->dimensions()[2];
  float d[3];
  for (int k = 0; k < 3; k++)
    d[k] = (grid->corner()[k] - grid->origin()[k]) /
           (grid->dimensions()[k] - 1);
  const double *o = grid->origin();
  unsigned threads = std::thread::hardware_concurrency();
  if (const char *env = getenv("ECCE_FIELD_THREADS"))
    if (atoi(env) > 0) threads = atoi(env);
  threads = std::max(1u, std::min(threads, (unsigned)nz));
  std::atomic<int> next(0), done(0);
  std::atomic<bool> stop(false);
  auto worker = [&]() {
    for (;;) {
      const int k = next.fetch_add(1);
      if (k >= nz || stop.load()) return;
      size_t idx = (size_t)k*nx*ny;
      const double z = o[2] + k*d[2];
      for (int j = 0; j < ny; j++) {
        const double y = o[1] + j*d[1];
        for (int i = 0; i < nx; i++, idx++) {
          const double x = o[0] + i*d[0];
          out[idx] = (float)(kind == 0 ? ev.density(x, y, z)
                           : kind == 1 ? ev.spinDensity(x, y, z)
                                       : ev.orbital(mo, beta, x, y, z));
        }
      }
      done.fetch_add(1);
    }
  };
  vector<std::thread> pool;
  for (unsigned t = 0; t < threads; t++) pool.push_back(std::thread(worker));
  bool cancelled = false;
  char msg[120];
  while (done.load() < nz && !stop.load()) {
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    if (monitor) {
      snprintf(msg, sizeof msg, "%s: plane %d of %d", title.c_str(),
               done.load(), nz);
      if (monitor->isInterrupted(msg, (int)(done.load()*100.0/nz))) {
        cancelled = true;
        stop = true;
      }
    }
  }
  for (size_t t = 0; t < pool.size(); t++) pool[t].join();
  return !cancelled;
}

//  Functions the basis gives these atoms, counted spherical and Cartesian
//  as MoAoBasis does (2l+1, (l+1)(l+2)/2).
static void countFunctions(TGBSConfig *config, const vector<string>& symbols,
                           int& spherical, int& cartesian)
{
  spherical = cartesian = 0;
  for (size_t a = 0; a < symbols.size(); a++) {
    vector<const TGaussianBasisSet*> list = config->getGBSList(symbols[a]);
    for (size_t g = 0; g < list.size(); g++) {
      const size_t sets = list[g]->num_contracted_sets(symbols[a].c_str());
      for (size_t ics = 0; ics < sets; ics++) {
        vector<TGaussianBasisSet::AngularMomentum> types =
            list[g]->func_types(symbols[a].c_str(), ics);
        for (size_t t = 0; t < types.size(); t++) {
          const int l = (int)types[t];
          spherical += 2*l + 1;
          cartesian += ((l+1)*(l+2))/2;
        }
      }
    }
  }
}

//
// Last remaining macro 
//
#define  MAX(x,y)        (((x) > (y)) ? (x) : (y))

////////////////////////////////////////////////////////////////////////////
// Class Statics
////////////////////////////////////////////////////////////////////////////

double ComputeMoCmd::pi = acos(-1.0);
double ComputeMoCmd::pi32 = ComputeMoCmd::pi * sqrt(ComputeMoCmd::pi);
double ComputeMoCmd::sNormFactor= pow(2.0,0.75)*pow(5.568327996831707,-0.5);
double ComputeMoCmd::pNormFactor= pow(2.0,1.75)*pow(5.568327996831707,-0.5);
double ComputeMoCmd::dNormFactor= pow(2.0,2.75)*pow(3*5.568327996831707,-0.5);
double ComputeMoCmd::fNormFactor= pow(2.0,3.75)*pow(15*5.568327996831707,-0.5);
double ComputeMoCmd::gNormFactor= pow(2.0,4.75)*pow(105*5.568327996831707,-0.5);
double ComputeMoCmd::hNormFactor= pow(2.0,5.75)*pow(945*5.568327996831707,-0.5);
double ComputeMoCmd::iNormFactor= pow(2.0,6.75)*pow(10395*5.568327996831707,-0.5);



/**
 * Constructor.
 * Calls init method.
 * @param name - command name
 */
ComputeMoCmd::ComputeMoCmd(
      const string& name, 
      Receiver * receiver, 
      IPropCalculation *calc,
      ProgressMonitor *monitor) 
: PropCmd(name, receiver, calc)
{
   p_monitor = monitor;
   init();
}



/**
 * Destructor.
 */
ComputeMoCmd::~ComputeMoCmd()
{ 
}



/**
 * Add command parameters with their default values.
 */
void ComputeMoCmd::init(void)
{
   addParameter(new CommandParameter("FieldType", "MO"));

   addParameter(new CommandParameter("SelectedMO", 0));

   addParameter(new CommandParameter("FieldMin", 0.0));
   addParameter(new CommandParameter("FieldMax", 0.0));

   addParameter(new CommandParameter("resX", 10));
   addParameter(new CommandParameter("resY", 10));
   addParameter(new CommandParameter("resZ", 10));

   addParameter(new CommandParameter("fromX", -1.0));
   addParameter(new CommandParameter("fromY", -1.0));
   addParameter(new CommandParameter("fromZ", -1.0));

   addParameter(new CommandParameter("toX", 1.0));
   addParameter(new CommandParameter("toY", 1.0));
   addParameter(new CommandParameter("toZ", 1.0));

   addParameter(new CommandParameter("CoefCutoff", 0.0));

   // Not sure how this differs from FieldType but both are used - KLS Feb 08
   addParameter(new CommandParameter("Type", "MO"));
   addParameter(new CommandParameter("Code", "unknown"));

   //  Outputs: set when the coefficients do not fit the calculation's
   //  basis, so the panel can say that instead of "the grid is 0".
   addParameter(new CommandParameter("CoefWidth", 0));
   //  Set to 1 when a compute was refused, failed or was cancelled.
   addParameter(new CommandParameter("FieldFailed", 0));
   //  Out: why a view could not be made, or one fact about it, for the user.
   addParameter(new CommandParameter("FieldComplaint", ""));
   addParameter(new CommandParameter("FieldFact", ""));
   addParameter(new CommandParameter("BasisWidth", 0));
   //  Set when the orbital was drawn with the basis as stored because only
   //  that one has the output's number of functions (#265): the width of
   //  ECCE's completed basis, and the width used.
   addParameter(new CommandParameter("FallbackFrom", 0));
   addParameter(new CommandParameter("FallbackWidth", 0));

}



/** 
 * Makes a field with all values set to zero.
 * @param int size of field.
 * @return non-zero field pointer
 */
float *ComputeMoCmd::makeField(int size)
{
  float *ret = new float[size];
  zeroField(ret,size);
  return ret;
}



/**
 * zero out the grid field.
 * @param field - the field to reset
 * @param length - size of the field array
 */
void ComputeMoCmd::zeroField(float *field, int length)
{
   for (int idx=0; idx<length; idx++) {
      field[idx] = 0.0;
   }
}



/////////////////////////////////////////////////////////////////////////////
// Description
//   Report progress - handle interrupt.
//
//   TODO - this probably should be per shell not just per atom or
//          some smaller hunk of the computation.
/////////////////////////////////////////////////////////////////////////////
bool ComputeMoCmd::moCheckInterrupt
(
  const char *type, 
  const char *atom,
  const char *shell,
  int cur, 
  int max,
  unsigned long MO
)
{
  bool ret=false;

  static char msg[120];
  // Check for user interrupt
  if (p_monitor != 0) {

    // Only show work on these shells since they are the only ones
    // we do.
    // TODO remove this when the rest are implemented.
    if (strcmp(shell,"s")==0 || strcmp(shell,"p")==0 ||
        strcmp(shell,"d")==0 || strcmp(shell,"f")==0 ||
        strcmp(shell,"g")==0 ) {
      sprintf(msg,"%s: AO %d%s(%s) - %d of %d for MO %lu",
              type,cur+1,atom,shell,cur+1,max,MO);
    }
    ret = p_monitor->isInterrupted(msg, (int)((cur+1)*p_percentFraction));
  }

  return ret;
}



/**
 *
 */
bool ComputeMoCmd::squareCheckInterrupt
(
  const char *type, 
  int max,
  int MO
)
{
   bool ret=false;

   static char msg[120];
   // Check for user interrupt
   if (p_monitor != 0) {

      sprintf(msg,"%s: MO %d/%d", type,MO,max);
      ret = p_monitor->isInterrupted(msg, (int)ceil(MO*p_percentFraction));
   }

   return ret;
}



/**
 *
 */
double ComputeMoCmd::computeFieldValue (
      float const *field,
      int size,
      float deltaX,
      float deltaY,
      float deltaZ)
{
   double ret=0.0;
   for (int idx = 1; idx < size; idx++) {
      ret += field[idx] * field[idx];
   }
   ret = ret * (deltaX * deltaY * deltaZ);
#if (!defined(INSTALL) && defined(DEBUG))
   cout << "Field Value " << ret << endl;
#endif
   return ret;
}



/**
 *   Compute min,max,absmax of a field.
 */
void ComputeMoCmd::computeMinMax (
      float const *field,
      int size,
      float& min,
      float& max,
      float& absMax)
{
  min = max = field[0];
  for (int idx = 1; idx < size; idx++) {
    if (field[idx] < min) min = field[idx];
    if (field[idx] > max) max = field[idx];
  }

  // Determine absolute value max
  absMax = fabs(min);
  if (fabs(max) > fabs(min))
  absMax = fabs(max);
#if (!defined(INSTALL) && defined(DEBUG))
	cout<<"field min,max = "<<min<<", "<<max<<endl;
#endif //DEBUG
}



/**
 * Description
 *   Computes the grid values for either an MO or for the density.
 *
 *   Got rid of all of the macros except MAX.
 *   Code has been thoroughly tested against Gaussian cube files.
 *   Sphericals are not implemented yet.
 */
bool ComputeMoCmd::execute()
{
  bool ret = false ;

  SGContainer *cvsg = dynamic_cast<SGContainer*>(getReceiver());

  unsigned long idx,idy,idz;
  double xval,yval,zval;
  double xrel,yrel,zrel;
  double xrel2,yrel2,zrel2;
  double rr;

  // Field type to compute  {MO, Density, Spin Density}
  string fieldType = getParameter("FieldType")->getString();

  // Selected MO - currently a single MO
  int selectedMO = getParameter("SelectedMO")->getInteger();

  // What type of MO selected: MO or MOBETA
  string moType = getParameter("Type")->getString();

  string codename = getParameter("Code")->getString();

  double coefCutoff = getParameter("CoefCutoff")->getDouble();

  //cout << "fieldType " << fieldType << " " << selectedMO << " " << moType << " " << codename << " " << coefCutoff << endl;

  // Generate a name/unique id for caching purposes
  char key[64];
  //  Localised orbitals are drawn like canonical ones, from LOCMO.
  const bool localised = (fieldType == "Localised MO");
  if (fieldType == "MO" || localised) {
    sprintf(key, "%s %s %d", fieldType.c_str(), moType.c_str(), selectedMO);
  } else {
    sprintf(key, "%s", fieldType.c_str() );
  }

  bool doComputation = false;

  Fukui::Kind fukuiKind;
  const bool deformation = fieldType == DEFORMATION_FIELD_TYPE;
  const bool fieldView = fieldType == ELF_FIELD_TYPE ||
                         fieldType == LOL_FIELD_TYPE ||
                         fieldType == NCI_FIELD_TYPE || deformation ||
                         Fukui::kindOf(fieldType, fukuiKind);

  SingleGrid *grid = cvsg->getMOGrid(key);
  if (grid == 0) {
    doComputation = true;
    grid = new SingleGrid();
    grid->name(key);
  } else {
    //  The name says nothing of the box or the resolution, so compare with
    //  the grid this request would compute.
    SingleGrid wanted;
    unsigned long gridRes = 0;
    float xDelta, yDelta, zDelta;
    setGrid(&wanted,gridRes,xDelta,yDelta,zDelta);
    refineGrid(&wanted, fieldType);
    doComputation = !grid->compare(&wanted);
  }

  //  Why nothing is drawn.  The current grid is still the previous orbital,
  //  so the caller has to know; and an unfilled grid left in the cache would
  //  be "found" by the next Compute and reported as a zero orbital.
  auto refuse = [&](const string& why) {
    cerr << "MO: " << fieldType << ": " << why << endl;
    getParameter("FieldFailed")->setInteger(1);
    getParameter("FieldComplaint")->setString(why);
    cvsg->removeMOGrid(key);
    return false;
  };

  if (doComputation && fieldView) {
    //  Computed into a grid of its own and published only on success: a
    //  cancelled recompute at a higher resolution must not leave the cached
    //  grid with new dimensions on its old, smaller arrays.
    SingleGrid *fresh = new SingleGrid();
    fresh->name(key);
    unsigned long gridRes = 0;
    float xDelta, yDelta, zDelta;
    setGrid(fresh,gridRes,xDelta,yDelta,zDelta);
    refineGrid(fresh, fieldType);
    fresh->type(fieldType);
    bool failed = false;
    const bool done = computeFieldView(fresh, fieldType, &failed,
                                       cvsg->getFragment());
    if (!done || failed) {
      delete fresh;
      getParameter("FieldFailed")->setInteger(1);
      if (!done) throw CancelException(WHERE);
      return false;
    }
    if (grid != 0) {
      cvsg->removeMOGrid(key);
      if (cvsg->getCurrentGrid() != grid) delete grid;
    }
    cvsg->addMOGrid(fresh);
    cvsg->setCurrentGrid(fresh);
    return true;
  }
  if (!doComputation) {
    //  A valid cached grid is a success: repeating "field elf" must work.
    cvsg->setCurrentGrid(grid);
    return true;
  }

  if (doComputation) {
    // Create new grid and add it to the cache right away.  Once only: a
    // second entry would survive the removal after a cancel, half filled.
    cvsg->removeMOGrid(key);
    cvsg->addMOGrid(grid);

    int idxField = 0;
    unsigned long gridRes = 0;
    float xDelta, yDelta, zDelta;

    // Initialize new grid
    setGrid(grid,gridRes,xDelta,yDelta,zDelta);
    grid->type(fieldType);

    //  Either ESP type is an ordinary density surface that is then
    //  coloured, so both take the whole density path and add a step at
    //  the end; they differ only in how the potential is obtained.
    bool wantEspCharges = (fieldType==ESP_CHARGES_FIELD_TYPE);
    bool wantEsp = (fieldType==ESP_FIELD_TYPE) || wantEspCharges;
    bool doingDensity = (fieldType=="Density" || wantEsp);
    bool doingSpinDensity = (fieldType=="Spin Density");

    // Alloc the field.  Use the local field variable as short-hand 
    // and to reduce pointer dereferencing. 
    grid->setFieldData(makeField(gridRes));
    float *field = grid->fieldData();

    // For the density, we need to have at least one other field to hold
    // temporary results.
    float *density = (float*)0;
    float *fieldBeta = (float*)0;

    IPropCalculation *calc = getCalculation();
    INTERNALEXCEPTION(calc, "No calculation object!");

    ICalculation *escalc = dynamic_cast<ICalculation*>(calc);
    INTERNALEXCEPTION(escalc, "Cannot down cast to ICalucation");

    // Use this for checking if we should bail on the computation
    bool interrupted = false ;

    if (calc != 0) 
    {
      ret = true;

      const JCode *code = escalc->application();
      INTERNALEXCEPTION(escalc, "No code - will be crashing...");

/* WHAT?? */
      // copy fragment so we can  overwrite with the coordinates for the
      // appropriate step.
      const SGFragment *sgfrag = cvsg->getFragment();

      // The calculation is dependent on the atoms' coordinates
      unsigned long  numAtoms    = sgfrag->numAtoms();
      double*  atomCoords  = sgfrag->coordinates();

      // Get MOs and orbital occupation values
      PropTable *moCoefs = (PropTable*) calc->getProperty(localised ? "LOCMO" : "MO");

      // ORBOCC may not be available but its only needed for
      // density calc anyway.
      PropVector *orbOcc = (PropVector*) calc->getProperty("ORBOCC");
      vector<double> occ ;
      if (orbOcc) occ = orbOcc->values();

      // Find out if we have a UHF calculation.  If we do,
      // Get Beta MOs and orbital occupation values
      PropTable *moCoefsBeta = (PropTable*) calc->getProperty("MOBETA");
      bool uhfCalc = (moCoefsBeta != (PropTable*)0);
      PropVector *orbOccBeta = 0;
      vector <double> occBeta;
      if (uhfCalc && (doingDensity||doingSpinDensity)) {
        orbOccBeta = (PropVector*) calc->getProperty("ORBOCCBETA");
        if (orbOccBeta) occBeta = orbOccBeta->values();
      } else if (moType == "beta") {
        // If we are doing UHF and a BETA orbital has been chosen,
        // change the default values to the beta ones. - TLW
        moCoefs = (PropTable*) calc->getProperty(localised ? "LOCMOBETA" : "MOBETA");
        if (!localised) {
          orbOcc = (PropVector*) calc->getProperty("ORBOCCBETA");
          if (orbOcc) occ = orbOcc->values();
        }
      }

      ///////////////////////////////////////////////////////////////////////
      // NWChem can return fewer MOs, MO energies, ... than the number of
      // basis functions if the basis is somehow redundant.  In this case,
      // the number of basis functions is still the full size, but the number
      // of MOs is less than the number of orbitals.  So we get the number
      // of MOs from the number of energies returned, not the row dimension
      // of the MO Coefficient matrix.  The latter will be the wrong size,
      // since the Perl parse script does not have this information
      ///////////////////////////////////////////////////////////////////////

      // Figure out which molecular orbitals to compute
      unsigned long startMO = 0, endMO = 0;
      //  Tested through the flags, not the field type string: an ESP
      //  surface IS a density surface, and comparing the literal names
      //  here left it with no MO range, no density array, and a null
      //  dereference on the first grid point.
      if (doingDensity || doingSpinDensity) {
        //  Up to the highest orbital that holds electrons in either spin:
        //  one below it may be empty.
        if (uhfCalc) {
          occ.resize(std::max(occ.size(), occBeta.size()), 0.0);
          occBeta.resize(occ.size(), 0.0);
        }
        size_t filled = 0;
        for (size_t i = 0; i < occ.size(); i++)
          if (occ[i] > 0.0 || (uhfCalc && occBeta[i] > 0.0)) filled = i + 1;
        if (orbOcc == 0 || (uhfCalc && orbOccBeta == 0) || filled == 0) {
          return refuse("this needs the occupations of the orbitals, "
                        "which this calculation does not have");
        }
        endMO = filled - 1;

        density = makeField(gridRes);

        if (uhfCalc) fieldBeta = makeField(gridRes);
      } else  // This is an MO calculation.
        endMO = startMO = selectedMO - 1;  

#if (!defined(INSTALL) && defined(DEBUG))
      cout << "endMO is " << endMO << endl;
#endif

      //=========================================================
      // Get basis set config info for this calculation:
      //=========================================================
      TGBSConfig *gbsConfig = escalc->gbsConfig();

      //  A semiempirical code never writes a basis set, so there is
      //  nothing for gbsConfig() to return; rebuild one from the Slater
      //  exponents the code did report.  Null stays null, and the guard
      //  below then declines to render rather than rendering wrongly.
      if (gbsConfig == (TGBSConfig *)0 || gbsConfig->empty()) {
        TGBSConfig *slater = ICalcUtils::slaterBasisConfig(calc);
        if (slater == (TGBSConfig *)0) slater = MoAoBasis::printedBasis(escalc);
        if (slater != (TGBSConfig *)0) {
          delete gbsConfig;
          gbsConfig = slater;
        }
      }

      //  Checked here rather than at the guard further down: coordsys()
      //  is read before it, so a missing basis used to be a null
      //  dereference and not the clean refusal it was written to be.
      if (gbsConfig == (TGBSConfig *)0)
        return refuse("this calculation has no basis set");
      ICalcUtils::applyCodeContraction(calc, gbsConfig);

      //  An output made without part of the basis ECCE now completes from
      //  its library (a Gaussian deck written out explicitly by an ECCE
      //  that saved 6-31G* without its d shell) has fewer functions than
      //  the completed basis.  If the basis as stored has the output's
      //  number, that is the basis the run used: draw with it, and say so.
      if (moCoefs != 0) {
        vector<string> symbols;
        vector<TAtm*> *fragAtoms = sgfrag->atoms();
        if (fragAtoms != 0) {
          for (size_t ii = 0; ii < fragAtoms->size(); ii++)
            symbols.push_back((*fragAtoms)[ii]->atomicSymbol());
          delete fragAtoms;
        }
        int sph = 0, cart = 0;
        countFunctions(gbsConfig, symbols, sph, cart);
        const int width = moCoefs->columns();
        if (width != sph && width != cart) {
          TGBSConfig *stored = escalc->gbsConfigAsStored();
          int storedSph = 0, storedCart = 0;
          if (stored != 0 && !stored->empty())
            countFunctions(stored, symbols, storedSph, storedCart);
          if (width == storedSph || width == storedCart) {
            getParameter("FallbackFrom")->setInteger(
                gbsConfig->coordsys() == TGaussianBasisSet::Cartesian ? cart
                                                                      : sph);
            getParameter("FallbackWidth")->setInteger(width);
            cerr << "MO: coefficient width " << width << " matches the "
                 << "basis as stored, not the completed one" << endl;
            delete gbsConfig;
            gbsConfig = stored;
            ICalcUtils::applyCodeContraction(calc, gbsConfig);
          } else {
            delete stored;
          }
        }
      }

      //  MOAOORDER-marked calcs (currently ORCA) store MO/MOBETA with
      //  columns in the PARSER's canonical order, not TGBSConfig's own --
      //  see MoAoOrder.H. unique_ptr so the possible new copy is freed on
      //  every return path out of this scope, never the cached property
      //  itself.
      vector<string> moAoAtomSymbols;
      {
        vector<TAtm*> *moAoAtoms = sgfrag->atoms();
        if (moAoAtoms != 0) {
          for (size_t ii = 0; ii < moAoAtoms->size(); ii++)
            moAoAtomSymbols.push_back((*moAoAtoms)[ii]->atomicSymbol());
        }
      }
      std::unique_ptr<PropTable> moCoefsOwned, moCoefsBetaOwned;
      {
        PropTable *reordered = MoAoOrder::reorderToNative(
            moCoefs, calc, moAoAtomSymbols, gbsConfig);
        if (reordered != moCoefs) { moCoefsOwned.reset(reordered); moCoefs = reordered; }
      }
      if (moCoefsBeta != 0 && moCoefsBeta != moCoefs) {
        PropTable *reordered = MoAoOrder::reorderToNative(
            moCoefsBeta, calc, moAoAtomSymbols, gbsConfig);
        if (reordered != moCoefsBeta) {
          moCoefsBetaOwned.reset(reordered); moCoefsBeta = reordered;
        }
      } else if (moCoefsBeta == moCoefs) {
        // Same underlying property (moType=="beta" reassigned moCoefs to
        // MOBETA above) -- already reordered via moCoefs, do not do it twice.
        moCoefsBeta = moCoefs;
      }

      // Assign order based on the "code dependence"
      // This is currently done by getting the angle function orders
      // from the .edml file corresponding to the code for this
      // calculation.
      const JCode *jcode = CodeFactory::lookup(codename.c_str());
      EE_RT_ASSERT(jcode, EE_FATAL, "Unrecognized code");
      TGBSAngFunc *angfunc = jcode->getAngFunc(gbsConfig->coordsys());
      int maxShell = angfunc->maxShells();
#if 000
      int i, cshell[5];
      for (i = 0; i<maxShell; i++) {
        cshell[i] = angfunc->numFuncs(i);
      }
#endif

      ////////////////////////////////////////////////////////////////////////
      // shell lengths are 2l+1 for spherical and (l+1)(l+2)/2 for Cartesian
      // Also set the beginning value of the shells - TLW
      ////////////////////////////////////////////////////////////////////////

      const char *shells[] = {"s","p","d","f","g","h","i"};

      int length_shell[7] = { 1, 3, 5, 7, 9, 11, 13 };
      if (gbsConfig->coordsys() == TGaussianBasisSet::Cartesian) {
        length_shell[2] = 6;    length_shell[3] = 10;
        length_shell[4] = 15;   length_shell[5] = 21;
        length_shell[6] = 28;
      }

      //  THE COEFFICIENTS, NOT THE RECORDED CONFIG, DECIDE THE CONVENTION.
      //  gbsConfig->coordsys() says what the user picked; the code may
      //  have used something else -- ORCA is spherical-only whatever is
      //  recorded.  Trusting it walked every d shell as six functions
      //  where five are stored, reading past the end of each MO row
      //  (thousands of PropTable out-of-bounds assertions per surface)
      //  and misaligning every coefficient after the first d shell, so
      //  the surface drawn was not the orbital.  MoDiagramPanel's
      //  computeFullGroupLabels() already chooses by width the same way.
      if (moCoefs != 0 && gbsConfig != 0) {
        vector<EspBasisFunction> probe;
        const bool built =
          buildEspBasis(sgfrag, gbsConfig, code, angfunc, maxShell,
                        length_shell, probe);
        const int recordedWidth = built ? (int)probe.size() : 0;
        const bool asRecorded =
          built && recordedWidth == moCoefs->columns();
        if (!asRecorded) {
          const bool wasCart =
            (gbsConfig->coordsys() == TGaussianBasisSet::Cartesian);
          TGBSAngFunc *other = jcode->getAngFunc(wasCart ?
              TGaussianBasisSet::Spherical : TGaussianBasisSet::Cartesian);
          int otherLen[7] = { 1, 3, 5, 7, 9, 11, 13 };
          if (!wasCart) {
            otherLen[2] = 6;  otherLen[3] = 10; otherLen[4] = 15;
            otherLen[5] = 21; otherLen[6] = 28;
          }
          probe.clear();
          if (other != 0 &&
              buildEspBasis(sgfrag, gbsConfig, code, other,
                            other->maxShells(), otherLen, probe) &&
              (int)probe.size() == moCoefs->columns()) {
            delete angfunc;
            angfunc = other;
            maxShell = other->maxShells();
            for (int k = 0; k < 7; k++) length_shell[k] = otherLen[k];
            cerr << "MO: coefficient width " << moCoefs->columns()
                 << " matches the " << (wasCart ? "spherical" : "Cartesian")
                 << " basis, not the recorded one" << endl;
          } else {
            delete other;
            cerr << "MO: coefficient width " << moCoefs->columns()
                 << " matches neither basis convention -- not drawing"
                 << endl;
            getParameter("CoefWidth")->setInteger(moCoefs->columns());
            getParameter("BasisWidth")->setInteger(recordedWidth);
            getParameter("FieldComplaint")->setString(
                "the orbital coefficients do not fit the basis set");
            //  Not cached: an empty grid under this key would be "found"
            //  by the next Compute and reported as a zero orbital.
            cvsg->removeMOGrid(key);
            delete angfunc;
            return false;
          }
        }
      }
      if (moCoefs == 0 || (long)endMO >= (long)moCoefs->rows()) {
        delete angfunc;
        return refuse("orbital " + std::to_string(endMO+1) + " requested, " +
                      std::to_string(moCoefs ? moCoefs->rows() : 0) + " stored");
      }

      unsigned long ialpha;

      // Shouldn't be here if we don't have one of these.
      if (gbsConfig != (TGBSConfig *)0) {


        // Get the atom list
        vector<TAtm*> *atoms = sgfrag->atoms();

        // The "% complete" feedback slider is updated on a per atom
        // fashion.
        // This should be redone on a finer scale in the future.
        // Hugh, is this your comment?  If so what did you have in mind?
        //  When a potential follows, the field is only HALF the work,
        //  so it reports over half the bar.  The dialog is created with
        //  wxPD_AUTO_HIDE: letting this phase reach 100 makes it vanish
        //  and the potential then computes for half a minute with
        //  nothing on screen, which is what "the progress bar finishes
        //  way before anything displays" was.
        const double span = wantEsp ? 50.0 : 100.0;

        p_percentFraction = span/numAtoms;

        bool moupdates = doingDensity || doingSpinDensity;
        if (moupdates) p_percentFraction = span/(endMO+1);

        string atomID;

        //  A results.h5 that passed its checks gives the orbitals in the
        //  canonical order with its own basis, as the Density Map and
        //  ecce-density-field read them; the walk below is the fallback.
        //  ECCE_SURFACE_PROPS=1 forces the walk (tests compare the two).
        DensityPlane::Evaluator ev;
        const bool given = p_given && fieldType == "MO" &&
                           p_given->size() == gridRes;
        const bool fromH5 = given ||
                            (!localised && !getenv("ECCE_SURFACE_PROPS") &&
                             ev.build(calc, sgfrag) && ev.fromResults);
        if (given) {
          std::copy(p_given->begin(), p_given->end(), field);
        } else if (fromH5) {
          const int kind = doingDensity ? 0 : doingSpinDensity ? 1 : 2;
          interrupted = !fillFromEvaluator(ev, grid,
                                           kind == 2 ? field : density, kind,
                                           selectedMO, moType == "beta",
                                           p_monitor, fieldType);
        }

        // Loop over the MOs
        for (unsigned long idxMO = startMO; !fromH5 && idxMO <= endMO;
             idxMO++) {
#if (!defined(INSTALL) && defined(DEBUG))
          cout << "idxMO is " << idxMO << endl;
#endif
          //Experimental - only update for each MO 
          if (moupdates) {
            interrupted = squareCheckInterrupt
              (fieldType.c_str(), endMO+1,idxMO+1);

            if (interrupted) {
              zeroField(field,gridRes);
              break;
            }
          }

          zeroField(field,gridRes);
          if (uhfCalc && (doingDensity||doingSpinDensity))
            zeroField(fieldBeta,gridRes);

          //=========================================================
          // Look at basis set for this calculation
          //=========================================================


          unsigned long idxCoef = 0;
          unsigned long idxAtomCoord = 0;

          /////////////////////////////////////////////////////////////
          // -- Loop - over atoms
          /////////////////////////////////////////////////////////////
          int i_basis_func = 0;
          for (unsigned long idxAtom=0; 
              idxAtom<numAtoms && !interrupted; idxAtom++) {
            // Get the symbol - it'll come in handy in many places
            atomID = (*atoms)[idxAtom]->atomicSymbol();
#if (!defined(INSTALL) && defined(DEBUG))
            cout << "MO atom: "<<atomID<<"("<<idxAtom+1<<")"<<endl;
#endif

            /**
             * skip atom if it is a fixed point charge
             */
            if ((*atoms)[idxAtom]->getBehaviorType() == TAtm::POINT) {
              idxAtomCoord+=3;
              continue;
            }

            // make a list of GBS pointers for the current atom
            vector <const TGaussianBasisSet*> gbslist = 
              gbsConfig->getGBSList(atomID);

#if (!defined(INSTALL) && defined(DEBUG))
            // Print out exponents and coefficients in basis
            for (int n_gbs = 0; n_gbs<gbslist.size(); n_gbs++) {
              for (unsigned long n_ics=0; 
                  n_ics<gbslist[n_gbs]->num_contracted_sets(atomID.c_str()); n_ics++)  {
                Contraction_ *cont_tmp = gbslist[n_gbs]->getContraction(atomID.c_str(),n_ics);
                vector<double> n_alpha =
                  gbslist[n_gbs]->exponents(atomID.c_str(),n_ics);
                int nAlpha = n_alpha.size();

                vector<TGaussianBasisSet::AngularMomentum> nFuncTypes = 
                  gbslist[n_gbs]->func_types(atomID.c_str(),n_ics);
                int n_FuncTypes = nFuncTypes.size();
                for (int ncol=0; ncol<n_FuncTypes; ncol++) {
                  for (int nalpha=0; nalpha<nAlpha; nalpha++) {
                    cout << "Exponent: "<<n_alpha[nalpha]<<" Contraction coefficient: "
                      <<cont_tmp->coefficient(nalpha,ncol)<<endl;
                  }
                }
              }
            }
#endif
            // Do the normalization step
            vector <TGaussianBasisSet*> normalized = 
              normalize(atomID, gbslist, *gbsConfig, code);

            /////////////////////////////////////////////////////////////
            // Loop over basis sets on current atom (orbital, polarization,.)
            /////////////////////////////////////////////////////////////
            int gbsSize = normalized.size() ;
            for(int gbs_index = 0; gbs_index < gbsSize; gbs_index++) {
              const TGaussianBasisSet* gbs = normalized[gbs_index];

              int numContractedSets = 
                gbs->num_contracted_sets(atomID.c_str());

              // For each contracted basis set:
              for (unsigned long ics=0; 
                  ics<numContractedSets && !interrupted; ics++) 
              {
                vector<double> alpha = gbs->exponents(atomID.c_str(),ics);
                int numAlpha = alpha.size();

                // funcTypes: rf. ChemTypes.h enum: s_shell,p_shell, etc.
                vector<TGaussianBasisSet::AngularMomentum> funcTypes = 
                  gbs->func_types(atomID.c_str(),ics);
                int numFuncTypes = funcTypes.size();
                Contraction_ *cont=gbs->getContraction(atomID.c_str(),ics);

                ///////////
                // For each orbital in the contracted set:
                ///////////
                for (int icol=0; icol<numFuncTypes; icol++) {
#if (!defined(INSTALL) && defined(DEBUG))
                  cout << "inside the icol loop with icol of " << icol << endl;
#endif

                  int shell_type = funcTypes[icol];

                  // In this case update more frequently
                  if (!moupdates) {
                    interrupted = moCheckInterrupt
                      (fieldType.c_str(),atomID.c_str(),
                       shells[shell_type],
                       idxAtom,numAtoms,idxMO+1);

                    if (interrupted) {
                      zeroField(field,gridRes);
                      break;
                    }
                  }

                  // Take care of not handling sphericals
                  if (shell_type > maxShell-1) {
                    idxCoef += length_shell[shell_type];
                    continue;
                  }

#if (!defined(INSTALL) && defined(DEBUG))
                  // Get constant information for the given shell
                  double NormFactor = getNormFactor(shell_type);
                  double alphapow = getalphapow(shell_type);
                  cout << "NormFactor and alphapow are " << NormFactor << " " <<
                    alphapow << endl;
#endif

                  //  Both spins are added below, so either may need the shell.
                  const bool bothSpins = uhfCalc && (doingDensity || doingSpinDensity);
                  double maxCoef = 0.0;
                  for (int moidx=idxCoef; 
                      moidx<(idxCoef+length_shell[shell_type]); 
                      moidx++) {
                    maxCoef = MAX
                      ( fabs(moCoefs->value(idxMO,moidx)), maxCoef);
                    if (bothSpins)
                      maxCoef = MAX
                        ( fabs(moCoefsBeta->value(idxMO,moidx)), maxCoef);
                  }

                  // Only compute contributions from shells whose maximum
                  // coefficient is greater than the cutoff. Otherwise, skip the
                  // shell
                  if (maxCoef > coefCutoff) {
#if (!defined(INSTALL) && defined(DEBUG))
                    cout << "Ready to start calculating on the grid" << endl;
#endif
                    // Calculate over the grid points
                    // It would be somewhat useful to move this xrel...zrel
                    // stuff out to the outer atom loop and store the
                    // values.
                    double atob = 1/0.52917724924; 
                    idxField = 0; 
                    double radialPart = 0.0;
                    double alphar = 0.0;
#if (!defined(INSTALL) && defined(DEBUG))
                    if (idxCoef==0) {
                      cout << "origin_x: "<<grid->origin()[0]<<endl;
                      cout << "origin_y: "<<grid->origin()[1]<<endl;
                      cout << "origin_z: "<<grid->origin()[2]<<endl;
                      cout << "corner_x: "<<grid->corner()[0]<<endl;
                      cout << "corner_y: "<<grid->corner()[1]<<endl;
                      cout << "corner_z: "<<grid->corner()[2]<<endl;
                      cout << "grid_x: "<<grid->dimensions()[0]<<" delta_x: "<<xDelta<<endl;
                      cout << "grid_y: "<<grid->dimensions()[1]<<" delta_y: "<<yDelta<<endl;
                      cout << "grid_z: "<<grid->dimensions()[2]<<" delta_z: "<<zDelta<<endl;
                    }
#endif
                    for (idz=0; idz<grid->dimensions()[2]; idz++) { 
                      zval = grid->origin()[2] + idz*zDelta; 
                      zrel = zval - atomCoords[idxAtomCoord+2]; 
                      zrel = zrel * atob;
                      zrel2 = zrel * zrel; 
                      for (idy=0; idy<grid->dimensions()[1]; idy++) { 
                        yval = grid->origin()[1] + idy*yDelta; 
                        yrel = yval - atomCoords[idxAtomCoord+1]; 
                        yrel = yrel * atob;
                        yrel2 = yrel * yrel; 
                        for (idx=0; idx<grid->dimensions()[0]; idx++) { 
                          xval = grid->origin()[0] + idx*xDelta; 
                          xrel = xval - atomCoords[idxAtomCoord]; 
                          xrel = xrel * atob;
                          xrel2 = xrel * xrel;
                          // Compute R^2
                          rr = xrel2 + yrel2 + zrel2; 

                          // Calculate the radial part for the shell.
                          // Check argument of exponent first and don't
                          // bother to evaluate exponential function if
                          // value is going to be too small (Using 10e-30
                          // for now). Might want to eventually extend this
                          // to account for angular momentum prefactors.
                          radialPart = 0.0;
                          for (ialpha=0; ialpha<numAlpha; ialpha++) {
                            alphar = alpha[ialpha]*rr;
                            if (alphar < 70.) {
                              radialPart += cont->coefficient(ialpha,icol) * 
                                exp(-alphar);
                            } 
#if (!defined(INSTALL) && defined(DEBUG))
                            if (idx==0 && idy == 0 && idz ==0) {
                              cout << "Exponent: "<<alpha[ialpha]<<" Contraction coefficient: "
                                <<cont->coefficient(ialpha,icol)<<" Shell length: "
                                <<length_shell[shell_type]<<endl;
                            }
#endif
                          }


                          // Get angular part and put into the field
                          // This runs over the degeneracy of the shell.
                          // This will be different for sphericals, but currently
                          // works for cartesians. - TLW

                          for (int deg=0;deg<length_shell[shell_type];
                              deg++,idxCoef++) {
                            double angularPart;
                            if (shell_type < maxShell) {
                              angularPart = angfunc->evaluateAMFunc(shell_type,
                                  deg, xrel, yrel, zrel);
                              // have to do a bit more normalization for special cases
                              double oddNormalize = 
                                getoddNormalize(shell_type, deg, angfunc);
                              angularPart *= oddNormalize;
                            } else {
                              angularPart = 0.0;
                            }

                            // Now contract with MO coefficients
                            float contrib;
#if (!defined(INSTALL) && defined(DEBUG))
                            if (idxField == 62) {
                              cout << "MOcoef, radialPart, angularPart " <<
                                moCoefs->value(idxMO,idxCoef) << " " <<
                                radialPart << " " << angularPart << endl;
                            }
                            if (idx==0 && idy == 0 && idz ==0) {
                              i_basis_func++;
                              cout << "     MO["<<i_basis_func<<"] coef: "
                                << moCoefs->value(idxMO,idxCoef)<<endl;
                            }
#endif
#if (!defined(INSTALL) && defined(DEBUG))
                            if (idx==22 && idy == 22 && idz ==20) {
                              i_basis_func++;
                              if (fabs(radialPart*angularPart) > 1.0e-6) {
                                cout << " Contrib["<<i_basis_func<<"]: "
                                  << radialPart*angularPart<< " angular: "<< angularPart<<
                                  " radial: "<< radialPart<< endl;
                              }
                            }
#endif

                            contrib = moCoefs->value(idxMO,idxCoef) * radialPart *
                              angularPart;
                            field[idxField] += contrib;
                            if (bothSpins) {
                              contrib = moCoefsBeta->value(idxMO,idxCoef) * 
                                radialPart * angularPart;
                              fieldBeta[idxField] += contrib;
                            }

                          } // for deg

                          idxCoef -= length_shell[shell_type];    
                          idxField++;
                        }   // x grid
                      }     // y grid
                    }       // z grid
                  }         // if cutoff
                  else {
                             i_basis_func += length_shell[shell_type];
                  }
#if (!defined(INSTALL) && defined(DEBUG))
                  cout << "at the end of the grid" << endl;
#endif
                  idxCoef += length_shell[shell_type];    

                }  // end  icol < numFuncTypes
              }  // end  ics < numContractedSets
            } // end for gbs_index < normalized.size()

            idxAtomCoord+=3;

            // clean up all our pointers
            for (int g = 0; g < gbsSize; g++)
              delete normalized[g] ;

          } // end for (idxAtom...


          // The above gets the MO on the grid. Now we have to handle the
          // the squaring of the MO to get the density if appropriate.
          if (doingDensity) {
            double occnum = occ[idxMO];
            for (idxField=0; idxField<gridRes; idxField++) 
              density[idxField] += 
                occnum * field[idxField] * field[idxField];
            if (uhfCalc) {
              occnum = occBeta[idxMO];
              for (idxField=0; idxField<gridRes; idxField++) 
                density[idxField] += occnum * fieldBeta[idxField] *
                  fieldBeta[idxField];
            }
          } else if (doingSpinDensity) {
            //  Restricted open shell has one set of MOs: the singly
            //  occupied ones carry the spin, a doubly occupied one none.
            double occnum = occ[idxMO];
            if (!uhfCalc) occnum = occnum <= 1.0 ? occnum : 2.0 - occnum;
            for (idxField=0; idxField<gridRes; idxField++)
              density[idxField] +=
                occnum * field[idxField] * field[idxField];
            if (uhfCalc) {
              occnum = occBeta[idxMO];
              for (idxField=0; idxField<gridRes; idxField++)
                density[idxField] -= occnum * fieldBeta[idxField] *
                  fieldBeta[idxField];
            }
          }  // if (doingDensity)
        }  // end for (idxMO...
        //  atoms is NOT deleted here either, for the same reason as
        //  angfunc below: Fragment::atoms() hands back a NEWLY
        //  ALLOCATED vector that the caller owns, and the ESP block
        //  further down still reads it.  Deleting it here left both ESP
        //  paths holding a dangling pointer -- which showed up as an
        //  atom count of 18446744071472107968, a negative number read
        //  as unsigned.
        //
        //  This is the second thing in this one cleanup block that the
        //  ESP work outlived.  Finding the first should have prompted
        //  checking the rest of it.
        //
        //  NOT deleted here.  The exact ESP walks the basis again after
        //  the field is built and needs the angular functions to do it,
        //  so deleting at this point handed buildEspBasis() a dangling
        //  pointer and took the viewer down inside it -- before it could
        //  print anything, which is what made the crash look like it
        //  was in the colour rendering.  Deleted at the end of the
        //  block instead, once nothing else can want it.

        // move the density over to the expected field
        if (doingDensity || doingSpinDensity) {
          for (idxField=0; idxField<gridRes; idxField++)  {
            field[idxField] = density[idxField];
          }
        }

        if (!interrupted) {

          grid->findMinMax();
          grid->absFieldMax(grid->fieldMax());
          computeFieldValue(field,gridRes,xDelta,yDelta,zDelta);

          //  Colour the density surface by the electrostatic potential.
          //  Computed here, on the same grid, because the surface the
          //  colour belongs to is the one just built, and -- for the
          //  exact potential -- because that density is what the
          //  flattened basis is checked against.
          if (wantEsp) {
            bool haveEsp = false;
            ESP_LOG << "ESP: field type '" << fieldType << "', "
                 << (wantEspCharges ? "point-charge" : "canonical")
                 << " path, grid " << gridRes << " points" << endl;

            if (!wantEspCharges) {
              vector<EspBasisFunction> espBasis;
              const bool built = buildEspBasis(sgfrag, gbsConfig, code,
                                               angfunc, maxShell,
                                               length_shell, espBasis);
              if (!built || espDebug())
                cerr << "ESP: basis walk " << (built ? "ok" : "FAILED")
                   << ", " << espBasis.size() << " functions" << endl;
              if (built) {
                interrupted = !computeEspExact(grid, atoms, espBasis,
                                               moCoefs, occ,
                                               uhfCalc ? moCoefsBeta : 0,
                                               occBeta, field, gridRes,
                                               xDelta, yDelta, zDelta);
                haveEsp = !interrupted &&
                          (grid->colorFieldData() != (float*)0);
              }
              if (!haveEsp && !interrupted) {
                //  The exact potential declined -- a basis it cannot
                //  represent, or the two basis walks disagreeing.  The
                //  point-charge map is still worth showing, and the
                //  field type recorded on the grid says which it is.
                grid->type(ESP_CHARGES_FIELD_TYPE);
              }
            }

            if (!haveEsp && !interrupted) {
              interrupted = !computeEsp(grid, atoms, field, gridRes,
                                        xDelta, yDelta, zDelta);
            }
          }

        } else {
          cvsg->removeMOGrid(grid->name());
        }

        // Do some cleanup
        delete angfunc;
        angfunc = 0;

        delete atoms;
        atoms = 0;

        if (doingDensity || doingSpinDensity) {
          delete [] density;
        }
        if ((doingDensity||doingSpinDensity) && uhfCalc) {
          delete [] fieldBeta;
        }

#if (!defined(INSTALL) && defined(DEBUG))
        // dump grid 
        cout << "new grid structure" << endl;
        int inc = grid->resolution[0];
        cout << "dumping grid " << gridRes << " " << inc;
        for (idx=0; idx<gridRes; idx++) {
          if ((idx % inc) == 0) cout << endl;
          cout << field[idx] << " "; // was %8.6lf w/printf
        }
        cout << endl;
#endif

      } // we have a GBSConfig

    }

    if (interrupted) {
       getParameter("FieldFailed")->setInteger(1);
       throw CancelException(WHERE);
    }
  }

  cvsg->setCurrentGrid(grid);

  return ret;
}


/////////////////////////////////////////////////////////////////////////////
// Description
//   ELF, LOL, NCI, the deformation density and the Fukui functions on the
//   grid the density views use.  Every point stands alone, so the planes are just
//   dealt out to threads as the exact ESP does; only this thread talks to
//   the progress monitor.
/////////////////////////////////////////////////////////////////////////////
bool ComputeMoCmd::computeFieldView(SingleGrid *grid, const string& fieldType,
                                    bool *failed, const Fragment *shown)
{
  *failed = true;
  IPropCalculation *calc = getCalculation();
  DensityPlane::Evaluator ev;
  Fukui::Function fk;
  Fukui::Kind kind = Fukui::PLUS_LUMO;
  const bool fukui = Fukui::kindOf(fieldType, kind);
  const bool deformation = fieldType == DEFORMATION_FIELD_TYPE;
  string why;
  if (calc == 0) why = "no calculation";
  else if (fukui) {
    if (fk.build(kind, calc,
                 Fukui::needsAdded(kind) ? Fukui::addedOf(calc) : 0,
                 Fukui::needsRemoved(kind) ? Fukui::removedOf(calc) : 0, shown))
      getParameter("FieldFact")->setString(fk.orbitalText());
    else why = fk.complaint;
  }
  else if (!ev.build(calc, shown)) why = ev.complaint;
  else if (deformation) ev.subtractFreeAtoms(why);
  if (!why.empty() || (deformation && !ev.isDeformation())) {
    getParameter("FieldComplaint")->setString(why);
    cerr << fieldType << ": " << why << endl;
    return true;
  }

  const int resX = grid->dimensions()[0];
  const int resY = grid->dimensions()[1];
  const int resZ = grid->dimensions()[2];
  const double xStart = grid->origin()[0], yStart = grid->origin()[1],
               zStart = grid->origin()[2];
  const double dx = (grid->corner()[0] - xStart)/(resX - 1);
  const double dy = (grid->corner()[1] - yStart)/(resY - 1);
  const double dz = (grid->corner()[2] - zStart)/(resZ - 1);
  const unsigned long gridRes = (unsigned long)resX*resY*resZ;

  const bool nci = (fieldType == NCI_FIELD_TYPE);
  const bool elf = (fieldType == ELF_FIELD_TYPE);
  float *field = makeField(gridRes);
  float *colour = nci ? new float[gridRes] : 0;

  unsigned nThreads = std::thread::hardware_concurrency();
  if (const char *env = getenv("ECCE_FIELD_THREADS")) {
    const int n = atoi(env);
    if (n > 0) nThreads = n;
  }
  if (nThreads == 0) nThreads = 1;
  if ((int)nThreads > resZ) nThreads = resZ;

  std::atomic<int> nextPlane(0), donePlanes(0);
  std::atomic<bool> stop(false), broke(false);
  auto worker = [&]() {
    try {
      DensityPlane::FieldPoint p;
      for (;;) {
        const int plane = nextPlane.fetch_add(1);
        if (plane >= resZ || stop.load()) return;
        unsigned long idx = (unsigned long)plane*resX*resY;
        for (int j = 0; j < resY; j++)
          for (int i = 0; i < resX; i++, idx++) {
            const double x = xStart + i*dx, y = yStart + j*dy,
                         z = zStart + plane*dz;
            if (fukui) { field[idx] = (float)fk.value(x, y, z); continue; }
            if (deformation) { field[idx] = (float)ev.density(x, y, z); continue; }
            ev.fieldsAt(x, y, z, p);
            if (nci) {
              field[idx] = (float)DensityFields::rdg(p);
              colour[idx] = (float)DensityFields::signL2Rho(p);
            } else {
              //  In the far tail the ratio D/D0 goes to 0 and ELF to 1, a
              //  surface of nothing; left out below the vdW-surface density.
              field[idx] = p.rhoTotal < 1.0e-3 ? 0.0f :
                           (float)(elf ? DensityFields::elf(p)
                                       : DensityFields::lol(p));
            }
          }
        donePlanes.fetch_add(1);
      }
    }
    catch (...) { broke = true; stop = true; }
  };
  std::vector<std::thread> workers;
  try {
    for (unsigned t = 0; t < nThreads; t++) workers.push_back(std::thread(worker));
  }
  catch (...) { broke = true; stop = true; }

  bool interrupted = false;
  char msg[120];
  while (donePlanes.load() < resZ && !stop.load()) {
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    if (p_monitor != 0) {
      const int done = donePlanes.load();
      sprintf(msg, "%s: plane %d of %d", fieldType.c_str(), done, resZ);
      if (p_monitor->isInterrupted(msg, (int)(done*100.0/resZ))) {
        interrupted = true;
        stop = true;
      }
    }
  }
  for (size_t t = 0; t < workers.size(); t++) workers[t].join();

  if (interrupted || broke.load()) {
    delete [] field;
    delete [] colour;
    if (broke.load() && !interrupted)
      cerr << fieldType << ": the computation failed" << endl;
    return !interrupted;
  }

  grid->setFieldData(field);
  grid->findMinMax();
  if (!fukui && !deformation) grid->absFieldMax(grid->fieldMax());
  if (nci) {
    grid->setColorFieldData(colour);
    grid->colorFieldMin(NCI_COLOR_MIN);
    grid->colorFieldMax(NCI_COLOR_MAX);
  }
  *failed = false;
  return true;
}


/////////////////////////////////////////////////////////////////////////////
// Description
//   Set up the initial information for the grid and the resolution variables.  
//   This routine does NOT create the field.
/////////////////////////////////////////////////////////////////////////////
void ComputeMoCmd::setGrid(SingleGrid *grid, unsigned long& gridRes, 
                           float& xDelta, float& yDelta, float& zDelta)
{
   int resX = getParameter("resX")->getInteger();
   int resY = getParameter("resY")->getInteger();
   int resZ = getParameter("resZ")->getInteger();

   double xStart = getParameter("fromX")->getDouble();
   double yStart = getParameter("fromY")->getDouble();
   double zStart = getParameter("fromZ")->getDouble();

   double xEnd = getParameter("toX")->getDouble();
   double yEnd = getParameter("toY")->getDouble();
   double zEnd = getParameter("toZ")->getDouble();

  //cout << "grid " << resX << " " << resY << " " << resZ << ":" << xStart << " " << yStart << " " << zStart << ":" << xEnd << " " << yEnd << " " << zEnd << endl;
   grid->dimensions()[0] = resX;
   grid->dimensions()[1] = resY;
   grid->dimensions()[2] = resZ;
   grid->origin()[0] = xStart;
   grid->origin()[1] = yStart;
   grid->origin()[2] = zStart;
   grid->corner()[0] = xEnd;
   grid->corner()[1] = yEnd;
   grid->corner()[2] = zEnd;
   gridRes = grid->dimensions()[0] *
      grid->dimensions()[1] *
      grid->dimensions()[2];

   // Compute deltas based on bounding box and resolution
   xDelta = (grid->corner()[0]-grid->origin()[0])/(grid->dimensions()[0]-1);
   yDelta = (grid->corner()[1]-grid->origin()[1])/(grid->dimensions()[1]-1);
   zDelta = (grid->corner()[2]-grid->origin()[2])/(grid->dimensions()[2]-1);

}

/**
 * The points a view needs beyond the requested ones; also what the cached
 * grid is compared with.
 */
void ComputeMoCmd::refineGrid(SingleGrid *grid, const string& fieldType)
{
  //  An NCI region is thin: s falls below 0.5 only within about 0.1 A of the
  //  critical point of a hydrogen bond, so the grid the Density views use
  //  (0.2 A) misses it.  ELF and LOL change between shells, which that grid
  //  cannot follow either (torn surfaces), and a deformation density changes
  //  sign close to the nuclei.  Refine to 0.1 A, but not past a few million
  //  points.  The Fukui functions are smooth where they are drawn.
  if (fieldType != NCI_FIELD_TYPE && fieldType != ELF_FIELD_TYPE &&
      fieldType != LOL_FIELD_TYPE && fieldType != DEFORMATION_FIELD_TYPE)
    return;
  double want = 0.1;
  if (const char *env = getenv("ECCE_NCI_SPACING")) want = atof(env);
  double len[3], points = 1.0;
  for (int k = 0; k < 3; k++) {
    len[k] = grid->corner()[k] - grid->origin()[k];
    points *= len[k]/want + 1.0;
  }
  if (points > 6.0e6) want *= pow(points/6.0e6, 1.0/3.0);
  for (int k = 0; k < 3; k++) {
    const int n = (int)ceil(len[k]/want) + 1;
    if (n > grid->dimensions()[k]) grid->dimensions()[k] = n;
  }
}

/////////////////////////////////////////////////////////////////////////////
// Description
//   Normalize the atomic basis set coefficients.
//
// MOVED to BasisFlatten::normalize() (tdat, no wx/viz dependency) so
// the MO symmetry projection (SymmetryAnalysis, #147/#151) shares this
// ONE implementation rather than a second copy.  This forwards.
/////////////////////////////////////////////////////////////////////////////

vector <TGaussianBasisSet*> ComputeMoCmd::normalize
(
  string atomID,
  vector <const TGaussianBasisSet*> gbslist,
  TGBSConfig& gbsConfig, // I had to make this non-const, but it should be
  const JCode* code
)
{
  return BasisFlatten::normalize(atomID, gbslist, gbsConfig, code);
}


/**
 *   Get the correct normalization factor for a given shell.
 */
double ComputeMoCmd::getNormFactor(int shell_type)
{
   double ret = 0.0;
   switch ( shell_type ) {
      case TGaussianBasisSet::s_shell:
         ret = sNormFactor;
         break;
      case TGaussianBasisSet::p_shell:
         ret = pNormFactor;
         break;
      case TGaussianBasisSet::d_shell:
         ret = dNormFactor;
         break;
      case TGaussianBasisSet::f_shell:
         ret = fNormFactor;
         break;
      case TGaussianBasisSet::g_shell:
         ret = gNormFactor;
         break;
      case TGaussianBasisSet::h_shell:
         ret = hNormFactor;
         break;
      case TGaussianBasisSet::i_shell:
         ret = gNormFactor;
         break;
      default:
         EE_RT_ASSERT( 0, EE_FATAL,"Unrecognized funcType type");
         break;
   }  // switch
   return ret;
}

/////////////////////////////////////////////////////////////////////////////
// Description
//   Get the correct normalization factor for a given shell.
/////////////////////////////////////////////////////////////////////////////
double ComputeMoCmd::getalphapow(int shell_type)
{
  double ret = 0.0;
  switch ( shell_type ) {
    case TGaussianBasisSet::s_shell:
      ret = 0.75;
      break;
    case TGaussianBasisSet::p_shell:
      ret = 1.25;
      break;
    case TGaussianBasisSet::d_shell:
      ret = 1.75;
      break;
    case TGaussianBasisSet::f_shell:
      ret = 2.25;
      break;
    case TGaussianBasisSet::g_shell:
      ret = 2.75;
      break;
    case TGaussianBasisSet::h_shell:
      ret = 3.25;
      break;
    case TGaussianBasisSet::i_shell:
      ret = 3.75;
      break;
    default:
      EE_RT_ASSERT( 0, EE_FATAL,"Unrecognized funcType type");
      break;
  }  // switch
  return ret;
}

/**
 *  Get the odd angular normalization factor for a given shell and 
 *  angular quantum number.
 */
double ComputeMoCmd::getoddNormalize(
      int shell_type,
      int index,
      TGBSAngFunc *angfunc)
{
  return BasisFlatten::getoddNormalize(shell_type, index, angfunc);
}



/**
 * Scale the colour ramp to the potential ON THE SURFACE.
 *
 * An electrostatic potential map is read on a density isosurface, and
 * that is a thin shell: the values it carries are hundredths of a
 * Hartree per electron.  The volume around it is not thin at all -- it
 * runs from the nuclei, where the potential is thousands, out to empty
 * space, where it is nothing -- so ANY statistic over the whole grid
 * describes a region the viewer never looks at.  A percentile helps and
 * is not enough: with six nuclei in 27000 points, the top two per cent
 * IS the nuclear region, and the range came out at +/- 19.9 when the
 * surface carries about +/- 0.05.
 *
 * So the range is taken over the grid points whose DENSITY is near the
 * isovalue a surface is actually drawn at, which is the shell that will
 * be coloured.  Everything else is ignored however extreme it is.
 */
static void scaleEspToSurface(SingleGrid *grid, const float *density,
                              unsigned long count)
{
  const float *esp = grid->colorFieldData();
  if (esp == 0 || density == 0 || count == 0) return;

  //  The band a density isosurface is drawn in.  MoPanel starts the
  //  isovalue at a quarter of 0.2, so 0.05, and the slider moves it
  //  within roughly an order of magnitude either way.
  const float lo = 0.005f;
  const float hi = 0.30f;

  vector<float> shell;
  for (unsigned long i = 0; i < count; i++) {
    const float d = density[i];
    if (d < lo || d > hi) continue;
    const float v = esp[i];
    if (v != v) continue;
    if (v > 1.0e30f || v < -1.0e30f) continue;
    shell.push_back(v < 0.0f ? -v : v);
  }

  if (shell.size() < 32) {
    cerr << "ESP: only " << shell.size() << " grid points lie near a "
            "density surface; keeping the whole-grid range" << endl;
    return;
  }

  //  Still a percentile within the shell, so one stray point does not
  //  set the scale for the rest.
  const size_t at = (size_t)(0.95*(shell.size() - 1));
  std::nth_element(shell.begin(), shell.begin() + at, shell.end());
  float extreme = shell[at];
  if (!(extreme > 0.0f)) return;

  grid->colorFieldMin(-extreme);
  grid->colorFieldMax(extreme);
  ESP_LOG << "ESP: scaled to the surface shell (" << shell.size()
       << " points), range +/- " << extreme << " Hartree/e" << endl;
}


/**
 * Override the colour range from the environment.
 *
 * ECCE_ESP_RANGE=0.05 scales the ramp to +/- 0.05 Hartree/e whatever
 * the field contains.  A proper control belongs on the panel, but the
 * range is the one thing about an ESP map a user always wants to set --
 * the same molecule is read differently at +/- 0.02 and +/- 0.2 -- and
 * this makes it adjustable without a rebuild in the meantime.
 */
static void applyEspRangeOverride(SingleGrid *grid)
{
  const char *text = getenv("ECCE_ESP_RANGE");
  if (text == 0 || *text == '\0') return;

  const double range = atof(text);
  if (!(range > 0.0)) {
    cerr << "ESP: ignoring ECCE_ESP_RANGE='" << text
         << "'; it must be a positive number." << endl;
    return;
  }
  grid->colorFieldMin(-range);
  grid->colorFieldMax(range);
  ESP_LOG << "ESP: colour range overridden to +/- " << range
       << " Hartree/e by ECCE_ESP_RANGE" << endl;
}


/////////////////////////////////////////////////////////////////////////////
// Description
//   The electrostatic potential on the grid, from the atomic partial
//   charges, for colouring a density surface.
//
//   This is the cheap approximation -- a sum of point charges rather
//   than an integral over the electron density -- which is what
//   Avogadro and the other viewers use for the same picture, and it is
//   fast: a few multiply-adds per grid point per atom, against the
//   density evaluation that has already run and costs far more.  It is
//   still reported through the progress monitor and is still
//   interruptible, so it cannot turn into a silent hang on a large grid.
//
//   The charge source is ESPCHARGE where the calculation has it, since
//   those charges are fitted to reproduce this very potential, and
//   Mulliken charges otherwise.  Mulliken charges are a much cruder
//   basis for a potential map, so which was used is named in the
//   progress message rather than left for the user to guess.
/////////////////////////////////////////////////////////////////////////////
bool ComputeMoCmd::computeEsp(SingleGrid *grid, vector<TAtm*> *atoms,
                              const float *densityField,
                              unsigned long gridRes,
                              float xDelta, float yDelta, float zDelta)
{
  if (grid == 0 || atoms == 0 || atoms->empty()) {
    cerr << "ESP: no grid or no atoms; nothing to colour." << endl;
    return true;
  }

  IPropCalculation *calc = getCalculation();
  if (calc == 0) {
    cerr << "ESP: no calculation; nothing to colour." << endl;
    return true;
  }

  //  Per-atom charges, preferring the fitted ones.
  const unsigned long numAtoms = atoms->size();
  vector<double> charges(numAtoms, 0.0);
  const char *source = 0;

  PropTable *espTable = (PropTable*)calc->getProperty("ESPCHARGE");
  PropVector *espFit = (PropVector*)calc->getProperty("ESPFIT");
  if (espTable != 0 && (unsigned long)espTable->rows() == numAtoms &&
      espTable->columns() >= 1) {
    for (unsigned long a = 0; a < numAtoms; a++) {
      charges[a] = espTable->value((int)a, 0);
    }
    source = "ESP charges";
  } else if (espFit != 0 && (unsigned long)espFit->rows() == numAtoms) {
    // ORCA (CHELPG) and Gaussian (MK/CHELPG/HLY) store the fit this way.
    for (unsigned long a = 0; a < numAtoms; a++) {
      charges[a] = espFit->value((int)a);
    }
    source = "ESP charges";
  } else {
    PropVector *mulliken = (PropVector*)calc->getProperty("MULLIKEN");
    if (mulliken == 0 || (unsigned long)mulliken->rows() != numAtoms) {
      //  Said out loud.  Returning quietly here leaves a surface that
      //  renders perfectly and is all one colour, which looks like a
      //  rendering bug and is not one.
      cerr << "ESP: no usable atomic charges, so the surface is left "
              "uncoloured." << endl;
      cerr << "ESP:   ESPCHARGE "
           << (espTable ? "present" : "absent");
      if (espTable) {
        cerr << " with " << espTable->rows() << " rows and "
             << espTable->columns() << " columns";
      }
      cerr << ", MULLIKEN " << (mulliken ? "present" : "absent");
      if (mulliken) cerr << " with " << mulliken->rows() << " rows";
      cerr << "; the fragment has " << numAtoms << " atoms." << endl;
      return true;
    }
    for (unsigned long a = 0; a < numAtoms; a++) {
      charges[a] = mulliken->value((int)a);
    }
    source = "Mulliken charges";
  }

  const int resX = grid->dimensions()[0];
  const int resY = grid->dimensions()[1];
  const int resZ = grid->dimensions()[2];
  const double xStart = grid->origin()[0];
  const double yStart = grid->origin()[1];
  const double zStart = grid->origin()[2];

  //  Coordinates are Angstrom here and the potential is wanted in
  //  atomic units, as elsewhere in this file.
  const double atob = 1/0.52917724924;

  vector<double> ax(numAtoms), ay(numAtoms), az(numAtoms);
  for (unsigned long a = 0; a < numAtoms; a++) {
    const double *c = (*atoms)[a]->coordinates();
    ax[a] = c[0]*atob;
    ay[a] = c[1]*atob;
    az[a] = c[2]*atob;
  }

  float *esp = new float[gridRes];
  char msg[120];

  unsigned long idx = 0;
  for (int k = 0; k < resZ; k++) {

    if (p_monitor != 0) {
      sprintf(msg, "Electrostatic potential from %s: plane %d of %d",
              source, k+1, resZ);
      if (p_monitor->isInterrupted(msg, 50 + (int)((k+1)*50.0/resZ))) {
        delete [] esp;
        return false;
      }
    }

    const double z = (zStart + k*zDelta)*atob;
    for (int j = 0; j < resY; j++) {
      const double y = (yStart + j*yDelta)*atob;
      for (int i = 0; i < resX; i++) {
        const double x = (xStart + i*xDelta)*atob;

        double v = 0.0;
        for (unsigned long a = 0; a < numAtoms; a++) {
          const double dx = x - ax[a];
          const double dy = y - ay[a];
          const double dz = z - az[a];
          double r = sqrt(dx*dx + dy*dy + dz*dz);
          //  A grid point can land on a nucleus, where the point-charge
          //  potential is infinite.  Clamping keeps one such point from
          //  taking the whole colour range with it -- the ramp is scaled
          //  to the extreme value, so a single infinity would flatten
          //  every real feature to the midpoint.
          if (r < 1.0e-3) r = 1.0e-3;
          v += charges[a]/r;
        }
        esp[idx++] = (float)v;
      }
    }
  }

  grid->setColorFieldData(esp);
  grid->findColorMinMax();
  scaleEspToSurface(grid, densityField, gridRes);
  applyEspRangeOverride(grid);
  if (grid->colorFieldData() == (float*)0) {
    cerr << "ESP: every potential value was NaN or infinite, so the "
            "surface is left uncoloured.  That normally means the "
            "geometry or the grid is bad rather than the charges."
         << endl;
    return true;
  }
  ESP_LOG << "ESP: coloured from " << source << "; range "
       << grid->colorFieldMin() << " to " << grid->colorFieldMax()
       << " Hartree/e" << endl;
  return true;
}


/////////////////////////////////////////////////////////////////////////////
// Description
//   Flatten the basis set into one entry per atomic orbital.
//
//   This walks the same nesting as the field evaluation above -- atoms,
//   basis sets, contracted sets, shell columns, degeneracies -- and it
//   MUST stay in step with it, because the index it counts is the
//   column index into the MO coefficient matrix.  Two walks of one
//   structure is the shape this codebase has been bitten by before, so
//   the ESP that uses this cross-checks itself against the field
//   evaluation before trusting it.
//
//   Shells the angular function table cannot describe are skipped here
//   exactly as they are skipped there, leaving an empty entry, so that
//   everything after them still lines up.
/////////////////////////////////////////////////////////////////////////////
bool ComputeMoCmd::buildEspBasis(const SGFragment *sgfrag,
                                 TGBSConfig *gbsConfig,
                                 const JCode *code,
                                 TGBSAngFunc *angfunc,
                                 int maxShell, const int *length_shell,
                                 vector<EspBasisFunction>& basis)
{
  basis.clear();
  if (sgfrag == 0 || gbsConfig == 0 || angfunc == 0) return false;

  //  ONE call, and this function owns the result: Fragment::atoms()
  //  allocates a fresh vector every time.  Calling it again just to
  //  test for null, as an earlier version of this guard did, leaked one
  //  per invocation.
  vector<TAtm*> *atoms = sgfrag->atoms();
  double *atomCoords = sgfrag->coordinates();
  const unsigned long numAtoms = sgfrag->numAtoms();

  if (atoms == 0 || atomCoords == 0 || numAtoms == 0 ||
      atoms->size() != numAtoms) {
    delete atoms;
    return false;
  }

  //  Plain atom data -- the shared, wx/viz-free flattening
  //  (BasisFlatten, tdat) takes symbols and coordinates rather than an
  //  SGFragment, so it can be linked into a plain g++ test as well as
  //  the GUI.  See that file for the walk itself; this is now only the
  //  SGFragment-specific extraction.
  vector<string> atomSymbols(numAtoms);
  vector<double> atomCoordsAng(numAtoms*3);
  for (unsigned long a = 0; a < numAtoms; a++) {
    atomSymbols[a] = (*atoms)[a]->atomicSymbol();
    for (int k = 0; k < 3; k++) atomCoordsAng[a*3+k] = atomCoords[a*3+k];
  }
  delete atoms;

  return BasisFlatten::flatten(atomSymbols, atomCoordsAng, gbsConfig, code,
                                angfunc, maxShell, length_shell, basis);
}



/////////////////////////////////////////////////////////////////////////////
// Description
//   The canonical electrostatic potential: what a unit positive test
//   charge feels.
//
//       V(r) = sum_A Z_A/|r - R_A|  -  integral rho(r')/|r - r'| dr'
//
//   The second term is an integral over the electron density, not a sum
//   over point charges.  The physics lives in EspField, where it is
//   tested against cases whose answer is known; what is here is the
//   density matrix, the grid loop, and the check that the basis this
//   was handed actually describes the calculation.
//
//   This is the expensive one -- order (grid points x basis functions
//   squared) rather than (grid points x atoms) -- which is why it
//   reports progress per plane and is interruptible.
/////////////////////////////////////////////////////////////////////////////
bool ComputeMoCmd::computeEspExact(SingleGrid *grid, vector<TAtm*> *atoms,
                                   const vector<EspBasisFunction>& basis,
                                   PropTable *moCoefs,
                                   const vector<double>& occ,
                                   PropTable *moCoefsBeta,
                                   const vector<double>& occBeta,
                                   const float *densityField,
                                   unsigned long gridRes,
                                   float xDelta, float yDelta, float zDelta)
{
  p_espBasisMismatch = 0.0;
  if (grid == 0 || atoms == 0 || moCoefs == 0 || basis.empty()) {
    cerr << "ESP: cannot compute the exact potential (grid "
         << (grid ? "ok" : "null") << ", atoms "
         << (atoms ? "ok" : "null") << ", MO coefficients "
         << (moCoefs ? "ok" : "null") << ", basis "
         << basis.size() << " functions)" << endl;
    return true;
  }

  const size_t nbas = basis.size();

  //  The MO matrix must describe the basis this was built from.  If it
  //  does not, the two basis walks have diverged and nothing here can
  //  be trusted.
  if ((size_t)moCoefs->columns() != nbas) {
    cerr << "ESP: the MO matrix has " << moCoefs->columns()
         << " columns but the basis was flattened to " << nbas
         << " functions; declining rather than guessing." << endl;
    return true;
  }

  //  Density matrix, P = sum_i n_i C_i C_i over both spins.
  vector<double> P(nbas*nbas, 0.0);

  for (int pass = 0; pass < 2; pass++) {
    PropTable *C = (pass == 0) ? moCoefs : moCoefsBeta;
    const vector<double>& n = (pass == 0) ? occ : occBeta;
    if (C == 0 || n.empty()) continue;
    if ((size_t)C->columns() != nbas) continue;

    const int numMO = C->rows();
    for (int m = 0; m < numMO && m < (int)n.size(); m++) {
      if (n[m] == 0.0) continue;

      for (size_t mu = 0; mu < nbas; mu++) {
        const double cmu = C->value(m, (int)mu);
        if (cmu == 0.0) continue;
        for (size_t nu = 0; nu < nbas; nu++) {
          P[mu*nbas + nu] += n[m]*cmu*C->value(m, (int)nu);
        }
      }
    }
  }

  EspField::Pairs pairs;
  EspField::selectPairs(basis, P, 1.0e-8, pairs);
  ESP_LOG << "ESP: " << nbas << " basis functions, " << pairs.size()
       << " significant pairs" << endl;
  if (pairs.size() == 0) {
    cerr << "ESP: no significant density matrix pairs; leaving it "
            "uncoloured." << endl;
    return true;
  }

  //  The invariant that says whether any of this is worth drawing.
  {
    const double electrons = EspField::electronCount(basis, pairs);
    double nuclearCharge = 0.0;
    for (unsigned long a = 0; a < atoms->size(); a++) {
      if ((*atoms)[a] != 0) nuclearCharge += (*atoms)[a]->atomicNumber();
    }
    ESP_LOG << "ESP: trace(P S) = " << electrons << " electrons against "
         << nuclearCharge << " nuclear charge (net "
         << (nuclearCharge - electrons) << ")" << endl;

    //  Where the deficit is.  A basis function that is not normalised
    //  has <mu|mu> != 1, and the shell it belongs to says which
    //  convention is out of step -- the angular table's, the
    //  contraction's, or the odd-normalisation factor's.  Reported per
    //  total angular momentum, because that is what the three differ
    //  by; a per-function list of 58 numbers is unreadable.
    if (espDebug()) {
      double normMin[8], normMax[8], normSum[8], popSum[8];
      int count[8];
      for (int l = 0; l < 8; l++) {
        normMin[l] = 1.0e30; normMax[l] = -1.0e30;
        normSum[l] = 0.0; popSum[l] = 0.0; count[l] = 0;
      }
      for (size_t mu = 0; mu < nbas; mu++) {
        if (basis[mu].empty()) continue;
        int l = 0;
        if (!basis[mu].powerX.empty()) {
          l = basis[mu].powerX[0] + basis[mu].powerY[0] + basis[mu].powerZ[0];
        }
        if (l < 0 || l > 7) continue;
        const double sii = EspField::overlapOf(basis[mu], basis[mu]);
        if (sii < normMin[l]) normMin[l] = sii;
        if (sii > normMax[l]) normMax[l] = sii;
        normSum[l] += sii;
        popSum[l]  += P[mu*nbas + mu]*sii;
        count[l]++;
      }
      static const char *shellName = "spdfghik";
      for (int l = 0; l < 8; l++) {
        if (count[l] == 0) continue;
        cerr << "ESP:   " << count[l] << " " << shellName[l]
             << " functions, <mu|mu> " << normMin[l] << " .. " << normMax[l]
             << " (mean " << normSum[l]/count[l]
             << "), diagonal population " << popSum[l] << endl;
      }
    }
  }

  const double atob = 1/0.52917724924;

  const int resX = grid->dimensions()[0];
  const int resY = grid->dimensions()[1];
  const int resZ = grid->dimensions()[2];
  const double xStart = grid->origin()[0];
  const double yStart = grid->origin()[1];
  const double zStart = grid->origin()[2];

  //=========================================================
  //  Do the two basis walks agree?
  //
  //  buildEspBasis() walks the basis separately from the field
  //  evaluation above, and two walks of one structure is exactly the
  //  shape this codebase has been bitten by before.  Here a divergence
  //  would not fail -- it would produce a smooth, wrong potential that
  //  still looks like an ESP map.
  //
  //  So it is checked rather than trusted: the density rebuilt from the
  //  flattened basis must reproduce the density the loop above already
  //  computed, at points spread across the grid.  If it does not,
  //  decline, and the caller falls back to the point-charge map.
  //=========================================================
  if (densityField != 0) {
    int agreed = 0, tested = 0;
    double worst = 0.0;

    for (int sample = 0; sample < 40; sample++) {
      const unsigned long at =
        (unsigned long)((double)sample/40.0*(gridRes-1));

      const double reference = densityField[at];
      //  Only where there is something to compare; the far corners of
      //  the box are zero and would agree trivially.
      if (fabs(reference) < 1.0e-6) continue;

      const int i = at % resX;
      const int j = (at/resX) % resY;
      const int k = (at/((unsigned long)resX*resY)) % resZ;

      const double rho = EspField::density(basis, pairs,
                                           (xStart + i*xDelta)*atob,
                                           (yStart + j*yDelta)*atob,
                                           (zStart + k*zDelta)*atob);
      tested++;
      const double error = fabs(rho - reference)/fabs(reference);
      if (error > worst) worst = error;
      if (error < 1.0e-3) agreed++;
    }

    if (agreed < tested || espDebug())
      cerr << "ESP: rebuilt density agrees with the computed one at "
         << agreed << " of " << tested << " sampled points" << endl;
    if (tested > 0 && agreed < tested) {
      //  Not an assertion: a basis this cannot represent is a reason to
      //  fall back, not to take the application down.
      p_espBasisMismatch = worst;
      cerr << "ESP: the two basis walks disagree (worst " << worst
           << "); falling back to atomic charges." << endl;
      return true;
    }
  }

  //  Nuclei.  Sanity-checked rather than trusted: an implausible count
  //  here would be allocated before anything noticed, and a failed
  //  allocation leaves the application with an exception it does not
  //  handle rather than a surface it cannot colour.
  const unsigned long numAtoms = atoms->size();
  if (numAtoms == 0 || numAtoms > 1000000UL) {
    cerr << "ESP: implausible atom count " << numAtoms
         << "; declining." << endl;
    return true;
  }

  vector<EspNucleus> nuclei(numAtoms);
  for (unsigned long a = 0; a < numAtoms; a++) {
    const TAtm *atom = (*atoms)[a];
    if (atom == 0) {
      cerr << "ESP: atom " << a << " is null; declining." << endl;
      return true;
    }
    const double *c = atom->coordinates();
    if (c == 0) {
      cerr << "ESP: atom " << a << " has no coordinates; declining."
           << endl;
      return true;
    }
    for (int k = 0; k < 3; k++) nuclei[a].center[k] = c[k]*atob;
    nuclei[a].charge = atom->atomicNumber();
  }

  ESP_LOG << "ESP: " << nuclei.size() << " nuclei, allocating "
       << gridRes << " points" << endl;

  float *esp = new float[gridRes];
  char msg[160];

  //  Everything that does not depend on the grid point is done once
  //  here; a point then costs one Boys function and one Hermite
  //  recursion per merged shell-pair term (see EspField::prepare).
  EspField::Prepared prepared;
  EspField::prepare(basis, pairs, prepared);
  ESP_LOG << "ESP: " << prepared.size() << " Hermite terms from "
       << pairs.size() << " orbital pairs" << endl;

  //  Planes are independent, so they are dealt out to worker threads.
  //  Only this thread touches the progress monitor (wx is not
  //  thread-safe); the workers just count finished planes, and report
  //  anything they throw rather than letting it reach std::terminate.
  unsigned nThreads = std::thread::hardware_concurrency();
  if (const char *env = getenv("ECCE_ESP_THREADS")) {
    const int n = atoi(env);
    if (n > 0) nThreads = n;
  }
  if (nThreads == 0) nThreads = 1;
  if ((int)nThreads > resZ) nThreads = resZ;

  std::atomic<int> nextPlane(0);
  std::atomic<int> donePlanes(0);
  std::atomic<bool> stop(false);
  std::atomic<bool> failed(false);
  std::mutex failMutex;
  string failWhat;

  auto worker = [&]() {
    try {
      for (;;) {
        const int plane = nextPlane.fetch_add(1);
        if (plane >= resZ || stop.load()) return;
        const double z = (zStart + plane*zDelta)*atob;
        unsigned long idx = (unsigned long)plane*resX*resY;
        for (int j = 0; j < resY; j++) {
          const double y = (yStart + j*yDelta)*atob;
          for (int i = 0; i < resX; i++) {
            double point[3];
            point[0] = (xStart + i*xDelta)*atob;
            point[1] = y;
            point[2] = z;
            esp[idx++] = (float)EspField::potential(prepared, nuclei, point);
          }
        }
        donePlanes.fetch_add(1);
      }
    }
    catch (const std::exception& e) {
      std::lock_guard<std::mutex> lock(failMutex);
      failWhat = e.what();
      failed = true; stop = true;
    }
    catch (...) {
      std::lock_guard<std::mutex> lock(failMutex);
      failWhat = "non-standard exception";
      failed = true; stop = true;
    }
  };

  ESP_LOG << "ESP: " << nThreads << " threads" << endl;
  bool wasInterrupted = false;
  std::vector<std::thread> workers;
  try {
    for (unsigned t = 0; t < nThreads; t++) workers.push_back(std::thread(worker));
  }
  catch (...) {
    //  Could not start (all of) them: stop, join what did start, and
    //  decline rather than leave a half-filled array.
    stop = true; failed = true; failWhat = "could not start threads";
  }

  while (donePlanes.load() < resZ && !stop.load()) {
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    if (p_monitor != 0) {
      const int done = donePlanes.load();
      sprintf(msg,
              "Electrostatic potential: plane %d of %d, %d orbital pairs",
              done, resZ, (int)pairs.size());
      if (p_monitor->isInterrupted(msg, 50 + (int)(done*50.0/resZ))) {
        wasInterrupted = true;
        stop = true;
      }
    }
  }
  for (size_t t = 0; t < workers.size(); t++) workers[t].join();

  if (wasInterrupted) {
    delete [] esp;
    ESP_LOG << "ESP: interrupted after " << donePlanes.load() << " planes"
         << endl;
    return false;
  }
  if (failed.load()) {
    cerr << "ESP: failed: " << failWhat << endl;
    delete [] esp;
    return true;
  }

  grid->setColorFieldData(esp);
  grid->findColorMinMax();
  scaleEspToSurface(grid, densityField, gridRes);
  applyEspRangeOverride(grid);
  ESP_LOG << "ESP: potential computed, range " << grid->colorFieldMin()
       << " to " << grid->colorFieldMax() << " Hartree/e" << endl;
  return true;
}
