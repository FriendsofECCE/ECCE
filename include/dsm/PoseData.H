/**
 * @file PoseData.H
 * What a docking calculation's stored poses say, read once (#1373): the pose
 * geometries, which atoms are the ligand, the search box the run used, the
 * RMSD reference and the contacted residues of a pose.
 *
 * The Poses panel used to hold this.  A comparison over a whole docking series
 * asks the same questions of every member, and two implementations of one view
 * drift apart, so the reading lives here, wx-free, and the panel is one of its
 * callers.
 */
#ifndef POSEDATA_HH
#define POSEDATA_HH

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "dock/DockSplit.H"
#include "dock/ResidueContacts.H"

class ICalculation;
class PropertyTask;

class PoseData {

   public:

      struct Geometry {
         std::vector<double> xyz;
         std::vector<int> elements;
         std::vector<std::pair<int,int> > bonds;
      };

      /// `calc` is borrowed and must outlive this object.
      explicit PoseData(PropertyTask *calc);
      ~PoseData() {}

      /// The member whose geometry fixes the atom order: the best pose.  Until
      /// it is given, ligandAtoms(), reference() and contacts() have nothing to
      /// work from and answer empty.
      void referenceRank(int rank);
      int referenceRank(void) const { return p_refRank; }

      /// Pose of rank `rank` (1 = best), with covalent bonds added.
      const Geometry& geometry(int rank);

      /// 0-based ligand atoms of the docked system, from the stored field, the
      /// deck the job ran, or the split; empty if none could be decided.
      const std::vector<int>& ligandAtoms(void);

      /// How ligandAtoms() was decided, for the info line: "stored deck",
      /// "stored field", "residue-aware split", or "fallback ...: why".
      const std::string& ligandRoute(void);

      /// True when the ligand had to be guessed by element and size rules, so
      /// it may differ from the molecule the job docked.
      bool ligandGuessed(void);

      /// The input structure against which an in-place RMSD is measured.
      const ResidueContacts::Reference& reference(void);

      /// Coordinates of the stored input fragment, in its own atom order.
      const std::vector<double>& inputXyz(void);

      /// True when the receptor has more than one chain, so a residue needs its
      /// chain letter to be named without ambiguity.
      bool multiChain(void);

      /// Contacted residues of the pose of rank `rank`, with the hydrogen-bond
      /// geometry the caller works with.  Empty when the pose and the input
      /// structure do not have matching atoms.
      const ResidueContacts::Result& contacts(int rank, double hbondDistance,
                                              double hbondAngle);

      /// True when the pose of `rank` has the atoms of the stored input
      /// structure, so contacts could be worked out at all.  False and no
      /// contact is a different claim from true and no contact.
      bool poseMatchesInput(int rank);

      /// Forget everything read, for a calculation whose results changed.
      void clear(void);

      /// The box the run searched: the deck's, else the stored settings' when
      /// they are a placed box.  Not valid when neither says.
      static ResidueContacts::Box searchBox(ICalculation *calc);

   private:

      void readReference(void);
      void readInputAtoms(void);

      PropertyTask                       *p_calc;
      int                                 p_refRank = 0;
      std::map<int, Geometry>             p_geometry;
      std::map<int, ResidueContacts::Result> p_contacts;
      double                              p_hbDistance = 0, p_hbAngle = 0;
      bool                                p_refReady = false;
      ResidueContacts::Reference          p_ref;
      std::vector<int>                    p_inElements, p_inResidueOf;
      std::vector<double>                 p_inXyz;
      std::vector<ResidueContacts::Residue> p_inResidues;
      std::vector<std::string>            p_inNames;
      std::vector<ResidueContacts::LigandBond> p_inBonds;
      bool                                p_multiChain = false;
      bool                                p_ligandReady = false;
      std::vector<int>                    p_ligand;
      std::string                         p_ligandRoute;
      bool                                p_ligandGuessed = false;
      std::vector<DockSplitAtom>          p_inputAtoms;   // the input fragment, for the split
      bool                                p_inputRead = false;
      std::string                         p_deckLigand;
      bool                                p_deckRead = false;
};

#endif
