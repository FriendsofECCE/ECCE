#ifndef GROMACSRUNSETTINGS_HH
#define GROMACSRUNSETTINGS_HH

#include <string>

class MDCompositeModel;
class MdTask;
class TaskJob;

/**
 * The run settings a topology asks for (its "; ECCE-RUN" lines) and the input
 * file of an MD task.  The task editors and every launch call this, so a step
 * that was never opened runs as one that was opened and saved.  No wx.
 */
namespace GromacsRunSettings {

  struct Taken {
    bool changed = false;    ///< the model is another one than before
    bool ready = false;      ///< the input file was written
    std::string said;        ///< one line for the user
    std::string problem;     ///< why they could not be taken over
  };

  /** The comment lines at the top of the topology this task runs with. */
  std::string topologyHead(MdTask *task);

  /** Whether the topology this task runs with asks for settings. */
  bool asked(MdTask *task);

  /** Nothing was changed by the user: ECCE's defaults, or what was taken over
      before.  "Resume" does not count, it is set when a task is made. */
  bool untouched(MdTask *task, MDCompositeModel& model);

  /** Untouched, and taken over from a topology: a task made after this one
      gets its own settings from there, not this one's. */
  bool followsTopology(MdTask *task);

  /** While the settings are untouched, put those of the topology into the
      model; with store also into the task, with its input file.  A task that
      ran, or whose input file was edited by hand, stays as it is. */
  Taken take(MdTask *task, MDCompositeModel& model, bool store);

  /** take() for a task about to be launched. */
  Taken atLaunch(TaskJob *job);

  /** A task without an input file that a launch will write. */
  bool writtenAtLaunch(TaskJob *job);

  /** The input file of the model, as Save writes it.
      @throw IOException if the generator failed */
  std::string inputText(MdTask *task, MDCompositeModel& model);
}

#endif
