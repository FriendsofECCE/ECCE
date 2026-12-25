#ifndef UMBRELLAWINDOWS_HH
#define UMBRELLAWINDOWS_HH

#include <string>
#include <vector>

class MdTask;
class MiniJson;
class Resource;
class TaskJob;

/**
 * Umbrella sampling (#762): the window calculations cut from a GROMACS pull
 * run.  Each window is an equilibration task and a production task in the
 * pull task's study, copies of its model with the pull rate 0.  Which pull
 * run a task belongs to is kept in its ecce:umbrella.* properties.
 */
class UmbrellaWindows
{
public:
  struct Window {
    int number;            ///< 1-based
    double distance;       ///< nm, where the pull run was at this window
    double target;         ///< nm, where the window is restrained
    std::string groFile;   ///< local .gro of the whole system with its box
  };

  /** Make the tasks; their names are appended to *names. */
  static bool create(MdTask *pull, const std::vector<Window>& windows,
                     int eqSteps, int prodSteps,
                     std::vector<std::string> *names, std::string *why);

  /** All windows as one calculation (#1506), `<pull>-windows`, run one after
      the other in one job; Ready, not launched.  The windows' structures must
      be in a folder that may be written to and is removed by the caller.
      Windows that such a calculation has finished with the same input are left
      out, and one that holds all the others is made Ready again and returned.
      *made stays 0 when nothing is left to run.  *said tells which it was. */
  static bool createAll(MdTask *pull, const std::vector<Window>& windows,
                        int eqSteps, int prodSteps,
                        Resource **made, std::string *why, std::string *said = 0);

  /** Whether the task runs all windows in one job (createAll). */
  static bool runsAll(const Resource *task);

  /** Reset for Rerun of such a task with finished windows: Ready, with their
      results kept.  False, and nothing done, for any other task. */
  static bool resetKeeping(TaskJob *job, bool *ok, std::string *said);

  /** What that reset keeps, as a sentence for its question; "" for a task
      whose results it removes. */
  static std::string keptByReset(TaskJob *job);

  /** The finished windows whose results the task holds, "<number> <input>"
      each, as the job script reads them (ecce-windows.have). */
  static std::vector<std::string> held(TaskJob *job);

  /** One window, whichever way it is run. */
  struct Row {
    int number = 0;
    double distance = 0;       ///< nm, where it is restrained
    std::string state;         ///< not started, waiting, running, done, failed, stopped, not run
    std::string phase;         ///< equilibration, production; "" for a task of its own
    double ps = 0, length = 0; ///< of that phase; length 0 = not known
    std::string reason;        ///< why it failed
    std::string key;           ///< of a finished one of many: the input it was made with
    Resource *task = 0;
    bool single = true;        ///< a task of its own, not one of many in a job
  };

  /** The windows of the pull run, those of `<pull>-windows` first. */
  static std::vector<Row> rows(MdTask *pull);

  /** The study's tasks of the given role ("prod", "eq" or "windows") for this pull run,
      in window order; also after the study or the pull run was renamed. */
  static std::vector<Resource*> tasks(MdTask *pull, const std::string& role);

  /** Run `ecce-umbrella --json <args>`; false with *why on any failure,
      including an {"error": ...} answer. */
  static bool runCli(const std::vector<std::string>& args, MiniJson *out,
                     std::string *why);

  /** A folder on this machine holding <files> of the task under Outputs/
      (the task's own folder for a local calculation, else a scratch copy). */
  static std::string localFolder(Resource *task,
                                 const std::vector<std::string>& files);

  /** `windows`, or with outDir `extract`, on the pull run. A blank from/to
      is the whole pull. The CLI's answer is in *json. */
  static bool find(MdTask *pull, double spacing, const std::string& from,
                   const std::string& to, const std::string& outDir,
                   std::vector<Window> *windows, MiniJson *json,
                   std::string *why);

  /** `wham` over the finished windows of both kinds, the others named in
      *missing; csv gives the CSV
      text in *csv instead of the JSON. noise (kJ/mol) is the height below
      which a minimum/maximum pair counts as noise; 0 means kT.
      begin (ps) is left out of each window, from its own start. */
  static bool wham(MdTask *pull, double temperature, bool jacobian, double noise,
                   double begin,
                   bool csv, MiniJson *json, std::string *csvText,
                   int *used, std::string *why,
                   std::vector<std::string> *missing = 0);

  static std::string propName(const char *what);
};

#endif
