// BackgroundWork as the panels use it: the "panel" goes while its work runs,
// a newer job replaces an older one, and the program's end. By hand with
// g++ -fsanitize=thread it also shows a race.
#include <atomic>
#include <chrono>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "util/BackgroundWork.H"

static int failures = 0;

static void check(bool ok, const std::string& what)
{
  if (!ok) failures++;
  std::cout << (ok ? "ok   " : "FAIL ") << what << std::endl;
}

static void nap(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

struct Job {
  std::vector<double> in, out;
  std::string message;
  std::atomic<bool> done{false};
};

class Panel {
public:
  void start(int size, int slowMs)
  {
    auto job = std::make_shared<Job>();
    job->in.assign(size, 2.0);
    p_job = job;
    BackgroundWork::start([job, slowMs]() {
      for (double v : job->in) job->out.push_back(v * v);
      nap(slowMs);
      job->message = "ready";
      job->done = true;
    });
  }
  // What the panel's timer does.
  void tick()
  {
    if (!p_job || !p_job->done) return;
    shown = p_job->out.size();
    text = p_job->message;
    p_job.reset();
  }
  size_t shown = 0;
  std::string text;
private:
  std::shared_ptr<Job> p_job;
};

int main()
{
  for (int i = 0; i < 20; i++) {
    std::unique_ptr<Panel> p(new Panel);
    p->start(1000, 20);
    if (i % 2) nap(i);
    p->tick();
  }
  check(BackgroundWork::finish(5000), "20 panels closed while their work ran");

  Panel q;
  q.start(10, 30);
  q.start(20, 1);
  for (int i = 0; i < 400 && q.text.empty(); i++) { nap(5); q.tick(); }
  check(q.shown == 20 && q.text == "ready", "the newer job is the one shown");
  check(BackgroundWork::finish(5000) && BackgroundWork::running() == 0, "all ended");

  BackgroundWork::start([]() { throw std::runtime_error("no"); });
  check(BackgroundWork::finish(5000), "work that throws ends too");

  auto stop = std::make_shared<std::atomic<bool> >(false);
  BackgroundWork::start([stop]() { while (!*stop) nap(5); });
  check(!BackgroundWork::finish(50), "the end does not wait for work that hangs");
  *stop = true;
  check(BackgroundWork::finish(5000), "and sees when it has ended");
  return failures ? 1 : 0;
}
