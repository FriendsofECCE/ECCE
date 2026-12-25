#ifndef LAUNCHBATCH_HH
#define LAUNCHBATCH_HH

#include <map>
#include <string>
#include <vector>

#include "dsm/TaskJob.H"

class TaskJob;
class MachinePreferences;
class EcceMap;
class Launch;

/**
 * Launching calculations with the settings they already store, without the
 * Launcher window (Organizer > Run Mgmt > Launch Selected, #492). No wx: the
 * Organizer drives the steps from a worker thread and does the asking.
 */
class LaunchBatch
{
public:
  struct Plan {
    std::string url, name, machine, queue, wall;
    unsigned long procs;
    bool ready;            // can be submitted from its stored settings
    std::string problem;   // why not, or a check that only warns
    Launchdata data;       // what the launch will use (stored when retarget)
    bool retarget;         // another machine than the one stored
    bool filled;           // a default was filled in and must be stored
    std::string changes;   // what differs from the stored settings
    std::string notes;     // what was filled in or dropped; never blocks
    Plan() : procs(0), ready(false), retarget(false), filled(false) {}
  };

  /** Launch on another machine than the stored one (machine empty: as set up).
      profile "" is the machine's Default. queue and wall (as "D H:M", "H:M" or
      minutes) replace the stored ones; empty keeps them. */
  struct Target {
    std::string machine, profile, queue, wall;
    unsigned long procs;   // 0: not given
    long gpus;             // -1: not given (keep the stored ones)
    std::string gpuType;   // with gpus: "" = any type
    Target();
    bool any() const { return !machine.empty() || !queue.empty() || !wall.empty(); }
  };

  /** The wall time text as the stored "D H:M" form, "" if unreadable. */
  static std::string parseWall(const std::string& text);

  /** A wall time is only needed where a queue manager takes it; a direct
      (Shell) or workstation launch has no limit to pass. */
  static bool wallTimeRequired(MachinePreferences *prefs);
  static bool noWallTime(const std::string& maxwall);

  /** Why a launch that names a queue must not start: ECCE knows no scheduler
      for the machine, so the job would run on it directly, on a cluster on
      the login node. "" when there is a scheduler, or no queue is named. */
  static std::string queueWithoutScheduler(const std::string& machine,
                                           const std::string& queue);
  /** The wall time the Launcher would fill in when none is stored. */
  static std::string defaultWallTime(MachinePreferences *prefs,
                                     const std::string& queue);

  /** What launching `task` would use; problem is set when it cannot. */
  static Plan plan(TaskJob *task, const Target& target = Target());

  /** Registered machines' allocation profile names (Default first). */
  static std::vector<std::string> profileNames(const std::string& machine);

  /** Store the machine and settings of a retargeted plan with the
      calculation, as the Launcher does; true when nothing needs storing. */
  static bool storeTarget(TaskJob *task, const Plan& plan);

  /** The substitutions Launch needs, as WxLauncher::buildArgs sets them. */
  static void buildArgs(TaskJob *task, EcceMap& kvargs);

  /** The queue's request lines and the GPU request (##requestlines##,
      ##gpus##, ##gputype##, ##gpurequest##), for the Launcher too. */
  static void queueArgs(const Launchdata& l, EcceMap& kvargs);

  /** Store the run directory the Launcher would store (rundir + job path). */
  static bool storeRunDirectory(TaskJob *task);

  /** Keep why a submit failed with the calculation: in its run log and in
      runStatusReason, which the Organizer shows. The state is not changed. */
  static void recordFailure(TaskJob *task, const std::string& reason);

  /** A submit that went through removes a reason left by an earlier failure. */
  static void clearFailure(TaskJob *task);

  /** Steps of one launch: begin(), then step() until done() or failed. */
  class Job {
  public:
    // checks: what the jobs of one batch share about their machines
    explicit Job(TaskJob *task, std::map<std::string, std::string> *checks = 0);
    ~Job();
    bool begin(std::string& error);
    bool done() const;
    std::string description() const;
    bool step();                       // false: failed, see message()
    std::string message() const;
    std::string takeWarning();         // launch check text, "" if none
    std::string settingsNote() const;  // taken over from the topology, "" if none
  private:
    TaskJob *p_task;
    Launch *p_launch;
    EcceMap *p_args;
    std::map<std::string, std::string> *p_checks;
  };
};

#endif
