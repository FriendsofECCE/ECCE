/**
 * @file
 *
 * ECCE's mdanalysis program run on a GROMACS run's files, as the job script
 * does it (gensub, gromacsMdAnalysis): displacements from the .xtc and, when
 * the .mdp saved velocities, speeds from the .trr.  Used where the job could
 * not run it: an imported run directory and a run whose host lacks ECCE.
 * No wx.
 */
#ifndef MDANALYSISRUN_HH
#define MDANALYSISRUN_HH

#include <string>
#include <vector>

namespace MdAnalysisRun
{
    /// The value of KEY (nstvout, nstxout-compressed ...) in .mdp text; 0 if absent.
    int mdpSteps(const std::string& mdpText, const std::string& key);

    /// $ECCE_HOME/bin/mdanalysis (.exe on Windows).
    std::string program();

    /// The text of ecce-parse-md.txt, or "" when mdanalysis gave nothing.
    /// trr may be ""; work is a writable scratch directory.
    std::string run(const std::string& mda, const std::string& top,
                    const std::string& mdp, const std::string& xtc,
                    const std::string& trr, const std::string& work);

    /// What a code says of its MD runs in <code>.mdsystem, one key a line (#1484).
    struct Offer
    {
        std::string code, trajectory, input, output;
        std::string describe;       ///< script that prints ecce-mdsystem 1, by path
        std::string reader;         ///< or mdanalysis' own option for the input
        std::string noVelocities;   ///< what the Speed panel says without them
        std::vector<std::string> analyses;

        bool offers(const std::string& analysis) const;
    };

    /// The offer of a code by its registered name; false if it has none (GROMACS).
    bool offer(const std::string& code, Offer& found);

    /// As run(), for a code with an offer.
    std::string run(const std::string& mda, const Offer& offer, const std::string& input,
                    const std::string& traj, const std::string& work);
}

#endif
