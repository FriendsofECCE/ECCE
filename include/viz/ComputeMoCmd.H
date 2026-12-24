/**
 * @file
 *
 *
 */

#ifndef  COMPUTEMOCMD_H
#define  COMPUTEMOCMD_H

#include <memory>
#include <vector>
#include "viz/PropCmd.H"

#include "viz/SGContainer.H"
#include "tdat/EspField.H"

class Fragment;

/**
 * Field types naming an electron density surface coloured by the
 * electrostatic potential.
 *
 * There are two, and the distinction is real rather than a quality
 * setting.  The canonical potential is the one a unit positive test
 * charge feels,
 *
 *     V(r) = sum_A Z_A/|r-R_A| - integral rho(r')/|r-r'| dr'
 *
 * whose second term is an integral over the electron density.  The
 * other replaces that integral with a sum over fitted atomic point
 * charges: far cheaper, wrong close to the surface where the density is
 * not point-like, and what most viewers show by default.
 *
 * So they are named for their METHOD, not "accurate" and "fast".  A
 * user who does not know the difference should still be able to read
 * which one produced the picture in their paper.
 *
 * Shared because MoPanel offers these and ComputeMoCmd acts on them,
 * and a field type that does not match between the two produces a plain
 * surface with no error anywhere -- the same two-hand-maintained-string
 * hazard as a dialog choice that does not match its generator.
 */
#define ESP_FIELD_TYPE         "Density (ESP)"
#define ESP_CHARGES_FIELD_TYPE "Density (ESP from atomic charges)"

/**
 * ELF, LOL and NCI (#799, #800): volume views computed from the density's
 * analytic derivatives (DensityPlane::Evaluator::fieldsAt), not from the
 * MO loop the Density types use.  NCI holds the reduced density gradient s
 * as the field and sign(lambda2)rho as its colour field.
 */
#define ELF_FIELD_TYPE "ELF"
#define LOL_FIELD_TYPE "LOL"
#define NCI_FIELD_TYPE "NCI"
/**
 * Views with a sign, drawn as two lobes: the deformation density (#801).  The
 * Fukui functions (#802) go by the names of Fukui::names() (tdat/Fukui.H).
 */
#define DEFORMATION_FIELD_TYPE "Deformation density"
#define DEFORMATION_ISOVALUE   0.02
#define NCI_COLOR_MIN  (-0.035f)
#define NCI_COLOR_MAX  (0.02f)
#define NCI_RHO_CUTOFF 0.05

class TAtm;
class TGBSAngFunc;
class PropTable;
class SGFragment;
class TGBSConfig;
class JCode;


class TGBSAngFunc;
class TGBSConfig;
class TGaussianBasisSet;
class JCode;
class ProgressMonitor;


class  ComputeMoCmd :  public  PropCmd
{
   public:
      ComputeMoCmd(const string& name, Receiver * receiver,
                   IPropCalculation *calc, ProgressMonitor *monitor);
      virtual ~ComputeMoCmd();

      virtual bool execute();
      bool changesStructure() const override { return false; }

      /** The orbital's values on the requested grid, computed elsewhere
          (MoPanel's background job); used when the size fits. */
      void setField(std::shared_ptr<const std::vector<float> > field)
      { p_given = field; }

   protected:
      virtual void init();


      ComputeMoCmd();
      static int Glorder[35];
      static int Gmorder[35];
      static int Gnorder[35];
      static int NWlorder[35];
      static int NWmorder[35];
      static int NWnorder[35];
      static int HONlorder[35];
      static int HONmorder[35];
      static int HONnorder[35];
      static double pi;
      static double pi32;
      static double sNormFactor;
      static double pNormFactor;
      static double dNormFactor;
      static double fNormFactor;
      static double gNormFactor;
      static double hNormFactor;
      static double iNormFactor;
      float *makeField(int length);

      /**
       * ELF, LOL or NCI on the grid, threaded by plane, with progress and
       * Cancel.  Returns false if the user interrupted it; sets *failed
       * when the calculation could not supply what the fields need.
       */
      bool computeFieldView(SingleGrid *grid, const std::string& fieldType,
                            bool *failed, const Fragment *shown = 0);

      /**
       * The electrostatic potential from atomic point charges, for
       * colouring the density surface just computed.  The cheap
       * approximation.  Returns false if the user interrupted it.
       */
      bool computeEsp(SingleGrid *grid, vector<TAtm*> *atoms,
                      const float *densityField,
                      unsigned long gridRes,
                      float xDelta, float yDelta, float zDelta);

      /**
       * The basis set flattened into one entry per atomic orbital, in
       * the same order as the MO coefficient columns.
       *
       * Returns false if the basis contains something this cannot
       * represent, in which case no exact potential should be computed
       * rather than one from a partial basis.
       */
      bool buildEspBasis(const SGFragment *sgfrag, TGBSConfig *gbsConfig,
                         const JCode *code, TGBSAngFunc *angfunc,
                         int maxShell, const int *length_shell,
                         vector<EspBasisFunction>& basis);

      /**
       * The canonical electrostatic potential: nuclei, minus the
       * integral over the electron density.  Returns false if the user
       * interrupted it.
       */
      bool computeEspExact(SingleGrid *grid, vector<TAtm*> *atoms,
                           const vector<EspBasisFunction>& basis,
                           PropTable *moCoefs, const vector<double>& occ,
                           PropTable *moCoefsBeta,
                           const vector<double>& occBeta,
                           const float *densityField,
                           unsigned long gridRes,
                           float xDelta, float yDelta, float zDelta);

      /**
       * How badly the flattened basis disagreed with the field
       * evaluation, if it did.  Zero when the exact potential was
       * computed; non-zero means it declined and the caller should say
       * so rather than showing nothing.
       */
      double p_espBasisMismatch;
      void zeroField(float *field,int length);
      bool squareCheckInterrupt(const char *type, int mo, int max);
      bool moCheckInterrupt(const char *type, const char *atom,
            const char *shell, int cur, int max, unsigned long MO);
      static void computeMinMax(float const *field, int size, float& min, 
            float& max, float& absMax);
      static double computeFieldValue(float const *field,int isize,
            float deltaX, float deltaY, float deltaZ);

      void setGrid (SingleGrid *grid, unsigned long& gridRes, float& xDelta,
            float& yDelta, float& zDelta);
      vector <TGaussianBasisSet*> normalize(string atomID, 
            vector <const TGaussianBasisSet*> gbslist,
            TGBSConfig& gbsConfig, const JCode* code);

      static void refineGrid(SingleGrid *grid, const string& fieldType);
      static double getNormFactor(int shell_type);
      static double getalphapow(int shell_type);
      static double getoddNormalize(int shell_type, int index, TGBSAngFunc *angfunc);


      // State
      std::shared_ptr<const std::vector<float> > p_given;
      ProgressMonitor   *p_monitor;
      float             p_percentFraction;
};

#endif
