// RemoteInputCheck with this computer's sh as the machine; run by
// verify_remote_test.py: DIR INPUT PARSERS GENSUB [cancel|nologin].
#include <cstdio>
#include <filesystem>
#include <glob.h>
#include "util/Spawn.H"
#include "wxgui/RemoteInputCheck.H"

using std::string;

struct Here : RemoteInputCheck::Machine {
  bool login = true;
  std::atomic<bool> *cancelAt = nullptr;
  bool open(string& why) override
  {
    if (!login) why = "Permission denied";
    return login;
  }
  bool put(const std::vector<string>& files, const string& folder, string&) override
  {
    for (const string& f : files) {     // as RCommand::shellput
      glob_t found;
      const bool none = glob(f.c_str(), 0, NULL, &found) != 0;
      for (size_t i = 0; !none && i < found.gl_pathc; i++)
        std::filesystem::copy(found.gl_pathv[i], folder + "/" +
                              std::filesystem::path(found.gl_pathv[i]).filename().string());
      globfree(&found);
      if (none) return false;
    }
    if (cancelAt) *cancelAt = true;
    return true;
  }
  bool run(const string& script, string& out, int seconds, string& why) override
  {
    Spawn::Options o;
    o.noInput = true;
    o.err = Spawn::WITH_OUTPUT;
    o.timeout = seconds;
    Spawn::Result r = Spawn::run({"sh", "-c", script}, o);
    out = r.out;
    why = r.problem;
    return r.problem.empty();
  }
};

int main(int argc, char **argv)
{
  if (argc < 5) return 2;
  const string parsers = argv[3], mode = argc > 5 ? argv[5] : "";
  RemoteInputCheck::Job job;
  job.dir = argv[1];
  job.input = argv[2];
  job.code = "GROMACS";
  job.machine = "testhost";
  job.launchpp = job.reader = {"python3", parsers + "/gromacs.launchpp"};
  job.gensub = {"python3", argv[4]};
  job.checkScript = parsers + "/gromacs.remotecheck";
  job.limit = RemoteInputCheck::timeLimit();
  std::atomic<bool> cancelled{false};
  Here here;
  here.login = mode != "nologin";
  if (mode == "cancel") here.cancelAt = &cancelled;
  printf("%s\n", RemoteInputCheck::run(job, here, cancelled).c_str());
  return 0;
}
