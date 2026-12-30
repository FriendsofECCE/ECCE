/**
 * @file
 *
 * The layout of a molecular orbital correlation diagram.
 *
 * Deliberately separate from anything that draws: what to put where is
 * decided here, in terms of levels, labels and connections, and the
 * panel only paints the result.  That keeps the part with the judgement
 * in it -- which orbitals share a level, which count as core, what
 * connects to what -- testable without a display.
 */

#ifndef MODIAGRAM_HH
#define MODIAGRAM_HH

#include <limits>
#include <map>
#include <string>
#include <vector>
using std::map;
using std::string;
using std::vector;

/** One drawn level: a set of orbitals sharing an energy and a label. */
struct MoLevel
{
   double         energy;          // Hartree, as drawn
   string         label;           // what to draw
   string         irrep;           // canonical irrep name, for matching
   string         annotation;      // extra text, e.g. a fragment's VOIE
   string         tag;             // model levels: dominant fragment-orbital character, "Cr d + CO pi*"
   string         construct;       // model levels (#458): construction label with parents, "sigma*(B 2p)"
   string         constructShort;  // the same without the parents, "sigma*"
   string         symLabel;        // model levels: the Mulliken irrep label only, "4a1'"

   /**
    * How much of this level sits on each fragment, 0 to 1.
    *
    * Symmetry says which orbitals MAY mix; only the calculation says
    * which ones DO.  In C2v every a1 orbital is allowed to mix with
    * every other a1 orbital, so matching on the label alone draws a
    * line from each to all of them and a diagram of anything bigger
    * than water comes out as a web.  These are the shares a population
    * analysis gives, and a level that carries almost nothing of a
    * fragment gets no line to it.
    *
    * Negative when no composition was available, which is not the same
    * as zero and must not be treated as it: the diagram then falls back
    * to symmetry alone rather than deciding everything is unconnected.
    */
   double         shareLeft;
   double         shareRight;

   /**
    * The same, split by the angular momentum it sits in: [0] is s,
    * [1] p, [2] d.  Empty when not computed.
    *
    * Per-atom shares cannot connect a diatomic.  Every orbital of a
    * homonuclear diatomic is exactly half on each atom -- by symmetry,
    * not by accident -- so asking which atom a sigma-g came from has
    * no answer.  Asking which SHELL it came from does: that is the
    * whole content of a diatomic's correlation lines, 2s to the lower
    * sigma pair and 2p to the upper one and the pi orbitals.
    */
   vector<double> shellLeft;
   vector<double> shellRight;

   /**
    * The phase pattern of a symmetry orbital, one per terminal atom.
    *
    * What a hand-drawn diagram sketches beside the level: circles at
    * the terminal atoms, filled or open by sign, sized by weight.  It
    * is what makes a TASO a picture instead of a label -- a1 and t2
    * both say "three orbitals" and neither says which combination.
    *
    * From SymmetryAnalysis::projectOrbit(), so it is the projection
    * operator's own answer.  Empty where there is nothing to sketch:
    * a single atom's own orbital, or a shell the projection does not
    * cover.
    */
   vector<double> phases;

   /**
    * The atoms `phases` refers to, in the same order.
    *
    * Without them the coefficients cannot be matched to basis
    * functions, which is what turns a phase pattern into a weight.
    */
   vector<int>    phaseAtoms;

   /**
    * How much of each molecular LEVEL this fragment orbital makes up,
    * or empty.
    *
    * The overlap of this symmetry orbital with each molecular one,
    * squared.  It is the right weight for placing a fragment level at
    * the mean of the orbitals it became: the share of an orbital on a
    * SHELL is the same for every symmetry orbital built from that
    * shell, so water's two hydrogen combinations were placed at one
    * energy when the in-phase one is stabilised more.
    */
   vector<double> moWeight;

   /**
    * Which shell a FRAGMENT level is, as an angular momentum, or -1.
    *
    * A central atom's 2s and 2p, and a diatomic's, are single shells
    * and carry 0 and 1.  A set of symmetry orbitals built from one
    * shell carries that shell's value too.
    */
   int            shell;

   /**
    * Which shell of THIS COLUMN the level belongs to, or -1.
    *
    * An index into MoColumn::shellKeys, which names each shell by its
    * element as well as its angular momentum.
    *
    * `shell` alone is the angular momentum, and binning the
    * composition by it lumps every s function in a fragment
    * together.  In formaldehyde the terminal fragment is an oxygen
    * and two hydrogens, so oxygen's 2s and the hydrogens' 1s shared
    * one bin, got identical weights, and were dragged towards each
    * other: oxygen's 2s/2p separation came out a third of the free
    * atom's while carbon's stayed full size.  That is not the price
    * of placing a level at the mean of what it became -- it is two
    * different shells being asked one question.
    */
   int            slot;

   /**
    * The energy this level ARRIVED with, before it was moved.
    *
    * A fragment level is drawn at the mean of the molecular orbitals
    * it became, so its own energy -- a free atom's tabulated value,
    * or a fragment orbital's -- is no longer where it sits. It used
    * to be recovered by sscanf-ing the annotation back out of the
    * text written for display, which meant the wording of a caption
    * could not be changed without silently breaking the arithmetic
    * that depends on it.
    */
   double         tabulated;

   /**
    * What the level is: see MoDiagram::classify().  MIXED is the middle
    * orbital of a three-orbital interaction (water and ammonia 3a1):
    * neither bonding nor antibonding by count, but with a real share on
    * both sides, so it is drawn to both and not called non-bonding.
    */
   enum Character { UNKNOWN, BONDING, NONBONDING, ANTIBONDING, MIXED };
   Character      character;

   /**
    * Which bonding/antibonding pair this level belongs to, or -1.
    *
    * A bonding level and the antibonding level it is paired with carry
    * the same number, so a diagram can colour them together: seeing
    * which antibonding orbital goes with which bonding one is most of
    * what the picture is for, and it cannot be read off the order.
    */
   int            pairing;
   double         occupancy;       // electrons in the whole level
   int            degeneracy;      // orbitals drawn as this one level
   vector<int>    orbitals;        // their indices, for clicking through

   /**
    * The matched beta electron count for this level, or -1.
    *
    * Set only for a merged open-shell level (an unrestricted calculation
    * with beta orbital data): `occupancy` then holds the ALPHA count
    * alone, matched by MoDiagramPanel::build() from ORBOCC, and this
    * holds the count from whichever beta orbital was matched to it by
    * irrep (or, failing that, by energy order).  -1 is not the same as
    * zero -- it means "no separate beta count", so a closed-shell
    * level's single `occupancy` is drawn exactly as it always was, split
    * between the level's orbitals by Hund's rule.  A positive value
    * makes the canvas draw the two spins independently instead, which is
    * what lets a level such as O2's 1pi-g* come out as two unpaired
    * up arrows (two alpha electrons, no beta) rather than one up-down
    * pair per orbital.
    */
   double         occupancyBeta;

   /**
    * Extra tooltip text, written after the composition line.  Only the
    * fragment-orbital construction fills it (class, shares, capture).
    */
   string         detail;

   /**
    * Each orbital's own energy, in the same order as `orbitals`.
    *
    * `energy` is their mean, which is where the level is drawn when
    * they agree.  When they do NOT -- a degenerate set split by finite
    * precision, or by a symmetry the geometry only nearly has -- a
    * diagram draws them at their own heights and brackets them with a
    * brace to say they are one level.  That needs the individual
    * values, so they are kept.
    */
   vector<double> energies;

   /**
    * The model-first diagram (ModelDiagram): this level is a model MO
    * from extended Hueckel, `energy` is the model's, and `orbitals`
    * names the calculated MO(s) it was matched to.  hasCalc: the
    * matched energy (Hartree) and the overlap value are filled.
    */
   bool           model;
   /** Drawn in the strip above the axis break, in order but not to scale. */
   bool           clipped;
   bool           hasCalc;
   double         calcEnergy;
   double         calcOverlap;
   /** The matched calculated level's own label (irrep), occupation and
       number of orbitals, for the calculation column. */
   string         calcLabel;
   double         calcOccupancy, calcOccupancyBeta;
   int            calcDegeneracy;
   /** Unrestricted calculations: the matched beta orbitals' mean energy
       (Hartree), for the level itself and for its calculation-column
       partner; NaN when there is one list of orbitals.  The two spins'
       energies differ by eV in O2, so beta is drawn at its own (#1563). */
   double         energyBeta, calcEnergyBeta;
   /** Orbitals grouped by energy alone (within 0.5 mEh), not by symmetry:
       the hover text says so, since nothing proves they are degenerate. */
   bool           nearMerged;
   /** A core level drawn below the axis break (#827): the atom it belongs to, or -1; side -1 left, 1 right, 0 neither. */
   int            coreAtom;
   int            coreSide;

   MoLevel() : energy(0.0), shareLeft(-1.0), shareRight(-1.0),
               shell(-1), slot(-1), tabulated(0.0), character(UNKNOWN),
               pairing(-1), occupancy(0.0), degeneracy(0), occupancyBeta(-1.0),
               model(false), clipped(false), hasCalc(false), calcEnergy(0.0), calcOverlap(0.0),
               calcOccupancy(0.0), calcOccupancyBeta(-1.0), calcDegeneracy(0),
               energyBeta(std::numeric_limits<double>::quiet_NaN()),
               calcEnergyBeta(std::numeric_limits<double>::quiet_NaN()), nearMerged(false),
               coreAtom(-1), coreSide(0) {}
};


/**
 * Several levels drawn as one grey block between two energies (ligand
 * lone pairs that take no part in bonding).  No lines go to a block.
 */
struct MoBand
{
   double low, high;       // Hartree
   string label;
   int    levels;          // how many levels it stands for
   MoBand() : low(0.0), high(0.0), levels(0) {}
};


/** One column of the diagram. */
struct MoColumn
{
   string           title;

   /** Merged non-bonding levels, drawn as grey blocks. */
   vector<MoBand>   bands;

   /** Model-first diagram, centre column: calculated levels (the HOMO and
       LUMO) that match no model level.  Drawn in the calculation column only. */
   vector<MoLevel>  calcOnly;

   /**
    * This column's shells, named by element and angular momentum.
    *
    * "O:0" is oxygen's s shell.  MoLevel::slot indexes this, and the
    * composition shares are binned the same way, so a fragment level
    * is weighted by how much of an orbital sits in ITS shell rather
    * than in any shell of the same angular momentum.
    */
   vector<string>   shellKeys;

   /**
    * True when the two columns are the SAME fragment, combined in
    * phase and out of phase.
    *
    * It changes what can be concluded from the irreps. In a
    * central-atom diagram an irrep present on one side with no
    * partner on the other is non-bonding: there is nothing for it to
    * combine with. In a two-halves diagram every irrep is like that
    * BY CONSTRUCTION -- the in-phase and out-of-phase combinations of
    * one fragment orbital carry different irreps -- so the same
    * observation means nothing at all.
    */
   bool             fromHalves;

   /** Where to draw this column's atoms, for the phase sketches. */
   vector<double>   sketchX;
   vector<double>   sketchY;
   /** Depth, for an oblique 3-D sketch (sketchView 1); empty otherwise. */
   vector<double>   sketchZ;
   /** Atom names for the enlarged sketch, one per sketch point; empty: numbered. */
   vector<string>   sketchLabels;
   /** 0: flat, as seen along the third axis; 1: octahedron/tetrahedron, oblique view. */
   int              sketchView;

   /**
    * Which Cartesian axis was flattened away making those positions.
    *
    * A p orbital points somewhere, so a sketch of a p symmetry orbital
    * has to say where.  The two axes the atoms spread out in are the
    * page; the third is perpendicular to it, and a p component along
    * that one is the pi case -- drawn as a circle, filled or open,
    * exactly as an s combination is.  The other two are in the page
    * and want an arrow.
    */
   int              sketchNormal;
   vector<MoLevel>  levels;

   /** Core levels drawn in a band below an axis break, labelled "F 1s" (#827); not part of `levels`. */
   vector<MoLevel>  coreLevels;

   /**
    * Orbitals folded away below the energy cutoff.
    *
    * Drawn as a single band rather than as levels: a molecule with
    * thirty core orbitals squeezes its valence region into nothing
    * otherwise.  Kept as a count so the diagram can SAY how many are
    * hidden -- an absence the reader cannot see is worse than a
    * cluttered diagram.
    */
   int    hiddenCount;
   double hiddenMaxEnergy;

   /**
    * Occupied levels folded away as SEMICORE, counted separately from
    * `hiddenCount` (#175).
    *
    * A semicore level (e.g. Cr's 3p, at -2.246 Ha) sits well inside
    * the valence energy WINDOW -- suggestCoreCutoff()'s single big-gap
    * rule does not catch it -- but is chemically core: it takes no
    * part in bonding, so it must be hidden the same way, just counted
    * under its own name rather than folded silently into "core".
    */
   int    hiddenSemicoreCount;

   /** Virtuals folded away at the top, counted the same way. */
   int    hiddenAboveCount;

   MoColumn() : fromHalves(false), sketchView(0), sketchNormal(2),
               hiddenCount(0), hiddenMaxEnergy(0.0), hiddenSemicoreCount(0),
               hiddenAboveCount(0) {}
};


/** A line between a fragment level and a molecular orbital. */
struct MoConnection
{
   int leftLevel;     // index into the left column, or -1
   int centreLevel;   // index into the centre column
   int rightLevel;    // index into the right column, or -1
   double weight;     // 0..1 share the line stands for; -1 = not weighted
   MoConnection() : leftLevel(-1), centreLevel(-1), rightLevel(-1),
                    weight(-1.0) {}
   MoConnection(int l, int c, int r) : leftLevel(l), centreLevel(c),
                    rightLevel(r), weight(-1.0) {}
};

class CharacterTable;


class MoDiagram
{
  public:

    MoDiagram();

    /**
     * Group orbitals into drawn levels.
     *
     * Orbitals are one level when they share an irrep label AND lie
     * within tolerance in energy.  The degeneracy that results is
     * reported, but a caller that knows the irrep's dimension should
     * prefer that: an accidental near-degeneracy is not a degenerate
     * set, and grouping by energy alone cannot tell them apart.
     *
     * @param energies     one per orbital, Hartree, ascending
     * @param occupancies  one per orbital
     * @param labels       one per orbital; may be empty, in which case
     *                     grouping is by energy alone and every level
     *                     is labelled unknown
     * @param tolerance    Hartree
     */
    /**
     * An irrep name in one spelling, so two sources can be compared.
     *
     * The codes and the character tables do not agree on how to write
     * these.  ORCA reports A" where the table has A''; codes generally
     * print a1 where a table prints A1.  An exact comparison therefore
     * finds no partner for half the levels and draws no correlation
     * line, with nothing anywhere saying why -- the diagram simply
     * comes out disconnected and plausible.
     *
     * Upper-cased, whitespace removed, and a double quote written as
     * the two single quotes it stands for.
     */
    static string canonicalIrrep(const string& label);

    static bool group(const vector<double>& energies,
                      const vector<double>& occupancies,
                      const vector<string>& labels,
                      double tolerance,
                      vector<MoLevel>& levels);

    /**
     * Group orbitals into levels, using the irreps' own dimensions.
     *
     * DEGENERACY IS A PROPERTY OF THE IRREP, not of how close two
     * energies happen to be.  A t2 level is three orbitals because T2
     * is three dimensional, and it stays three orbitals however far
     * apart a finite-precision calculation puts them -- methane from a
     * semiempirical run spreads its 1t2 over 2e-4 Hartree, which any
     * tolerance tight enough to separate real levels will split.
     *
     * So consecutive orbitals carrying the same label are taken in
     * blocks of that irrep's dimension.  No tolerance is involved, and
     * an accidental near-degeneracy of two different irreps cannot be
     * mistaken for a degenerate set.
     *
     * @param dimensions  irrep name (canonical) to dimension; a label
     *                    that is not in it falls back to the tolerance
     */
    /**
     * How many orbitals an irrep holds, read from its Mulliken letter.
     *
     * Used where the character table cannot supply it -- a linear
     * molecule has no finite table.
     */
    static int dimensionFromName(const string& canonical);

    /**
     * The molecule's formula, in Hill order, with its charge.
     *
     * Written as the canvas wants it: digits are subscripts where they
     * stand, and anything after a '^' is a superscript.  "CCl4",
     * "H2O", "NO2^-", "SO4^2-".
     *
     * The charge is the point of it.  A diagram of nitrite and a
     * diagram of nitrogen dioxide differ by one electron and look
     * nearly the same, and the formula is where a reader checks which
     * one they are holding.
     */
    static string formula(const vector<string>& elements, int charge);

    static bool groupByIrrep(const vector<double>& energies,
                             const vector<double>& occupancies,
                             const vector<string>& labels,
                             const map<string,int>& dimensions,
                             double tolerance,
                             vector<MoLevel>& levels);

    /**
     * Place fragment levels at the mean of the orbitals they became.
     *
     * NOT at their tabulated ionisation energies mapped onto the
     * molecular axis.  Those are a free atom's, measured by somebody
     * else, and where they land has no relation to the orbitals the
     * calculation produced: nitrogen's 2s came out above the sigma-u
     * built from it, which cannot happen -- an antibonding combination
     * is above both its parents by definition, as a bonding one is
     * below them.
     *
     * A fragment orbital is spread over the molecular orbitals it
     * combined into, so its energy is their mean weighted by how much
     * of each it makes up.  That is the fragment-orbital energy of a
     * fragment analysis, it comes from the calculation rather than from
     * a table, and it lies inside their range by construction: the
     * bonding partners below and the antibonding ones above, not by
     * arrangement but because that is what the words mean.
     *
     * The tabulated energy is kept as the annotation, where it belongs.
     *
     * Exception (#140): an atom's shell that has a non-bonding orbital
     * in the molecular column (nonbondingShellFraction() at least
     * NONBONDING_SHELL_SHARE) is drawn at that orbital's energy, so the
     * orbital lies level with its parent.
     *
     * @param connections  from connect(), which must therefore be
     *                     called first
     * @return the number of shells drawn at a non-bonding orbital
     */
    static int placeFragments(const MoColumn& centre,
                              MoColumn& left, MoColumn& right,
                              const vector<MoConnection>& connections);

    /**
     * A molecular orbital whose nonbondingShellFraction() for one atom
     * shell is at least this is that shell's non-bonding orbital (#140).
     *
     * Where symmetry forbids mixing (water's out-of-plane 2p) the
     * fraction is 1 to the six decimals printed, in every basis tried.
     * Allowed mixing, even when slight, left 0.055 or more elsewhere
     * (extended Huckel NH3 and water 2a1: 0.055, 0.07; SCF water and
     * NH3 3a1: 0.24, 0.14; nothing in CO or Cr(CO)6 above 0.88).  0.99
     * keeps a factor of five from the nearest mixed orbital.
     */
    static constexpr double NONBONDING_SHELL_SHARE = 0.99;

    /**
     * How much of a molecular orbital is one atom shell, as a fraction
     * of the part of it the diagram draws.
     *
     * The denominator is every shell of both columns plus any atom in
     * neither column; shells of a column atom the diagram does not draw
     * (polarisation functions: oxygen d, hydrogen p) are left out,
     * since the diagram cannot show mixing with them.  -1 when the
     * level carries no per-shell composition.
     *
     * @param onLeft  the shell is in the left column, else the right
     * @param slot    index into that column's shellKeys
     */
    static double nonbondingShellFraction(const MoLevel& mo, bool onLeft,
                                          int slot);

    /**
     * Fold levels below a cutoff into the column's hidden band.
     *
     * @param cutoff  Hartree; levels below this are hidden
     */
    static void hideBelow(MoColumn& column, double cutoff);

    /**
     * Fold away levels flagged semicore, counted under
     * MoColumn::hiddenSemicoreCount rather than hiddenCount (#175).
     *
     * Call AFTER hideBelow(): `isSemicore` indexes `column.levels` as
     * it stands when this runs, so it must be built against what
     * hideBelow() leaves, not the original un-hidden spectrum.
     *
     * This order is load-bearing, not incidental. A genuine core level
     * (water's O 1s) is just as localised on one atom and just as far
     * below twice that atom's tabulated valence energy as a true
     * semicore one is -- the share-plus-energy rule alone cannot tell
     * them apart. What DOES tell them apart is whether
     * suggestCoreCutoff()'s big-gap rule already caught it: a genuine
     * core level always sits below the biggest gap among occupied
     * levels, a semicore one (by definition) does not. So the semicore
     * check must only ever be run against what hideBelow() leaves
     * behind -- run it first and every core level passes it too,
     * silently relabelling real core as "semicore" instead (caught by
     * the water fixtures in tests/modiagram, which must show none).
     *
     * @param isSemicore  one per level in `column.levels`; a size
     *                    mismatch is a no-op, since misaligned indices
     *                    would hide the wrong levels silently
     */
    static void hideSemicore(MoColumn& column, const vector<bool>& isSemicore);

    /**
     * Fold levels ABOVE a cutoff into the column's hidden band.
     *
     * The high virtuals are the diagram's other clutter problem.  They
     * are basis-set artefacts more than chemistry: what a correlation
     * diagram is about is the bonding levels and their antibonding
     * partners, with the odd non-bonding one between.
     */
    static void hideAbove(MoColumn& column, double cutoff);

    /**
     * A cutoff that keeps the antibonding partners and drops the rest.
     *
     * One virtual level is kept for each occupied one, since that is
     * what an occupied level can pair with, plus a couple of spare so a
     * small molecule does not lose its LUMO region to an off-by-one.
     * Returns a value above everything when there is nothing worth
     * folding.
     */
    static double suggestVirtualCutoff(const vector<MoLevel>& levels);

   /**
    * Fold away levels beyond what a minimal valence basis would give.
    *
    * A split-valence or larger basis adds empty levels that correspond
    * to nothing on either fragment column; they are artefacts of the
    * basis, not orbitals a qualitative diagram is about.  Occupied
    * levels are never folded.
    */
   static void hideBeyondValence(MoColumn& centre, int room);

   /**
    * The same, but never folding a level a caller has protected --
    * see hideAbove()'s @p protect for why (#183): otherwise this
    * room-based fold silently undoes that protection for any virtual
    * beyond the room count.
    */
   static void hideBeyondValence(MoColumn& centre, int room,
                                 const vector<bool>& protect);

    /**
     * A cutoff that folds away genuine core orbitals and nothing else.
     *
     * A core orbital is OCCUPIED and lies an enormous distance below
     * the valence, so only gaps between two occupied levels count, and
     * only ones bigger than @p minimumGap.  Both conditions are load
     * bearing: the largest gap in a small molecule's spectrum is the
     * HOMO-LUMO gap, and a rule that looked for the largest gap low in
     * the spectrum folded away methane's two BONDING levels and drew
     * the two antibonding ones on their own.
     *
     * @param minimumGap  in the same unit as the energies; the default
     *                    is 1 Hartree, which no valence separation
     *                    approaches and every core sits far beyond
     * @return a value below everything when there is no core, which
     *         hides nothing
     */
    static double suggestCoreCutoff(const vector<MoLevel>& levels,
                                    double minimumGap = 1.0);

    /**
     * Connect fragment levels to molecular orbitals by matching irrep.
     *
     * Symmetry is the whole rule: orbitals of different irreps cannot
     * mix, and orbitals of the same one must be allowed to.  A centre
     * level with no fragment partner of its irrep is non-bonding and
     * gets a connection with -1 on that side.
     */
    /**
     * Mark each molecular level bonding, non-bonding or antibonding.
     *
     * By counting, which is all the symmetry decomposition allows and
     * all it needs.  For one irrep, let the two fragments contribute p
     * and q levels of it.  Those p+q orbitals combine into p+q
     * molecular orbitals of that irrep: min(p,q) bonding, min(p,q)
     * antibonding, and |p-q| left over with nothing on the other side
     * to pair with, which is what non-bonding means.  Lowest in energy
     * are the bonding ones and highest the antibonding ones.
     *
     * Water is the case that shows it working.  For a1 the oxygen
     * brings 2s and 2pz and the hydrogens one TASO, so p=2, q=1: one
     * bonding, one antibonding, one non-bonding -- and water has
     * exactly three a1 orbitals.  For b1 the oxygen brings 2px and the
     * hydrogens nothing at all, so the single b1 is non-bonding, which
     * is the lone pair, arrived at rather than asserted.
     *
     * Each bonding level is paired with the antibonding level it
     * combines into, counting inwards from both ends.
     */
    /**
     * Make the fragments' irrep names agree with the code's.
     *
     * THE TWO SOURCES DO NOT SHARE AN AXIS CONVENTION.  In C2v, which
     * of the two mirror planes is called sigma-v and which sigma-v'
     * decides whether an orbital is b1 or b2, and there is no universal
     * answer: for water the character table's frame puts the two
     * hydrogens' antisymmetric combination in B1 while MOPAC calls the
     * corresponding molecular orbital b2.
     *
     * Left alone this is silent and wrong in the worst way.  The b2
     * molecular orbital finds no fragment partner and is drawn as
     * non-bonding, while the b1 lone pair finds the b1 TASO and is
     * drawn as bonding -- the diagram comes out confidently inside out.
     *
     * It is also detectable, because the two sides must span the same
     * representation: every molecular orbital is a combination of the
     * fragment orbitals, so the multiset of irreps has to match.  When
     * it does not, and exchanging two irreps of equal dimension makes
     * it match, that exchange is a relabelling of the same group under
     * a different choice of axes and is applied.  When nothing makes
     * them match, the disagreement is real and is reported rather than
     * papered over.
     *
     * @param why  filled with an explanation when they cannot be
     *             reconciled
     * @return false when the two sides genuinely disagree
     */
    static bool reconcile(vector<MoLevel>& left, vector<MoLevel>& right,
                          const vector<MoLevel>& centre, string& why);

    /**
     * @param fromHalves  true when both columns are the same fragment
     *                    combined two ways, which makes the count
     *                    across the columns meaningless -- see
     *                    MoColumn::fromHalves.
     */
    /**
     * Is this irrep one of the molecule's pi orbitals?
     *
     * For a PLANAR molecule the question has an exact answer and no
     * chemistry in it. A p orbital perpendicular to the plane changes
     * sign under reflection in that plane; every in-plane orbital
     * does not. So an irrep belongs to the pi system precisely when
     * its character under sigma-h is minus its dimension -- which for
     * D6h picks out a2u, e1g, e2u and b2g, and those four ARE
     * benzene's pi orbitals.
     *
     * That is what makes a pi-only view worth offering rather than
     * guessing at: the separation is a property of the group, not a
     * convention about how to draw the molecule.
     *
     * @return false for any group without a horizontal mirror plane,
     *         where the question does not arise: a non-planar
     *         molecule has no pi system to separate.
     */
    static bool isPiIrrep(const CharacterTable& table, const string& irrep);

    /**
     * The same question against a plane the CALLER has identified.
     *
     * Most groups do not name a distinguished plane, so for ethene or
     * water the molecular plane has to come from the geometry --
     * MoFragments::molecularPlaneClass() finds it. Given that class,
     * the test is unchanged: an irrep is pi when its character there
     * is minus its dimension.
     */
    static bool isPiIrrep(const CharacterTable& table, const string& irrep,
                          int planeClass);

    /** Does this group have a molecular plane to reflect in? */
    static bool hasMolecularPlane(const CharacterTable& table);

    /**
     * @param fromHalves  true when both columns are the same fragment
     *                    combined two ways -- see the parameter comment
     *                    already above this one.
     * @param localisedShare  one per centre level, or empty: the
     *                    fraction of that level's norm on its single
     *                    most-localised atom (MoComposition::compute(),
     *                    summed over that atom's shells and averaged
     *                    over the level's degenerate components).  A
     *                    level at or above
     *                    MoComposition::LOCALISED_SHARE_THRESHOLD is
     *                    marked non-bonding immediately, before any
     *                    construction-specific rule runs, whichever
     *                    construction this is -- a lone pair is a lone
     *                    pair independent of what it is being
     *                    correlated against.
     * @param overlapPopulation  one per centre level, or empty: the
     *                    Mulliken overlap population across the
     *                    molecule's own bonds (see
     *                    MoComposition::overlapPopulation()), for a
     *                    level the localisation check above left open.
     *                    Only meaningful, and only supplied by the
     *                    caller, for a NO-CENTRAL-ATOM construction --
     *                    two sets of equivalent atoms or two halves --
     *                    where bonding happens between the two columns
     *                    rather than through a shared irrep on both, so
     *                    counting which irrep appears on which fragment
     *                    column (the rule below, for a central atom and
     *                    its terminal atoms) asks the wrong question.
     *                    Positive is bonding, negative antibonding, a
     *                    small value non-bonding, against a threshold
     *                    relative to the largest magnitude present.
     * @param metalShare  one per centre level, or empty: the Lowdin
     *                    share on the metal atom, SKELETON only (#183).
     *                    A SKELETON's counting rule picks energy
     *                    extremes per irrep, which in an ML6 complex are
     *                    ligand-internal combinations, not the metal's
     *                    real sigma/pi interactions -- so where this and
     *                    @p metalLigandOP are both supplied, they decide
     *                    the whole column instead of the counting rule:
     *                    below 0.10 share on either side is one-sided
     *                    (non-bonding), otherwise the sign of the real
     *                    metal-ligand overlap population decides.
     * @param metalLigandOP  one per centre level, or empty: the Mulliken
     *                    overlap population between the metal atom and
     *                    every ligand atom (MoComposition::
     *                    overlapPopulation() over metal-vs-everything-
     *                    else pairs, NOT the molecule's covalent bonds,
     *                    which for Cr(CO)6 are mostly C-O and swamp the
     *                    metal's own interaction).  See @p metalShare.
     */
    static void classify(const vector<MoLevel>& left,
                         vector<MoLevel>& centre,
                         const vector<MoLevel>& right,
                         bool fromHalves = false,
                         const vector<double>& localisedShare = vector<double>(),
                         const vector<double>& overlapPopulation = vector<double>(),
                         const vector<double>& metalShare = vector<double>(),
                         const vector<double>& metalLigandOP = vector<double>());

    /**
     * Connect fragment levels to molecular orbitals.
     *
     * Symmetry decides what MAY connect: orbitals of different irreps
     * cannot mix, and orbitals of the same one must be allowed to --
     * water's oxygen 2s and 2pz are both a1 and both mix into every a1
     * orbital, which is the point of the diagram and cannot be drawn
     * by matching each orbital to one partner.
     *
     * COMPOSITION DECIDES WHAT ACTUALLY DOES.  In any molecule past
     * the smallest, symmetry alone permits far more than happens: in a
     * large molecule an orbital has a formal contribution from atoms
     * halfway across it, and drawing all of them buries the two or
     * three interactions the diagram is about.  Where a level carries
     * a composition (MoLevel::shareLeft/shareRight), a fragment it
     * holds less than @p cutoff of gets no line.
     *
     * Where it carries none -- a calculation whose coefficients or
     * basis were not available -- symmetry is used on its own, which
     * is a busier diagram and not a wrong one.
     *
     * @param cutoff  the least share worth drawing, 0 to 1
     * @param bothSidesQualify  SKELETON only (#183): draw a line to
     *                    EVERY side clearing @p cutoff, including a
     *                    non-bonding level to both sides at once, and
     *                    keep every such match rather than the nearest
     *                    two -- the ordinary rules exist to thin a
     *                    diagram where composition cannot discriminate,
     *                    which is not true of a metal's real sigma/pi
     *                    interactions with its donor set.
     */
    /**
     * Mark levels bonding or antibonding from their energies alone.
     *
     * For a calculation that reports no symmetry labels, where the
     * counting rule in classify() has nothing to count.  An orbital
     * below every fragment level it is built from is bonding, one
     * above them all is antibonding, one among them is neither -- which
     * is what the words mean, and needs only the connections.
     *
     * Runs after placeFragments(), so "below its parents" is read
     * against where they actually sit, and leaves alone anything
     * classify() has already decided.
     */
    static void classifyByEnergy(const vector<MoLevel>& left,
                                 vector<MoLevel>& centre,
                                 const vector<MoLevel>& right,
                                 const vector<MoConnection>& connections,
                                 vector<string>* pairWarnings = 0,
                                 bool overlapClassified = false);

    /**
     * Fill a fragment column's electrons as whole pairs, in energy order
     * (a main-group fragment's TASOs: the neutral valence count, never
     * the singly occupied symmetry orbitals of the split atoms).  The
     * total is the column's present total; an odd one leaves one
     * electron in the next level.
     */
    static void fillWholePairs(vector<MoLevel>& levels);

    /**
     * The central-atom simplification, after classification:
     * lines to non-bonding levels are dropped; ligand s TASOs that make
     * up under 10 % of every drawn MO are left out; the non-bonding MOs
     * that are at least 80 % on the ligands, and the TASOs left with no
     * line, are merged into one grey block each (MoColumn::bands).
     * `removedCentre` marks the centre levels that went, for parallel
     * per-level vectors.
     */
    static void simplifyCentral(MoColumn& left, MoColumn& centre,
                                MoColumn& right, vector<MoConnection>& links,
                                vector<bool>& removedCentre,
                                int& leftOut, int& blockLevels);

    static void connect(const vector<MoLevel>& left,
                        const vector<MoLevel>& centre,
                        const vector<MoLevel>& right,
                        vector<MoConnection>& connections,
                        double cutoff = LINK_SHARE,
                        bool bothSidesQualify = false);

    /**
     * The least share of a molecular orbital, on the shells a column
     * draws, for which connect() draws a line to that column; classify()
     * uses the same number to decide that a level touches both sides.
     */
    static constexpr double LINK_SHARE = 0.05;

    /**
     * A level's share on the shells one column draws: the sum of its
     * per-shell shares, or the column's whole share where there is no
     * per-shell split, -1 where neither was computed.
     */
    static double drawnShare(const MoLevel& level, bool onLeft);

    /**
     * Fold levels ABOVE a cutoff, except ones a caller has protected.
     *
     * @param protect  one per level in `column.levels`, or empty for
     *                 none protected; a protected virtual is kept
     *                 whatever the cutoff says and does not count
     *                 towards hiddenAboveCount -- the "partner always
     *                 shown" rule (#183): a metal-heavy virtual (an
     *                 antibonding partner such as eg-star, a1g-star or
     *                 t1u-star) must not disappear because
     *                 suggestVirtualCutoff() happened to draw the line
     *                 below it.
     */
    static void hideAbove(MoColumn& column, double cutoff,
                          const vector<bool>& protect);
};

#endif
