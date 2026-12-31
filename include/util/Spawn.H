#ifndef SPAWN_HH
#define SPAWN_HH

#include <string>
#include <utility>
#include <vector>

// Starts another program from a list of arguments.  No shell is involved, so
// a space, a quote, a semicolon or a $ in a file name reaches the program as
// it is.  Use this for every program ECCE starts itself; a shell is only for
// a command line the user wrote.  tests/spawn/shell_calls_test.py lists the
// calls that may still use system() or popen().
class Spawn
{
  public:
    enum Stream {
      INHERIT,        // where this program's own goes
      CAPTURE,        // into Result
      DISCARD,        // thrown away
      WITH_OUTPUT     // standard error only: together with standard output
    };

    struct Options {
      std::string dir;            // working directory; empty: this program's
      // Added to this program's environment, or replacing what is there.
      std::vector<std::pair<std::string, std::string> > env;
      std::string input;          // text for standard input
      std::string inputFile;      // or a file; neither: this program's own
      bool        noInput;        // or nothing at all
      std::string outputFile;     // standard output into a file, instead of `out`
      Stream      out;
      Stream      err;
      double      timeout;        // seconds; 0: wait for ever
      Options() : noInput(false), out(CAPTURE), err(INHERIT), timeout(0) {}
    };

    struct Result {
      // The exit status.  As from a shell: 127 when the program could not be
      // started, 128 + the signal when it was killed by one.  -1 on a time-out.
      int         status;
      // The signal that killed it, 0 if it exited (always 0 on Windows).
      int         termSignal;
      bool        started;
      bool        timedOut;
      std::string out, err;       // what was captured
      std::string problem;        // why it did not start, or the time-out
      Result() : status(127), termSignal(0), started(false), timedOut(false) {}
      bool ok() const { return started && status == 0; }
    };

    // Runs argv and waits for it.  argv[0] is a path, or a name found on PATH.
    static Result run(const std::vector<std::string>& argv,
                      const Options& options = Options());

    // Starts argv and returns at once; it may outlive this program.  CAPTURE
    // counts as INHERIT, `input` and `timeout` are not used, and without an
    // inputFile it reads nothing.  False with the reason if it did not start.
    static bool start(const std::vector<std::string>& argv,
                      const Options& options = Options(),
                      std::string* problem = 0);

    // $ECCE_HOME/bin/<name>, or the name alone if it is not there: what
    // Ecce::ecceBinCommand gives, without its quotes.
    static std::string tool(const std::string& name);

    // The start of argv for a script: the script itself, and on Windows,
    // which cannot run one, its interpreter before it.
    static std::vector<std::string> script(const std::string& path);

    // One word of a command line that does go to a shell (on Windows: of a
    // command line), whatever the text holds.
    static std::string shellWord(const std::string& text);
};

#endif
