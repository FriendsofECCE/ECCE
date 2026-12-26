// RemoteInputCheck with this computer's sh as the machine; run by
// verify_remote_test.py: DIR INPUT PARSERS GENSUB [cancel|stagecancel|nologin|drop|gone].
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <thread>
#include <glob.h>
#include <unistd.h>
#include "util/Spawn.H"
#include "wxgui/RemoteInputCheck.H"

using std::string;

struct Here : RemoteInputCheck::Machine {
  bool login = true, drop = false, gone = false, lost = false, opened = false;
  std::atomic<bool> *cancelAt = nullptr;
  bool open(string& why) override
  {
    if (!login) why = "Permission denied";
    lost = false;
    opened = true;
    return login;
  }
  bool put(const std::vector<string>& files, const string& folder, string& why) override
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
    if (gone) _exit(0);                 // the editor ends here
    if (drop) {
      lost = true;
      why = "Connection reset";
      return false;
    }
    return true;
  }
  bool run(const string& script, string& out, int seconds, string& why) override
  {
    if (lost) {
      why = "Not connected";
      return false;
    }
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
  auto staged = std::make_shared<RemoteInputCheck::Staged>();
  staged->dir = argv[1];
  staged->list();
  job.inputs = staged;
  job.dir = staged->dir + "-work";
  std::filesystem::create_directory(job.dir);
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
  here.drop = mode == "drop";
  here.gone = mode == "gone";
  if (mode == "cancel") here.cancelAt = &cancelled;
  if (mode == "stagecancel") {
    // Cancel while the staged files are copied: a large one is the second.
    std::ofstream(staged->dir + "/large").close();
    std::filesystem::resize_file(staged->dir + "/large", 200u << 20);
    staged->files = {"topol.top", "large", "conf.gro"};
    std::thread([&cancelled, first = job.dir + "/topol.top"] {
      while (!std::filesystem::exists(first)) std::this_thread::yield();
      cancelled = true;
    }).detach();
  }
  printf("%s\n", RemoteInputCheck::run(job, here, cancelled).c_str());
  if (here.opened) printf("logged in\n");
  for (const string& f : staged->files)
    if (!std::filesystem::exists(staged->dir + "/" + f)) printf("staged %s is gone\n", f.c_str());
  return 0;
}
