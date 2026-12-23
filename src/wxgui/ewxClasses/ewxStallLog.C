#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "wx/timer.h"

#ifndef _WIN32
#include <cxxabi.h>
#include <dlfcn.h>
#include <execinfo.h>
#include <pthread.h>
#include <signal.h>
#include <unistd.h>
#endif

#include "wxgui/ewxStallLog.H"

namespace
{

const int BEAT_MS = 100;
const int GAP_MS = 300;
const int RESAMPLE_MS = 500;
const int MAX_FRAMES = 64;
const size_t MAX_SAMPLES = 120;

struct Sample { long ms; std::string where; };

std::string gFile, gProgram;
std::atomic<long> gBeat(0);
std::mutex gMutex;              // gSamples and the file
std::vector<Sample> gSamples;
bool gStarted = false;

long now()
{
  using namespace std::chrono;
  static const steady_clock::time_point t0 = steady_clock::now();
  return duration_cast<milliseconds>(steady_clock::now() - t0).count();
}

#ifndef _WIN32

void* gFrames[MAX_FRAMES];
std::atomic<int> gDepth(0);
pthread_t gMain;

void takeStack(int)
{
  const int saved = errno;
  gDepth = backtrace(gFrames, MAX_FRAMES);
  errno = saved;
}

//  Toolkit and system libraries: only the calls between them say what ECCE
//  was doing.
bool toolkit(const char* module)
{
  static const char* const other[] = {
    "libwx_", "libgtk", "libgdk", "libglib", "libgobject", "libgio", "libc.so",
    "libpthread", "libstdc++", "ld-linux", "linux-vdso", "libX11", "libxcb",
    "libcairo", "libpango", "libSystem", "libdyld", 0};
  for (int i = 0; other[i]; i++)
    if (strstr(module, other[i])) return true;
  return false;
}

std::string frameName(void* address, bool& skip)
{
  Dl_info info;
  memset(&info, 0, sizeof info);
  if (!dladdr(address, &info) || !info.dli_fname) { skip = false; return "?"; }
  skip = toolkit(info.dli_fname);
  char buf[64];
  if (info.dli_sname) {
    int status = 0;
    char* plain = abi::__cxa_demangle(info.dli_sname, 0, 0, &status);
    std::string name = status == 0 && plain ? plain : info.dli_sname;
    free(plain);
    const size_t args = name.find('(', 1);
    if (args != std::string::npos) name.erase(args);
    return name;
  }
  const char* base = strrchr(info.dli_fname, '/');
  snprintf(buf, sizeof buf, "+0x%lx",
           (unsigned long)((char*)address - (char*)info.dli_fbase));
  return std::string(base ? base + 1 : info.dli_fname) + buf;
}

//  Innermost call first; one toolkit or system call where the stack starts,
//  then ECCE's own.
std::string where()
{
  gDepth = 0;
  if (pthread_kill(gMain, SIGURG) != 0) return "?";
  for (int i = 0; i < 100 && gDepth == 0; i++)
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  const int depth = gDepth;
  if (!depth) return "?";
  std::string text, inner;
  int shown = 0;
  // 0 is takeStack, 1 the signal trampoline.
  for (int i = 2; i < depth && shown < 14; i++) {
    bool skip = false;
    const std::string name = frameName(gFrames[i], skip);
    if (skip) {
      if (!shown) inner = name;
      continue;
    }
    if (!shown && !inner.empty()) text = inner;
    if (!text.empty()) text += " < ";
    text += name;
    shown++;
  }
  return shown ? text : inner + " (no ECCE call on the stack)";
}

void prepareStacks()
{
  gMain = pthread_self();
  void* first[4];
  backtrace(first, 4);          // loads the unwinder outside the handler
  struct sigaction act;
  memset(&act, 0, sizeof act);
  act.sa_handler = takeStack;
  act.sa_flags = SA_RESTART;
  sigemptyset(&act.sa_mask);
  sigaction(SIGURG, &act, 0);
}

long processId() { return (long)getpid(); }

#else

std::string where() { return "?"; }
void prepareStacks() {}
long processId() { return 0; }

#endif

//  Caller holds gMutex.
void write(long ms, bool over)
{
  FILE* f = fopen(gFile.c_str(), "a");
  if (!f) return;
  char stamp[32];
  const time_t t = time(0);
  strftime(stamp, sizeof stamp, "%Y-%m-%dT%H:%M:%S", localtime(&t));
  std::string text = std::string(stamp) + "\t" + gProgram + "\t" +
                     std::to_string(processId()) + "\t";
  char buf[48];
  snprintf(buf, sizeof buf, "%.2f s\t%s\n", ms / 1000., over ? "gap" : "still");
  text += buf;
  const std::string* last = 0;
  for (const Sample& s : gSamples) {
    if (last && *last == s.where) continue;
    snprintf(buf, sizeof buf, "\t%.1f s\t", s.ms / 1000.);
    text += buf + s.where + "\n";
    last = &s.where;
  }
  fputs(text.c_str(), f);
  fclose(f);
}

class Beat : public wxTimer
{
public:
  void Notify() override
  {
    const long t = now();
    const long gap = t - gBeat.exchange(t);
    std::lock_guard<std::mutex> hold(gMutex);
    if (gap > GAP_MS) {
      write(gap, true);
      gBeat = now();
    }
    gSamples.clear();
  }
};

void watch()
{
  long beat = -1, sampled = 0;
  bool still = false;
  for (;;) {
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    const long last = gBeat, t = now();
    if (last != beat) { beat = last; sampled = 0; still = false; }
    const long gap = t - last;
    if (gap <= GAP_MS || (sampled && gap - sampled < RESAMPLE_MS)) continue;
    sampled = gap;
    const std::string stack = where();
    std::lock_guard<std::mutex> hold(gMutex);
    if (gBeat != last) continue;
    if (gSamples.size() < MAX_SAMPLES) gSamples.push_back({gap, stack});
    //  A pause that never ends is on file too.
    if (gap > 10000 && !still) { write(gap, false); still = true; }
  }
}

}

void ewxStallLog::start(const char* program)
{
  const char* file = getenv("ECCE_STALL_LOG");
  if (!file || !*file || gStarted) return;
  gStarted = true;
  gFile = file;
  gProgram = program;
  prepareStacks();
  gBeat = now();
  //  Both live until the process ends: the watcher is in no destructor's way.
  (new Beat)->Start(BEAT_MS);
  std::thread(watch).detach();
}
