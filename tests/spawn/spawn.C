// Spawn: arguments reach the program unchanged, streams, environment,
// directory, time limit, exit status.  The test is its own child program.
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <atomic>
#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <direct.h>
#include <fcntl.h>
#include <io.h>
#define getcwd _getcwd
#else
#include <unistd.h>
#include <sys/wait.h>
#endif

#include "util/Spawn.H"

using std::string;
using std::vector;

static int failures = 0;

static void check(bool ok, const string& what)
{
  if (!ok) failures++;
  std::cout << (ok ? "ok   " : "FAIL ") << what << std::endl;
}

static void nap(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

static string slurp(const string& f)
{
  std::ifstream in(f.c_str(), std::ios::binary);
  return string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

static int child(int argc, char **argv)
{
#ifdef _WIN32
  _setmode(0, _O_BINARY); _setmode(1, _O_BINARY); _setmode(2, _O_BINARY);
#endif
  const string what = argv[2];
  if (what == "args") {
    for (int i = 3; i < argc; i++) printf("[%s]\n", argv[i]);
  } else if (what == "exit") {
    return atoi(argv[3]);
  } else if (what == "both") {
    const string line(1023, 'x');
    for (int i = 0; i < 2048; i++) {
      fprintf(stderr, "%s\n", line.c_str());
      fprintf(stdout, "%s\n", line.c_str());
    }
  } else if (what == "cat") {
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, stdin)) > 0) fwrite(buf, 1, n, stdout);
  } else if (what == "env") {
    const char *v = getenv(argv[3]);
    printf("%s", v ? v : "unset");
  } else if (what == "cwd") {
    char buf[4096];
    printf("%s", getcwd(buf, sizeof buf) ? buf : "");
  } else if (what == "sleep") {
    printf("begun\n"); fflush(stdout);
    nap(atoi(argv[3]));
#ifndef _WIN32
  } else if (what == "family") {     // its own child holds the pipe, too
    if (fork() == 0) { nap(20000); _exit(0); }
    nap(20000);
  } else if (what == "die") {
    signal(SIGTERM, SIG_DFL);
    raise(SIGTERM);
#endif
  } else if (what == "touch") {
    nap(200);
    std::ofstream(argv[3]) << "done";
  }
  return 0;
}

int main(int argc, char **argv)
{
  if (argc > 2 && string(argv[1]) == "--child") return child(argc, argv);
  const string self = argv[0];
  auto cmd = [&](vector<string> more) {
    vector<string> a = {self, "--child"};
    a.insert(a.end(), more.begin(), more.end());
    return a;
  };
  typedef std::chrono::steady_clock Clock;
  auto since = [](Clock::time_point t) {
    return std::chrono::duration<double>(Clock::now() - t).count();
  };

  const vector<string> odd = {"a b", "", "it's", "say \"hi\"", "x; touch owned", "$HOME `id`",
                              "\xc3\xa5\xc3\xa4\xc3\xb6 \xce\xb1.xyz", "back\\slash\\",
                              "end\\\"", "*", "100%PATH%", "a&b|c>d", "two\nlines"};
  vector<string> a = {"args"};
  a.insert(a.end(), odd.begin(), odd.end());
  string want;
  for (const string& s : odd) want += "[" + s + "]\n";
  Spawn::Result r = Spawn::run(cmd(a));
  check(r.ok() && r.out == want, "arguments arrive unchanged");

  r = Spawn::run(cmd({"exit", "3"}));
  check(r.started && r.status == 3 && !r.ok(), "exit status");

  r = Spawn::run({"ecce-no-such-program", "x"});
  check(!r.started && r.status == 127 && !r.problem.empty(), "missing program by name");
  r = Spawn::run({"/no/such dir/program"});
  check(!r.started && r.status == 127 && r.problem.find("/no/such dir/program") == 0,
        "missing program by path");
  check(!Spawn::run({}).started, "no program");

  Spawn::Options o;
  o.err = Spawn::CAPTURE;
  o.timeout = 60;
  r = Spawn::run(cmd({"both"}), o);
  check(r.ok() && r.out.size() == 2048 * 1024 && r.err.size() == 2048 * 1024,
        "2 MB on both streams");
  o.err = Spawn::WITH_OUTPUT;
  r = Spawn::run(cmd({"both"}), o);
  check(r.ok() && r.out.size() == 4096 * 1024 && r.err.empty(), "both streams together");
  o.out = o.err = Spawn::DISCARD;
  r = Spawn::run(cmd({"both"}), o);
  check(r.ok() && r.out.empty() && r.err.empty(), "output thrown away");

  o = Spawn::Options();
  o.timeout = 60;
  o.input = string(3000000, 'q') + "\n";
  r = Spawn::run(cmd({"cat"}), o);
  check(r.ok() && r.out == o.input, "3 MB in and out again");
  r = Spawn::run(cmd({"exit", "0"}), o);
  check(r.ok(), "input nobody reads");
  o.input.clear();
  o.noInput = true;
  r = Spawn::run(cmd({"cat"}), o);
  check(r.ok() && r.out.empty(), "no input");

  const string base = "spawn test " + std::to_string((long long)Clock::now()
                                                         .time_since_epoch().count());
  const string in = base + " in's.txt", out = base + " out.txt";
  std::ofstream(in.c_str(), std::ios::binary) << "from a file\n";
  o = Spawn::Options();
  o.inputFile = in;
  o.outputFile = out;
  r = Spawn::run(cmd({"cat"}), o);
  check(r.ok() && slurp(out) == "from a file\n" && r.out.empty(), "files for input and output");
  o.inputFile = base + " missing";
  r = Spawn::run(cmd({"cat"}), o);
  check(!r.started && !r.problem.empty(), "missing input file");
  remove(in.c_str());
  remove(out.c_str());

  o = Spawn::Options();
  o.env.push_back({"ECCE_SPAWN_TEST", "a b='c'"});
  r = Spawn::run(cmd({"env", "ECCE_SPAWN_TEST"}), o);
  check(r.out == "a b='c'", "environment");
  o.env[0].second = "";
  o.env.push_back({"PATH", "/tmp/here"});
  check(Spawn::run(cmd({"env", "PATH"}), o).out == "/tmp/here", "environment replaced");
  check(!getenv("ECCE_SPAWN_TEST"), "own environment untouched");

#ifndef _WIN32
  o = Spawn::Options();
  o.dir = "/usr/share";
  if (self[0] == '/')
    check(Spawn::run(cmd({"cwd"}), o).out == "/usr/share", "working directory");
  o.dir = "/no/such/dir";
  check(!Spawn::run({"/bin/sh", "-c", "exit 0"}, o).started, "missing working directory");
  string line = "printf '[%s]\\n'";
  for (const string& w : odd) line += " " + Spawn::shellWord(w);
  check(Spawn::run({"/bin/sh", "-c", line}).out == want, "words for a shell");
  check(Spawn::run(cmd({"die"})).status == 128 + SIGTERM, "killed by a signal");
#endif

  o = Spawn::Options();
  o.timeout = 0.5;
  Clock::time_point t = Clock::now();
  r = Spawn::run(cmd({"sleep", "20000"}), o);
  check(r.timedOut && r.status == -1 && r.out == "begun\n" && since(t) < 8, "time limit");
#ifndef _WIN32
  t = Clock::now();
  r = Spawn::run(cmd({"family"}), o);
  check(r.timedOut && since(t) < 8, "time limit with a grandchild");
#endif
  o.out = Spawn::DISCARD;
  r = Spawn::run(cmd({"sleep", "20000"}), o);
  check(r.timedOut, "time limit without a pipe");

  const string mark = base + " started";
  t = Clock::now();
  string why;
  check(Spawn::start(cmd({"touch", mark}), Spawn::Options(), &why) && since(t) < 0.19,
        "start returns at once");
  for (int i = 0; i < 100 && slurp(mark) != "done"; i++) nap(50);
  check(slurp(mark) == "done", "and the program runs");
  remove(mark.c_str());
  check(!Spawn::start({"ecce-no-such-program"}, Spawn::Options(), &why) && !why.empty(),
        "start says what is missing");
#ifndef _WIN32
  nap(200);
  check(waitpid(-1, 0, WNOHANG) < 0 && errno == ECHILD, "no zombie left");
#endif
#ifndef _WIN32
  // Programs started side by side: one that lives on must not hold the pipe of
  // another, whose output would then end only with it.
  {
    std::atomic<int> starting(2);
    std::atomic<int> late(0), runs(0);
    std::vector<std::thread> work;
    for (int t = 0; t < 2; t++)
      work.push_back(std::thread([&] {
        for (int i = 0; i < 200; i++) Spawn::start({"sleep", "4"});
        starting--;
      }));
    for (int t = 0; t < 4; t++)
      work.push_back(std::thread([&] {
        while (starting > 0) {
          const auto from = std::chrono::steady_clock::now();
          Spawn::run({"true"});
          late += std::chrono::steady_clock::now() - from > std::chrono::seconds(2);
          runs++;
        }
      }));
    for (auto& t : work) t.join();
    check(late == 0, "no output waits for another program's end (" + std::to_string(late) +
                     " of " + std::to_string(runs) + " did)");
  }
#endif
  std::cout << (failures ? "FAILED" : "all ok") << std::endl;
  return failures ? 1 : 0;
}
