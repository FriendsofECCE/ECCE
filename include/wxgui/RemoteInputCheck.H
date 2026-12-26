#ifndef REMOTEINPUTCHECK_H
#define REMOTEINPUTCHECK_H

#include <atomic>
#include <memory>
#include <string>
#include <vector>

/// The code's own check of an input (<RemoteCheck>) on a compute machine
/// without a launch, for Verify (#371).  The scripts are the ones Launch
/// uses, so the two say the same; the work is in a folder of its own there,
/// which is removed at the end.  No window and no login of its own: it can
/// run on any thread and with any machine.
class RemoteInputCheck
{
  public:
    /// The files the checks of the window were made on, in a folder of this
    /// computer that goes with the last one who holds this.
    struct Staged {
      std::string dir;
      std::vector<std::string> files;   // names in it: without what a check wrote
      void list();
      Staged() = default;
      Staged(const Staged&) = delete;
      Staged& operator=(const Staged&) = delete;
      ~Staged();
    };

    struct Job {
      std::shared_ptr<const Staged> inputs;   // run() copies them to dir
      std::string dir;           // an empty folder to work in; run() removes it
      std::string input;         // the run-control file in it
      std::string code;          // as in the .edml file
      std::string machine;       // its ECCE name
      std::vector<std::string> launchpp, gensub, reader;   // start of an argv
      std::string checkScript;
      int limit = 30;            // s, for the check on the machine
    };

    /// What run() needs from a machine; an error text is for the user.
    class Machine {
      public:
        virtual ~Machine() {}
        virtual bool open(std::string& why) = 0;
        virtual bool put(const std::vector<std::string>& files, const std::string& folder,
                         std::string& why) = 0;
        /// Runs sh code; false when no complete answer came.
        virtual bool run(const std::string& script, std::string& out, int seconds,
                         std::string& why) = 0;
    };

    /// The text for the user; "" when cancelled.
    static std::string run(const Job& job, Machine& on, const std::atomic<bool>& cancelled);

    /// Seconds Launch gives the same check (ECCE_REMOTE_CHECK_TIMEOUT).
    static int timeLimit();
};

#endif
