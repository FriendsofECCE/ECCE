#ifndef GROMACSCALC_HH
#define GROMACSCALC_HH

#include <string>
#include <vector>

#include "util/EcceURL.H"
#include "dsm/JCode.H"

class Fragment;
class Resource;
class TaskJob;

/**
 * A single GROMACS calculation made from the user's own files (#1038,
 * content type ecceMdRun): how structures go into and out of it.  Its
 * starting structure is its own .gro input; its final structure is the .gro
 * the run wrote (confout.gro).  No wx: the Organizer and Series use it.
 */
namespace GromacsCalc {

  /** True for a GROMACS calculation made from files. */
  bool isRun(const Resource* r);

  /** The .gro the run starts from (its own input); empty when it has none
      (a run made from a ready .tpr). */
  EcceURL startGro(TaskJob* run);

  /** The file of a type (structure, topology) a launch takes from t: none or
      one.  A task holds up to two: what the user attached (an input) and what
      its run ended with (an output, named resultName).  The task's own start
      is only ever its input; a later task starts from the result when there
      is one.  Launch and the Inputs page must name the same file. */
  std::vector<EcceURL> startFile(TaskJob* t, JCode::CodeFileType type,
                                 bool ownTask, const std::string& resultName);

  /** The .gro a run of the task wrote; empty when it has not run. */
  EcceURL finalGroUrl(TaskJob* run);

  /** The final frame a finished run wrote, "" when it has not run. */
  std::string finalGro(TaskJob* run);

  /** The final frame as a fragment, else the starting .gro, else the task's
      own fragment; 0 when there is none.  The caller deletes it. */
  Fragment* finalFragment(TaskJob* run);

  /** gro with its coordinates replaced by frag's (same atoms in the same
      order, else false with why).  Velocities are dropped, since they
      belong to the old coordinates; the box line is kept. */
  bool replaceCoordinates(const std::string& gro, const Fragment& frag,
                          std::string& out, std::string& why);

  /** The whole molecules that have an atom within `radius` (Angstrom) of atom
      `centre` (from 1) of `frag`, cut with its box by tdat/ClusterCut.H so
      that a molecule the box wraps stays in one piece.  0 with `why` set when
      the atom does not exist, the radius is not positive or there is no box.
      The caller deletes the fragment. */
  Fragment* clusterFragment(const Fragment& frag, int centre, double radius,
                            std::string& why);

  /** Puts frag's coordinates into the run's starting .gro. */
  bool setStructure(TaskJob* run, const Fragment& frag, std::string& why);

  /** The final frame `source` wrote becomes the starting .gro of `run`, whole:
      box and velocities too.  Same atoms in the same order, else false with
      why.  For a copy that still has its outputs, `source` is `run`. */
  bool continueFromFinal(TaskJob* run, TaskJob* source, std::string& why);
}

#endif
