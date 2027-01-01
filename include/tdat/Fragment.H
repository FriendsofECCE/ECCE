/**
 * @file
 *
 *
 */
#ifndef FRAGMENT_HH
#define FRAGMENT_HH


#include <atomic>
#include <iostream>
  using std::ostream;
  using std::istream;

#include <string>
#include <vector>
#include <map>
  using std::string;
  using std::vector;
  using std::map;
  using std::less;

#include "util/Transformations.H"
#include "util/EcceSortedVector.H"
#include "util/EcceException.H"

#include "tdat/TAtm.H"
#include "tdat/Counterpoise.H"
#include "tdat/Residue.H"
#include "tdat/TResChain.H"
#include "tdat/IBondList.H"


class TBond;
class TAtm;
class Residue;
class TResChain;
class TTagCountPair;
class GeomConstraintModel;
class MetaPotentialModel;
class QMMMModel;
class LatticeDef;

typedef map<string, int, less<string> > TagCountMap;
typedef vector<int> SortOrder;

/**
 * The Core class for manipulating molecular structures.
 * Fragments have atoms (TAtm) with have bonds (TBond).  They
 * may optionally have residues.  And they may hold on to an
 * association of geometry constraints.
 */
class Fragment
{
   public:

      /**
       * A SITE record of a PDB file: a binding site the depositor named, with
       * the residues that line it (#1320).  More reliable than any detector,
       * so the pocket finder reports a pocket that covers one as that site.
       * Only what the record itself carries is kept; REMARK 800's prose is not.
       */
      struct SiteResidue {
         string name;          ///< residue name, blanks trimmed
         int    number = 0;
         char   chain = ' ';
         char   insertCode = ' ';
      };
      struct Site {
         string name;          ///< the record's siteID, e.g. "AC1"
         vector<SiteResidue> residues;
      };

      // Constructors
      Fragment(void);
      Fragment(const string& name);
      Fragment(const string& name,
            const vector<string>& tags,
            const double* coordinates,
            const int numBonds = 0,
            const int *bonds = (int*)0);
      Fragment(const string& name,
            const EcceSortedVector<TTagCountPair, less<TTagCountPair> >& tags,
            const double* coordinates,
            const int numBonds = 0,
            const int *bonds = (int*)0);
      Fragment(const Fragment& frag);
      virtual Fragment      *clone() const;

      // Virtual Destructor
      virtual ~Fragment(void);

      // Operators
      Fragment& operator=(const Fragment& simpleFrag);

      /// Which set of atom objects this is: new for every fragment made or
      /// assigned to.  An address does not tell, since a fragment made right
      /// after another was freed (undo) usually gets the same one.
      unsigned long atomsSerial() const { return p_atomsSerial; }
      bool      operator==(const Fragment& simpleFrag) const;
      bool      operator!=(const Fragment& simpleFrag) const;
      bool      operator<(const Fragment& rhs) const;


      // Modifiers
      void reIndexResidues(int start=0);
      void renumberAtoms(const int& start=0);
      void clear();
      void name(const string& value);
      void charge(const double& value);
      void charge(const int& value);
      const Counterpoise::States& fragmentStates() const { return p_fragmentStates; }
      void fragmentStates(const Counterpoise::States& states) { p_fragmentStates = states; }
      // A structure read with a charge (a library ion) marks its atoms as one
      // piece, so the charge goes with them through merges, undo and deletes.
      void addChargePiece(int charge, size_t firstAtom);
      // The charge the atoms bring without a calculation: that of each piece
      // whose atoms are all there, plus the formal charges of the other atoms.
      // dropped: the charges of pieces only partly there, left out.
      int ownCharge(std::vector<int>* dropped = 0) const;
      // Site operations that made this structure, one line each: the words a
      // person reads, then " => ", then the `pbc sites` command that repeats it.
      const std::vector<std::string>& siteHistory() const { return p_siteHistory; }
      void addSiteHistory(const std::string& line) { p_siteHistory.push_back(line); }
      // What one unit of the coordinates is (#1202): Angstrom, or the length
      // of a reduced model (sigma), which has no value in Angstrom.
      enum LengthUnit { ANGSTROM, REDUCED };
      LengthUnit lengthUnit() const { return p_lengthUnit; }
      void lengthUnit(LengthUnit unit) { p_lengthUnit = unit; }
      // Throws InvalidException when both have atoms and different units; to
      // be asked before anything of `added` is taken over.
      void checkLengthUnit(const Fragment& added) const;
      // The unit as written on screen, UTF-8.
      const char* lengthSymbol() const { return p_lengthUnit == REDUCED ? "\xCF\x83" : "\xC3\x85"; }
      int  numBeads() const;
      void editResidueMode(int on_off, int index = -1);
      void pointGroup(const string& group);
      void useSymmetry(const bool& flag);

      /** What the atoms are, of a molecule with a point group.  Find Irreducible
          sets UNIQUE_PART; it is saved with the structure and never guessed
          from the shape.  UNKNOWN: read from a file without the entry. */
      enum class Drawn : char { WHOLE, UNIQUE_PART, UNKNOWN };
      void drawn(Drawn what);
      Drawn drawn() const;
      /** Whether generateFullMolecule() must run before atoms are counted. */
      bool needsExpansion() const;
      virtual void merge(const Fragment& chemSys);
      virtual void absorbAtoms(Fragment& chemSys,bool clear);
      virtual void absorb(Fragment& chemSys,bool clear);
      virtual void absorb(Fragment& tmpfrag, TAtm *at, bool normalOrder);
      virtual void coordinates(const double* coords, size_t numCoords);
      virtual void addAtom(TAtm* atom, TAtm *parent);
      virtual void addAtom(const string& tag, const double* newCoords,
            const string& suffix="");
      virtual void addBonds(const int* bonds, int numBonds,
            const double* orders = (const double*)0,
            const DisplayStyle *styles = (const DisplayStyle*)0);
      virtual void addCovalentBonds(bool overrideIsDisplayed=false);
      bool makeMoleculesWhole(bool foldIntoCell);
      virtual bool changeBond(TAtm *atm1, TAtm *atm2, float order);
      virtual void bondAtoms(TAtm *atm1, TAtm *atm2, float order,
            const DisplayStyle& style);
      // Metal-pi attachment (see Fragment.C); metalPick is a metal or its Nub,
      // ligand the picked ligand atoms.  False if they are no pi system.
      bool bondPiLigand(TAtm *metalPick, const vector<TAtm*>& ligand,
            const DisplayStyle& style, string& message);
      virtual void setEnvIndices(void);
      virtual void generateShapes(void);
      virtual bool generateShape(TAtm *atm);
      virtual void generateBondOrders(void);
      // false if genmol failed; the fragment is then left unchanged.  Only a
      // UNIQUE_PART gets atoms.  A WHOLE molecule stays as it is, and becomes
      // C1, with a warning, when it lacks the group.  UNKNOWN is a part only
      // if the drawn atoms lack the group and the images are bonded to them
      // without lying on them; otherwise whole.
      bool generateFullMolecule(string* warning = 0);
      void generateIrreducibleFragment(void);

      virtual void setLattice(LatticeDef *lattice);
      void resizeToUnitCell();
      virtual void addResidue(Residue* residue);
      virtual void addResidues(vector<Residue*>& residues);
      virtual void deleteResidue(int index);
      virtual void deleteResidues(vector<int>& residues);
      virtual void insertResidue(int ires,Residue* residue);
      void setChainIDs(TResChain* rchain);
      void setMainDisplayStyle(DisplayStyle mainStyle);

      // Methods for managing sort order of atoms in.
      //void sort(onwhat)
      void clearAtomSortOrder();
      void setAtomSortOrder(const SortOrder& order);
      const SortOrder& getAtomSortOrder() const;


      // Builder Modifiers - Index Based
      void deleteNubs(TAtm *atom);
      void deleteAtom(TAtm *atom);
      void deleteAtom(int index1, bool renumber = true );
      virtual void resize(int size);
      void changeTag(int index, const string& tag);
      void changeCoords(int index, const double* newCoords);
      TBond *addBond(int index1, int index2, double bondOrder);
      void deleteBond(int index1, int index2);
      void deleteAllBonds(void);
      void removeAtom(int index);
      vector<string> generateLabels(int start=1);

      // Builder functions
      void  transform(const vector<TAtm*>& atm, MMatrix& matrix);
      bool bondLength(TAtm& atom1, TAtm& atom2, double length, 
                      bool moveConnected=true);
      bool angle(TAtm& atom1, TAtm& atom2, TAtm& atom3, double angle, 
                 bool moveConnected=true);
      bool dihedral(TAtm *atom1, TAtm *atom2, TAtm *atom3, TAtm *atom4,
            double angle);
      bool dihedralAll(TAtm *atom1, TAtm *atom2, TAtm *atom3, TAtm *atom4,
            double angle);
      bool rotateAboutBond(TAtm *atom1, TAtm *atom2, double angle);
      void mergeFragment(Fragment& tmpfrag, int tmpfragconatom, int fragconatom,
            double x, double y, double z);
      bool bondingAtoms(const Fragment& tmpfrag,
            int tmpfragcatm, int fragconatom,
            TAtm **mainNub, TAtm **mainAtom,
            TAtm **fragAtom, TAtm **fragNub);

      //void      fixGeoms(vector<TAtm*>& atoms);
      virtual void translate(double x, double y, double z);


      // Accessors
      string name() const;
      string pointGroup() const;
      bool useSymmetry() const;
      int charge() const;
      int model() const;
      string altLoc() const;
      string chain() const;
      int editResidueMode() ;
      int editResidueIndex() ;
      int editResidueMode() const ;
      int editResidueIndex() const ;
      virtual string generateStructureString(void);
      virtual string generateEmpiricalFormula(void);

      virtual string                formula(void) const;
      virtual string                uniqueTagStr() const; // used for basis tool
      virtual vector<TTagCountPair>* tagCounts(void) const;
      virtual TagCountMap*          tagCountsSTL(void) const;
      virtual size_t                numAtoms(void) const;
      virtual size_t                numNonNubs(void) const;
      virtual size_t                numBonds(void) const;
      virtual size_t                numResidues(void) const;
      virtual int                   nuclearCharge(void) const;
      virtual int                   count(const string& tag) const;
      virtual int                   numElectrons(void) const;
      virtual double*               coordinates(void) const;
      virtual const vector<Residue*>& residues(void);
      /// The PDB SITE records the structure was read with, in file order.
      const vector<Site>&           sites(void) const { return p_sites; }
      void                          addSite(const Site& site);
      void                          clearSites(void) { p_sites.clear(); }
      virtual Residue*              residue(const int ires) const;
      virtual vector<TAtm*>        *atoms(void) const;
      virtual vector<TAtm*>        *atoms(const string& tag) const;
      virtual vector<string>       *uniqueTags(void) const;
      virtual vector<TBond*>       *bonds(void) const;
      virtual IBondList*            bondIndices(void) const;
      int                           getFirstSolventAtomIndex() const;
      // WARNING: This is a dummy routine that will be used to invoke a method
      // in SGFragment from a Fragment pointer that originates as a SGFragment
      // pointer
      virtual vector<int>           findRingAtoms(void) const;
      Residue*                      findResidue(const char* name,
            const int ires, const char icode,
            const char iseg) const;
      Residue*                      findResidue(const int ires,
            const char icode, const char iseg) const;
      Residue*                      findResidue(const int index) const; 
      int                           getResidueIndex(Residue *residue) const;
      Residue*                      findResidue(const TAtm *atom) const; 
      vector<TAtm*>                 findResidueAtoms(const Residue *res) const;
      vector<int>                   findResidueAtomIndices(int index); 
      TResChain*                    getChainIDs(void);
      DisplayStyle                  getMainDisplayStyle() const;
      LatticeDef *                  getLattice() const;

      // Builder Accessors
      virtual TBond*                bond(int index1, int index2) const;
      virtual vector<TAtm*>*        connectedAtoms(int index) const;
      virtual TAtm*                 atomRef(int index) const;
      virtual int                   atomIndex(const TAtm& atom) const;
      virtual const double*         atomCoords(int index) const;
      bool                          contains(TAtm *atom) const;
      TAtm                         *nubParent(TAtm *nub) const;
      TAtm                         *childNub(TAtm *atom) const;

      // Aggregate Information
      virtual double*  covalentRadii(void) const;
      virtual int* atomicNumbers(void) const;
      int checkResidueStatus(void) const;

      // General methods

      bool  restoreMVM(istream& infile,double mult=1.0, bool genBonds=true);
      bool  restoreXYZ(istream& infile, double mult=1.0, bool genBonds=true);
      bool  restoreCAR(istream& infile, double mult=1.0, bool genBonds=true);
      // GROMACS .gro: always nanometres in the file, always Angstroms here.
      bool  restoreGRO(istream& infile, bool genBonds=true);
      /** CIF, both of them: a small-molecule CIF through CifIO, a PDBx/mmCIF
       *  through MmcifIO and restorePDB (#1415).  The model, alternate
       *  location and chain are the PDB ones and apply only to the latter. */
      bool  restoreCIF(istream& infile, bool genBonds=true, int selectMdl=1,
                       const string& selectAlt=" ",
                       const string& selectChain=" ");
      // A triclinic lattice (GROMACS form): molecules made whole and moved
      // into the compact cell, as the Viewer draws it.  Atoms of residues
      // only; false and unchanged for no or a rectangular lattice.
      bool  wrapIntoCompactCell(bool rebond=true);
      bool prescanPDB(istream& infile, int& numModels,
            vector<string>& altLocVec,
            vector<bool>& groupFlgVec,
            vector<string>& chainVec,
            int &TotAtoms);
      bool prescanXYZ(istream& infile, int &TotAtoms);
      bool prescanMVM(istream& infile, int &TotAtoms);
      bool  restorePDB(istream& infile, double mult=1.0, bool genBonds=true,
            const int& selectMdl=1, const string& selectAlt=" ",
            const bool& groupFlg=true, bool readBonds=false,
	    const string& chainID=" ", bool useCell=true);
      bool  dumpXYZ(ostream& outfile);
      bool  dumpMVM(ostream& outfile, bool dumpAll=false);
      bool  dumpPDB(ostream& outfile, bool writeBonds=false);
      bool  dumpCAR(ostream& outfile);
      bool  dumpGRO(ostream& outfile);
      bool  dumpCIF(ostream& outfile);

      bool getConnected(vector<bool>& atoms, const TAtm *theAtom,
            const TAtm* lastAtom,
            const TAtm* firstAtom) const;
      bool getConnected(vector<bool>& vatoms, vector<bool>& vbonds,
            const TAtm *theAtom,
            const TAtm* lastAtom,
            const TAtm* firstAtom) const;
      virtual void centerOfMass(double& x, double& y, double& z);
      void residueCenterOfMass(int idx, double& x, double& y, double& z);
      bool containsNubs(void);
      int numNubs(void);
      // Where the open bonds are, for the message that says why a structure
      // cannot be used: "HOH 401, LYS 23 NZ, and 2 more" (one entry per atom
      // that carries nubs, at most maxShown named), or "" with none.
      string openBondSites(int maxShown = 5);
      // "6 open bonds (on HOH 401, LYS 23 NZ, and 2 more)", or "".
      string openBondsText(int maxShown = 5);
      vector<int> * getNubsIndex();
      void recenterFrag(int iop=0);
      void orientFrag();
      bool isLinear();
      void alignFrag(int atm1, int atm2, int atm3);
      void renumberResidues(void);
      void clearResidueInfo(void);
      int insertResidue(TAtm* atom);
      int prependResidue(TAtm* atom);
      void resetAtomList(vector<TAtm*> &list);
      void getBoxDimensions(double *dims);
      double getTotalCharge();
      Fragment* createSubFragment(vector<int>, bool complement = false);
      Fragment* clipFragment(vector<int> atoms);
      Fragment* clipSelectedResidue(int index);
      void setReactionIndices();
      void setReactionIndicesIfUnset();
      void findFirstSolventAtomIndex();
      void setFirstSolventAtomIndex(int idx);
      void clearFirstSolventAtomIndex();
      void setSolventNumAtoms(int size);
      int  getSolventNumAtoms() const;
      bool slice(MPoint normal, MPoint origin, double displ1, double displ2);
      void convertToFractionalCoords(const bool& unshifted);
      void convertFromFractionalCoords();

      // Constraint stuff
      void setConstraints(GeomConstraintModel *constraints);
      GeomConstraintModel *getConstraints() const;

      // Meta-Potential stuff
      void setPotentials(MetaPotentialModel *potentials);
      MetaPotentialModel *getPotentials() const;

      // QM/MM stuff
      bool checkFixedCharges(void) const;
      vector<int> getZeroCharges(void);
      void clearAtomBehavior(void);
      void setQMMMModel(QMMMModel *model);
      QMMMModel *getQMMMModel() const;
      int getNumDoF(void) const;
      void setNumDoF(int DoF);

      void fixBondStyles(const DisplayStyle& style);

   protected:

      void adjustCoordinates(double mult);
      void clearState(void);
      virtual void addAtom(TAtm* atom);
      void addAtoms(const char** tags, const double* coords, int numAtoms);
      void addAtoms(const vector<string>& tags,
            const double* coords);
      void addAtoms(const EcceSortedVector<TTagCountPair,
            less<TTagCountPair> >& tags,
            const double* coords);
      void addAtoms(const vector<TAtm*>& atoms);

      void copyAtoms(const vector<TAtm*>& atoms);
      void joinLengthUnit(const Fragment& added);
      bool makeChainsWhole(bool foldIntoCell);


   protected:
      string                         p_name;
      int                            p_charge;
      Counterpoise::States            p_fragmentStates;
      struct ChargePiece { int charge; size_t atoms; };
      std::map<int, ChargePiece>      p_chargePieces;
      void adoptChargePieces(const Fragment& other)
      { p_chargePieces.insert(other.p_chargePieces.begin(), other.p_chargePieces.end()); }
      std::vector<std::string>        p_siteHistory;
      LengthUnit                     p_lengthUnit = ANGSTROM;
      string                         p_pointGroup;
      bool                           p_useSymmetry;
      Drawn                          p_drawn = Drawn::WHOLE;
      vector<TAtm*>                  p_atoms;
      static unsigned long nextAtomsSerial() {
        static std::atomic<unsigned long> last(0);
        return ++last;
      }
      unsigned long                  p_atomsSerial = nextAtomsSerial();
      vector<Residue*>               p_residueSequence;
      vector<Site>                   p_sites;
      LatticeDef *                   p_lattice;
      int                            p_firstSolventAtomIndex;
      int                            p_solventNumAtoms;
      int                            p_DoF;

      // when editResidyeMode is true, we add atoms to the appropriate atom
      // group.  Not to the end of the list
      int                            p_editResidueMode;
      int                            p_editResidueIndex;

      // Residue made by addAtom for atoms with no residue to join, and the
      // source residue it stands for, so one source residue gives one copy.
      Residue*                       p_orphanSrc = 0;
      Residue*                       p_orphanRes = 0;

      // TResChain object to keep track of chain label usage
      TResChain p_chains;

      // display style information
      DisplayStyle                   p_mainDisplayStyle ;

      /**
       * Keep track of any atom sorting requested by the user.
       * If standard sort order is used, SortOrder will be of size 0.
       * For now, the Fragment class doesn't have methods to do the sort - they
       * are done by the GUI but they should be made into Fragment methods
       * in the future so the functionality is separate from the GUI.
       */
      SortOrder                      p_atomSortOrder;

      /**
       * A fragment can have constraints on its geometry.
       * The memory for this model is not managed by the Fragment class.
       * That is, it's a shared pointer that must be created and deleted outside
       * the Fragment class and merely associates the constraints with
       * the Fragment. The meta-potentials QMMM terms are managed in the same way.
       */
      GeomConstraintModel           *p_constraints;
      MetaPotentialModel            *p_potentials;
      QMMMModel                     *p_QMMMTerms;


   private:


      friend ostream& operator<<(ostream& os, const Fragment& frag);

};


#endif
