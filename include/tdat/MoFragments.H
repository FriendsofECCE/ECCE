/**
 * @file
 *
 * The two outer columns of a qualitative MO correlation diagram: the
 * central atom's valence orbitals on one side, the terminal atoms'
 * symmetry orbitals (TASOs) on the other.
 *
 * Separate from anything that draws, and from the calculation itself:
 * what goes in these columns depends only on the molecule's geometry
 * and its point group, which is the point.  A correlation diagram is a
 * symmetry argument, and it should come out the same whichever code
 * produced the orbitals it is being compared against.
 *
 * Everything here routes through SymmetryAnalysis::basisCharacter() and
 * CharacterTable::reduce(), both of which tests/symmetry already checks
 * against the great orthogonality theorem and against the labels the
 * codes themselves report.  There is deliberately no second
 * implementation of the angular characters living in here.
 */

#ifndef MOFRAGMENTS_HH
#define MOFRAGMENTS_HH

#include <string>
#include <utility>
#include <vector>
using std::string;
using std::vector;

#include "tdat/MoDiagram.H"

struct SymOp;


class MoFragments
{
  public:

    /**
     * Which construction a diagram was built by.
     *
     * THERE IS NO UNIVERSAL WAY TO SPLIT A MOLECULE, so there is no
     * single answer to report. A diagram of a complex is drawn one
     * way, an AXn molecule another, ethene a third -- each is a
     * CONVENTION that suits a class of molecule, and which one was
     * used changes what the picture means. Saying so is part of the
     * answer, not decoration: a reader who takes the last of these
     * for the standard treatment of benzene has been misled by a
     * diagram that was not wrong.
     */
    enum Fragmentation
    {
      NOT_BUILT = 0,   ///< no diagram could be made
      CHOSEN,          ///< the user grouped the atom sets themselves
      SKELETON,        ///< a metal and its donor atoms
      CENTRAL,         ///< a central atom against its terminal atoms
      HALVES,          ///< two equivalent groups, in and out of phase
      GROUPS,          ///< one chemical group against the other
      EQUIVALENT_SETS, ///< the fallback: its two sets of like atoms
      FRAGMENT_ORBITALS ///< metal AOs and ligand-shell orbitals from
                        ///< extended Hueckel (FoDiagram); the caller
                        ///< builds it, build() here never does
    };

    /**
     * An atom (or a bonded pair) the user picked to choose the diagram.
     * Indices into the atom list; second is -1 for a single atom.
     */
    struct Pick
    {
      int first, second;
      Pick() : first(-1), second(-1) {}
      Pick(int a, int b = -1) : first(a), second(b) {}
    };

    /** What to call a construction on screen. */
    static const char* fragmentationName(Fragmentation how);

    /**
     * Which constructions this molecule can actually be drawn by.
     *
     * So a caller offering the choice offers only real ones. Asking
     * for a ligand field diagram of ethene is refused, correctly --
     * ethene has no metal -- but a menu whose entries mostly refuse
     * is not a choice, it is a list of disappointments. The refusal
     * belongs in build(), which must never hand back a different
     * diagram than the one asked for; the menu belongs here.
     *
     * Cheap: each is the same test the construction itself makes,
     * without building any columns.
     */
    static void availableFragmentations(const vector<double>& coords,
                                        const vector<string>& elements,
                                        const string& group,
                                        vector<Fragmentation>& kinds);

    /**
     * Where to draw the terminal atoms when sketching a phase pattern.
     *
     * The atoms' own positions flattened onto the two directions they
     * spread out in most, scaled into -1..1.  Flattened rather than
     * drawn in perspective because the sketch answers "which of these
     * are in phase with which", and a perspective view of four
     * tetrahedral hydrogens hides exactly that.
     */
    static void sketchPositions(const vector<double>& coords,
                                const vector<int>& atoms,
                                vector<double>& x, vector<double>& y,
                                int* normal = 0);

    /**
     * The operations of a named point group.
     *
     * Shells out to the `symops` helper, which wraps gensym -- the same
     * generator cleansym, genmol and getfrag have always built
     * structures from, so the operations cannot drift from the ones the
     * rest of ECCE uses.
     *
     * @return false if the group is not recognised or the helper could
     *         not be run; the caller should say so rather than draw a
     *         diagram with no symmetry in it.
     */
    static bool symmetryOperations(const string& group, vector<SymOp>& ops);

    /**
     * The two sides of a cut bond a-b: the atoms that stay with a, and the
     * rest.  False, with `note`, for a bond in a ring (cutting it splits
     * nothing) or two atoms that are not bonded.
     */
    static bool bondSides(const vector<double>& coords,
                          const vector<string>& elements, int a, int b,
                          vector<int>& sideA, string& note);

    /**
     * The largest subgroup of `group` that keeps a pick's two sides (`sideA`
     * and the rest) each on itself.  Where every operation of `group` keeps
     * them or swaps them (the usual fragments of a symmetric molecule) that is
     * `group` itself and nothing changes.  Otherwise `subName` is the
     * subgroup's name (Td with one Co-Cl cut gives C3v) and `subCoords` the
     * coordinates in that subgroup's standard frame, which is what labelling
     * the orbitals in it needs.  False, with `note`, when the subgroup cannot
     * be named or oriented.
     */
    static bool subgroupKeeping(const vector<double>& coords,
                                const vector<string>& elements,
                                const string& group,
                                const vector<int>& sideA,
                                string& subName, vector<double>& subCoords,
                                string& note);

    /**
     * A valence orbital ionisation energy, in eV, negative.
     *
     * @param l  0 for the valence s, 1 for the valence p
     * @return false if the element is not in the table, which is the
     *         honest answer for a transition metal: these are main
     *         group parameters and extending them to d orbitals needs
     *         a different table, not an extrapolation of this one.
     */
    static bool valenceEnergy(const string& element, int l, double& eV);

    /** How many valence electrons an element brings; 0 if unknown. */
    static int valenceElectrons(const string& element);

    /**
     * How many orbitals a minimal valence basis puts on this element.
     *
     * One for hydrogen and helium, four for a main-group element
     * (s and three p), nine for a transition metal (five d as well).
     * This is the size of the picture a qualitative MO diagram draws:
     * a split-valence or larger basis produces further empty levels
     * that are artefacts of the basis and belong to no orbital anyone
     * would put on such a diagram.
     */
    static int valenceOrbitals(const string& element);

    /**
     * Split the atoms into a central atom and its terminal orbit.
     *
     * The central atom is one the whole group leaves in place -- an
     * orbit of size one -- and where several qualify, the heaviest.
     * The terminal atoms are the largest remaining orbit.
     *
     * @return false when the molecule has no such atom (ethane,
     *         benzene, anything with no unique centre), which is not a
     *         failure so much as a molecule this kind of diagram does
     *         not describe.  Say so rather than nominate an arbitrary
     *         atom.
     */
    static bool partition(const vector< vector<int> >& orbits,
                          const vector<string>& elements,
                          int& central,
                          vector<int>& terminal);

    /**
     * Does the basis span what the code says the orbitals span?
     *
     * THE ONE CHECK THAT DOES NOT NEED TO KNOW THE ANSWER.
     *
     * Every molecular orbital is a combination of the basis functions,
     * so the irreps the whole basis spans and the irreps the code
     * reports for its orbitals are the same multiset.  One is computed
     * here from the geometry and the group; the other is read from the
     * calculation's own output.  Two programs, different data,
     * different routes.
     *
     * When they agree, the symmetry detection, the frame, the class
     * matching, the angular characters and the shell bookkeeping are
     * all right together -- on a molecule nobody wrote an expected
     * answer for.  When they disagree, something is wrong and this
     * says which molecule and how.
     *
     * An exchange of two irreps is allowed and reported, because that
     * is the axis convention and not an error: see
     * MoDiagram::reconcile().
     *
     * @param shellsPerAtom  the angular momentum of each SHELL on each
     *                       atom, in coefficient order
     * @param reported       the code's own orbital labels, one per
     *                       orbital, in any spelling
     * @param detail         filled with both reductions, agreeing or
     *                       not, for a person to read
     *
     * @return false if they disagree, or if the check could not be
     *         made -- which `detail` distinguishes, because "no
     *         disagreement found" and "nothing was compared" must not
     *         look alike
     */
    static bool basisSpansReported(const vector<double>& coords,
                                   const vector<string>& elements,
                                   const string& group,
                                   const vector< vector<int> >& shellsPerAtom,
                                   const vector<string>& reported,
                                   bool cartesian,
                                   string& detail);

    /**
     * How much of one molecular orbital sits on a set of atoms.
     *
     * A Mulliken population restricted to those atoms:
     *
     *     q_A = sum_{mu in A} sum_nu c_mu c_nu S_{mu,nu}
     *
     * divided by the orbital's total, so it comes out between 0 and 1.
     * With no overlap matrix the basis is taken as orthonormal and it
     * reduces to the sum of c^2, which is a Lowdin population and is
     * the right answer for a semiempirical calculation, whose
     * coefficients are in an orthonormalised basis to begin with. For
     * anything else (a Gaussian basis, S != I), plain c^2 is only a
     * genuine Lowdin share if `coefficients` was already transformed
     * by MoComposition::transform() (c' = S^{1/2} c) before calling
     * this -- untransformed, it is neither Mulliken nor Lowdin (#175).
     *
     * @param coefficients     one per basis function
     * @param functionsPerAtom one per atom, in the same order the
     *                         coefficients are; the caller must have
     *                         checked they sum to the basis size,
     *                         because a mapping that is off by one
     *                         atom produces a plausible number rather
     *                         than an error
     * @param atoms            which atoms the share is wanted for
     * @param overlap          nbas*nbas, row major, or empty
     *
     * @return the share, or -1 if the arguments do not line up
     */
    static double share(const vector<double>& coefficients,
                        const vector<int>& functionsPerAtom,
                        const vector<int>& atoms,
                        const vector<double>& overlap);

    /**
     * The primitive share() and MoComposition::compute() both use: how
     * much of one orbital's norm sits on an explicit list of basis
     * function indices, rather than a list of atoms.
     *
     * A Mulliken population restricted to those functions when
     * `overlap` is given, a Lowdin one (plain sum of squares) when it
     * is not -- the same two cases share() documents, at the level of
     * individual functions instead of whole atoms, which is what lets
     * a caller ask about one atom's one shell rather than an atom's
     * every function. Same caveat as share(): with no overlap given,
     * this is only a Lowdin share for coefficients already run through
     * MoComposition::transform().
     *
     * @param coefficients one per basis function
     * @param indices      which basis functions to sum
     * @param overlap      nbas*nbas, row major, or empty
     */
    static double shareOfIndices(const vector<double>& coefficients,
                                 const vector<int>& indices,
                                 const vector<double>& overlap);

    /**
     * Fill in each MOLECULAR level's fragment composition, from the MO
     * coefficients themselves -- shareLeft/shareRight and the per-shell
     * shellLeft/shellRight that MoDiagram::connect() falls back to when
     * there is no irrep to match on (a homonuclear diatomic's fragment
     * is a single atom, which spans no irrep of the molecule's group at
     * all).
     *
     * THE ONE IMPLEMENTATION.  Both MoSpec.H (the offline render tool)
     * and MoDiagramPanel::build() (the real panel) call this, so the
     * two cannot drift the way an independently re-derived composition
     * did before -- see the two-implementations lesson recorded for
     * this diagram (#132).
     *
     * @param centreLevels the molecular levels, energy-grouped already;
     *                     shareLeft/shareRight/shellLeft/shellRight are
     *                     set in place, in Hartree-independent shares
     * @param coefficients one row per molecular orbital, one column per
     *                     basis function, in `centreLevels`' own MO
     *                     numbering (level.orbitals indexes this).
     *                     This function reads plain c^2 (no overlap
     *                     matrix), so for a real Gaussian basis the
     *                     caller must pass Lowdin-transformed rows
     *                     (MoComposition::transform(), c' = S^{1/2} c)
     *                     for the result to be a genuine Lowdin share
     *                     rather than a meaningless net-AO-coefficient
     *                     sum -- see #175. A semiempirical basis
     *                     rebuilt from Slater exponents is already
     *                     orthonormal (S = I) and passes its raw
     *                     coefficients unchanged.
     * @param perAtom      basis functions per atom, same order as
     *                     `elements`
     * @param shellOf      the angular momentum of each basis function,
     *                     same length as one row of `coefficients`, or
     *                     empty to skip the per-shell composition
     * @param elements     one per atom
     * @param leftAtoms    which atoms are the left fragment
     * @param rightAtoms   which atoms are the right fragment
     * @param left         the left column, for its shellKeys
     * @param right        the right column, for its shellKeys
     */
    static void composeLevels(vector<MoLevel>& centreLevels,
                              const vector< vector<double> >& coefficients,
                              const vector<int>& perAtom,
                              const vector<int>& shellOf,
                              const vector<string>& elements,
                              const vector<int>& leftAtoms,
                              const vector<int>& rightAtoms,
                              const MoColumn& left,
                              const MoColumn& right);

    /**
     * Which atom pairs are bonded, by the same covalent-radii test the
     * fragmentation code itself uses to find bonds (see
     * bondedByRadii()'s header in MoFragments.C for why this and not
     * the nearest-neighbour ratio) -- exposed so a caller outside this
     * file can ask the identical question rather than re-deriving its
     * own bond list with its own tolerance.
     *
     * Used by MoDiagramPanel::build() to classify a molecular level of
     * a no-central-atom construction (two sets of equivalent atoms, or
     * two halves) by its Mulliken overlap population across the
     * molecule's own bonds -- see MoComposition::overlapPopulation().
     *
     * @param coords   flattened x,y,z per atom
     * @param elements one per atom
     * @param bonds    filled with each bonded (a,b) pair, a < b
     */
    static void covalentBonds(const vector<double>& coords,
                              const vector<string>& elements,
                              vector< std::pair<int,int> >& bonds);

    /**
     * The sets of symmetry-equivalent atoms, for choosing a split.
     *
     * A FRAGMENT HAS TO BE A UNION OF THESE.  For a fragment's
     * symmetry orbitals to exist at all the group must map it onto
     * itself; if an operation takes one of its atoms outside it, there
     * is nothing to project and no symmetry orbitals to draw.  So
     * "which atoms are the fragment?" is not a question about picking
     * atoms, it is a question about grouping orbits -- and a caller
     * offering the choice can only offer it that way without being
     * able to construct an invalid answer.
     *
     * Ferrocene in D5d comes out {Fe} {10 C} {10 H}, so metal against
     * both rings is one tick.  Ethene as two CH2 units does NOT: each
     * holds one carbon and two hydrogens and the group maps one onto
     * the other, so it is no orbit of D2h and that diagram needs a
     * subgroup rather than a different grouping.
     */
    static bool orbitsOf(const vector<double>& coords,
                         const vector<string>& elements,
                         const string& group,
                         vector< vector<int> >& orbits,
                         string& why);

    /**
     * Build both outer columns.
     *
     * @param coords     3N, atom-major, Angstrom
     * @param elements   N atomic symbols
     * @param group      the point group name, as SymmetryOps::find()
     *                   returns it
     * @param charge     the molecule's charge, so the fragment levels
     *                   carry the right number of electrons
     * @param left       filled with the central atom's valence orbitals
     * @param right      filled with the terminal atoms' symmetry
     *                   orbitals
     * @param note       filled with why the columns are empty, when
     *                   they are
     * @param leftAtoms  optional: the atoms the left column is built
     *                   from, so a caller can ask how much of each
     *                   molecular orbital sits there without repeating
     *                   the orbit analysis
     * @param rightAtoms optional: the same for the right column
     * @param sideOfOrbit optional: one entry per orbit as orbitsOf()
     *                   returns them -- 0 for the left column, 1 for
     *                   the right, anything else to leave that orbit
     *                   out.  Without it the split is chosen
     *                   automatically, which handles AXn molecules and
     *                   diatomics and refuses everything else.
     *
     * @return false if no symmetry argument could be made, with `note`
     *         explaining which step gave out.
     */
    /**
     * The Schoenflies name of a linear molecule's group, if it is one.
     *
     * The symmetry generator has no infinite groups, so it returns a
     * finite stand-in -- N2 comes back as D4h.  Its operations are a
     * genuine subgroup of the real one and the fragment machinery is
     * right to use them, but the NAME is wrong on the page, and a
     * chemist reading "D4h" over a diatomic stops trusting the rest of
     * the diagram.
     *
     * Returns "DINFH" or "CINFV" in name, for display only: pass the
     * generator's own name to everything that computes.
     */
    /**
     * The coordination skeleton: a metal and the atoms bonded to it.
     *
     * Empty unless this really is a complex with polyatomic ligands.
     *
     * A CALLER MUST SEARCH SYMMETRY ON THIS, NOT ON THE MOLECULE.
     * Hexammine cobalt's donor set is a perfect octahedron and the
     * complex is not -- six ammonia rotors cannot all be -- so a
     * whole-molecule search returns C1 and the diagram is drawn in
     * no symmetry at all.  What a ligand field diagram classifies is
     * the skeleton, which is why every course draws the thing in Oh.
     *
     * @param keep  indices into elements, central atom first
     */
    static bool coordinationSkeleton(const vector<double>& coords,
                                     const vector<string>& elements,
                                     vector<int>& keep);

    /**
     * How far M-L distances (Angstrom) and L-M-L angles (degrees) of a
     * six-coordinate skeleton may stray from Oh and still count as Oh.
     * They only have to absorb optimisation noise; a Jahn-Teller
     * distortion (0.1-0.4 A in two trans bonds) must give D4h.  The one
     * place these tolerances are set (#162).
     */
    static const double SKELETON_SYMMETRY_TOLERANCE;
    static const double SKELETON_ANGLE_TOLERANCE;

    /** The point group of the skeleton (indices from coordinationSkeleton());
     *  standardCoords gets the skeleton atoms in that group's standard frame.
     *  An ML6 core with one donor element and every angle near 90/180 degrees
     *  is classified from its three trans pairs (Oh, D4h or D2h) and idealised
     *  before the search: autosym's cubic test compares moments of inertia at
     *  a fixed relative 1e-4, whatever tolerance it is given. */
    static string skeletonGroup(const vector<double>& coords,
                                const vector<string>& elements,
                                const vector<int>& skeleton,
                                vector<double> *standardCoords = 0);

    /**
     * "CoN6 core: Oh", or for a six-coordinate core in D4h with two bonds
     * longer (shorter) than the other four, "CuN6 core: D4h, Jahn-Teller
     * elongated" ("compressed").  Empty when there is no skeleton.
     */
    static string skeletonDescription(const vector<double>& coords,
                                      const vector<string>& elements,
                                      const vector<int>& skeleton,
                                      const string& group);

    static bool linearGroupName(const vector<double>& coords,
                                const vector<string>& elements,
                                string& name);

    /**
     * Which class of the group is reflection in the MOLECULAR plane.
     *
     * Found from the geometry, because most groups do not name it. A
     * plane containing every atom is the one reflection that leaves
     * every atom where it is -- so the test is simply which operation
     * has every atom as its own image, and that needs no convention
     * about axes at all.
     *
     * The character tables name a distinguished plane in seven groups
     * out of forty-six, all of them Cnh or Dnh. D2h calls all three
     * of its mirrors "s" and C2v has "sv" and "sv'", so ethene and
     * water -- both planar, both with orbitals perpendicular to that
     * plane -- could not be asked the question at all until this.
     *
     * @return the class index, or -1 if the molecule is not planar
     */
    static int molecularPlaneClass(const vector<double>& coords,
                                   const vector<string>& elements,
                                   const string& group);

    /**
     * The molecule's chemical groups: a heavy atom and its hydrogens.
     *
     * The unit a chemist sees in a molecule with no central atom --
     * a methyl, a hydroxyl, a CH of a ring -- as opposed to the
     * orbits of equivalent atoms everything else here splits by. An
     * atom with no hydrogens is a group of one, which is what P4
     * needs.
     *
     * @return false if the molecule does not divide into at least two
     */
    static bool chemicalGroups(const vector<double>& coords,
                               const vector<string>& elements,
                               vector< vector<int> >& groups);

    /**
     * Whether this molecule can be drawn as two equivalent halves.
     *
     * Ask before offering the choice: the two halves are swapped by
     * the group, so neither is an orbit of it, and a chooser built
     * out of orbits cannot express this fragmentation at all. It is
     * also the one the chemistry usually wants -- ethene as two CH2
     * is how the C=C is made visible, and splitting it as C2 against
     * H4 buries the double bond inside one column.
     *
     * @param formula  filled with the halves' formula, e.g. "CH2"
     */
    static bool halvesAvailable(const vector<double>& coords,
                                const vector<string>& elements,
                                string& formula);

    /**
     * @param how   filled with the construction used, so a caller can
     *              say which convention the diagram follows
     * @param want  ask for a particular construction instead of the
     *              one this would choose. NOT_BUILT means choose.
     *              A construction that does not suit the molecule is
     *              REFUSED with a reason rather than quietly replaced
     *              -- someone who asked for a ligand field diagram of
     *              ethene needs to be told ethene has no metal, not
     *              handed a different diagram.
     * @param pick  one atom: it against the atoms bonded to it (CENTRAL);
     *              two bonded atoms: the molecule cut at that bond, as
     *              HALVES when the sides are swapped by a symmetry
     *              operation and GROUPS otherwise. Refused, with the
     *              reason in `note`, for a ring bond, a metal, or a
     *              piece the symmetry does not map onto itself.
     */
    static bool build(const vector<double>& coords,
                      const vector<string>& elements,
                      const string& group,
                      int charge,
                      MoColumn& left,
                      MoColumn& right,
                      string& note,
                      vector<int>* leftAtoms = 0,
                      vector<int>* rightAtoms = 0,
                      const vector<int>* sideOfOrbit = 0,
                      Fragmentation* how = 0,
                      Fragmentation want = NOT_BUILT,
                      const Pick* pick = 0);
};

#endif
