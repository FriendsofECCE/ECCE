#ifndef DOCKSERIES_HH
#define DOCKSERIES_HH

#include <string>
#include <utility>
#include <vector>

class EcceURL;

/**
 * The comparison view of a docking series (#1373): one row per ligand, read
 * from the finished calculations of the folder a docking series was made in.
 * Shared by ecce-dock-compare and the Organizer.  No wx.
 *
 * A Vina score ranks the poses of one ligand well and ranks different ligands
 * against each other poorly: the table is triage, not binding affinity, and
 * says so where it is read.  What the rows share is the point -- one receptor,
 * one search box -- so a member docked in a different box is marked rather
 * than quietly listed beside the others.
 */
namespace DockSeries {

  struct Row {
    std::string name, url;
    std::string state;                 ///< "completed", "not completed", ...
    bool finished = false;
    int poses = 0;
    double best = 0;                   ///< best affinity, kcal/mol
    int within = 0;                    ///< poses within the window of the best
    double spread = 0;                 ///< best to worst pose, kcal/mol
    bool scored = false;               ///< false: no pose, so no score
    bool sameBox = true;               ///< false: docked in a different box
    std::vector<std::string> residues; ///< contacted residues of the best pose
    int contacts = 0;                  ///< residues in contact, before the cap
    //  Over the residues in `residues`, which is the contact ranking's own top
    //  few: a hydrogen bond on a residue below that cut is not counted here.
    int hbonds = 0, saltBridges = 0;
    bool ligandGuessed = false;        ///< the ligand was guessed from the poses
    bool contactsJudged = false;       ///< false: the contacts could not be read
    std::string contactNote;           ///< why not, or what was added
    std::vector<std::pair<std::string, std::string> > measured;  ///< qsar.measured
    std::string note;                  ///< why there is no score, or ""
  };

  struct Report {
    bool ok = false;
    std::string message;               ///< why not, or what was read
    std::string folderUrl;
    std::string box;                   ///< the shared search box, in words
    bool boxShared = true;             ///< false: at least one row has sameBox false
    double window = 1.0;               ///< kcal/mol, for the "within" column
    std::vector<Row> rows;             ///< best affinity first, unscored last
    std::vector<std::string> measuredColumns;   ///< union of the measured keys
  };

  /// Every docking calculation of the folder that holds `at` (or is `at`),
  /// best affinity first.  `window` is the band below the best pose that the
  /// `within` column counts; a hydrogen bond is at most `hbDistance` (D...A,
  /// Angstrom) and `hbAngle` (H-D...A, degrees), util/HBondRule.H.
  Report compare(const EcceURL& at, double window = 1.0, double hbDistance = 3.5,
                 double hbAngle = 30.0);

  /// The sentence that belongs beside the affinity column wherever it is shown.
  const char *caveat(void);
}

#endif
