#ifndef REMOTESTEPS_HH
#define REMOTESTEPS_HH

#include <string>
#include <vector>

// Several remote commands sent as one script, each with its own exit status
// and its own output.  A step's end is a line that starts with a random word
// made for this one script, so no path or error text can look like it.
// Every step runs in a subshell: a cd or an exit in it ends with it.
class RemoteSteps {
public:
  RemoteSteps();
  // needed: when this step fails, the ones after it are not run.
  // Returns the step's number, from 0.
  int add(const std::string& script, bool needed = false);
  std::string script() const;

  // Takes the output of script(); false when the answer is not complete.
  bool read(const std::string& output);
  // -1: the step was not run, or no answer came.
  int status(int step) const;
  bool ok(int step) const { return status(step) == 0; }
  std::string text(int step) const;

  // A random word of 32 hexadecimal digits.
  static std::string randomWord();

private:
  struct Step { std::string script; bool needed; int status; std::string text; };
  std::vector<Step> p_steps;
  std::string p_word;
};

#endif
