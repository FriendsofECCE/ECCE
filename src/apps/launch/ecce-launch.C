/*
 * ecce-launch [on=MACHINE] [profile=NAME] [queue=Q] [wall=TIME] [procs=N] [gpus=N[:TYPE]] <calculation path or URL>...  (#687)
 *
 * Launches Ready calculations with their stored settings inside the running
 * session: the request goes to the Organizer over the session's broker and
 * the Organizer's Launch Selected does the work, so its tree, the shared ssh
 * connection and the job monitors are the ones the user sees.
 *
 * Prints "name: job id N" or "name: not launched: reason" per calculation,
 * with "name: note: ..." before it for a setting that was filled in or
 * dropped (no stored queue, a machine that passes no time limit).
 * Every calculation given gets one line, also when ECCE gives no answer; the
 * line comes as soon as that calculation is submitted. Ctrl-C lets the one in
 * hand finish, submits no more and names both groups; a second Ctrl-C leaves
 * at once.
 * --move on=M: a Submitted calculation whose Slurm job is still pending is
 * cancelled and submitted on M (#830); lines read "not moved: ..." if refused.
 * Exit 4: nothing has happened for 10 minutes (it may have been carried out); 5: the Organizer ended before answering. Exit 0: all launched; 1: some were not; 2: no running
 * ECCE session; 3: the Organizer is busy with a Launch Selected batch;
 * 64: usage.
 */
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <climits>
#include <thread>
#include <csignal>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "tdat/AuthCache.H"
#include "util/Ecce.H"
#include "util/JMSMessage.H"
#include "util/JMSPublisher.H"
#include "util/JMSSubscriber.H"
#include "util/LocalData.H"
#include "util/MqttLink.H"
#include "util/SessionLease.H"

using std::string;
using std::vector;

namespace {

const char *const kNoAnswer =
    "nothing has happened for 10 minutes; it may have been carried out — check before repeating";
const char *const kOrganizerEnded =
    "the Organizer ended before answering; the request may have been carried out — check before repeating";
const int kAckSeconds = 8;          // an Organizer answers at once
const int kQuietSeconds = 10 * 60;  // since the Organizer last said something

string gReplyId;
bool gAck = false, gDone = false, gBusy = false, gQueued = false;
bool gMove = false, gAllOk = true;
bool gHeard = false;               // a sign of life since the last look
vector<string> gPrinted;           // lines printed already, as they came
vector<string> gAnswered, gSubmitted, gNot;   // names, in the order they came
volatile std::sig_atomic_t gInterrupts = 0;

void onInterrupt(int)
{
  gInterrupts = gInterrupts + 1;
  std::signal(SIGINT, onInterrupt);   // Windows drops the handler after one
}

void printLine(const string& line)
{
  size_t a = line.find('\t');
  size_t b = a == string::npos ? a : line.find('\t', a + 1);
  if (b == string::npos) { std::cout << line << std::endl; gAllOk = false; return; }
  const string name = line.substr(0, a), ok = line.substr(a + 1, b - a - 1),
               text = line.substr(b + 1);
  if (ok == "warn") { std::cout << name << ": note: " << text << std::endl; return; }
  gAnswered.push_back(name);
  if (ok == "ok") {
    gSubmitted.push_back(name);
    std::cout << name << ": job id " << text << std::endl;
  } else {
    gNot.push_back(name);
    gAllOk = false;
    std::cout << name << (gMove ? ": not moved: " : ": not launched: ") << text << std::endl;
  }
}

void replyCB(JMSMessage& msg)
{
  string kind = msg.getProperty("kind");
  //  A batch is going on, ours or the one we wait behind.
  if (kind == "working") { gHeard = true; return; }
  if (msg.getProperty("reply_id") != gReplyId) return;
  gHeard = true;
  if (kind == "ack") { gAck = true; if (msg.getProperty("queued") == "1") gQueued = true; return; }
  int n = msg.getIntProperty("n");
  vector<string> before;
  if (kind != "progress") before.swap(gPrinted);   // the answer repeats them
  for (int i = 0; i < n; i++) {
    const string line = msg.getProperty("line" + std::to_string(i));
    auto seen = std::find(before.begin(), before.end(), line);
    if (seen != before.end()) { before.erase(seen); continue; }
    printLine(line);
    if (kind == "progress") gPrinted.push_back(line);
  }
  gAck = true;
  if (kind == "progress") return;
  if (kind == "busy") gBusy = true;
  gDone = true;
}

int notRunning()
{
  std::cerr << "ECCE is not running: start ECCE first" << std::endl;
  return 2;
}

// The session this account runs: the id in the environment, else the newest
// one (what ecce-<app> wrappers join). "" if none has a broker file.
string sessionKey()
{
  string key = Ecce::sessionKey();
  if (key.empty()) {
    std::ifstream pointer(Ecce::sessionPointerFile());
    string id;
    if (pointer && std::getline(pointer, id) && Ecce::validSessionId(id)) {
      key = Ecce::sessionKeyFor(id);
      setenv("ECCE_SESSION_ID", id.c_str(), 1);
    }
  }
  struct stat st;
  if (key.empty() ||
      stat((string(Ecce::realUserPrefPath()) + "broker_" + key).c_str(), &st) != 0)
    return "";
  return key;
}

// A path inside the data folder is the calculation's URL there.
bool toUrl(const string& arg, string& url, string& why)
{
  return LocalData::toUrl(arg, url, why);
}

// The name the Organizer's lines use for a calculation: its folder name.
string leafOf(const string& url)
{
  string u = url;
  while (u.size() > 1 && u.back() == '/') u.pop_back();
  size_t slash = u.rfind('/');
  return slash == string::npos ? u : u.substr(slash + 1);
}

// The request has gone out, so a busy Organizer may still submit these later
// (it defers broker messages during a launch): never say "not launched".
void unanswered(const vector<string>& given, const vector<string>& urls,
                const string& why)
{
  for (size_t i = 0; i < urls.size(); i++)
    std::cout << given[i] << ": submitted? " << why
              << ": check the Organizer and the queue (job name submit__"
              << leafOf(urls[i]) << ") before launching it again" << std::endl;
}

//  The calculations given that have no line yet. Names are compared only when
//  some are missing, as a stored name need not equal its folder name.
void withoutLine(const vector<string>& given, const vector<string>& urls,
                 vector<string>& missingGiven, vector<string>& missingUrls)
{
  if (gAnswered.size() >= urls.size()) return;
  vector<string> left = gAnswered;    // two folders may hold the same name
  for (size_t i = 0; i < urls.size(); i++) {
    auto it = std::find_if(left.begin(), left.end(), [&](const string& n) {
      return n == leafOf(urls[i]) || n == urls[i]; });
    if (it != left.end()) { left.erase(it); continue; }
    missingGiven.push_back(given[i]);
    missingUrls.push_back(urls[i]);
  }
}

string joined(const vector<string>& names)
{
  string s;
  for (const string& n : names) s += (s.empty() ? "" : ", ") + n;
  return s.empty() ? "none" : s;
}

//  After Ctrl-C: both groups by name; `unknown` has no answer from ECCE.
void sayStopped(const vector<string>& unknown)
{
  std::cerr << "ecce-launch: stopped.\n  " << (gMove ? "Moved: " : "Submitted: ")
            << joined(gSubmitted) << "\n  " << (gMove ? "Not moved: " : "Not submitted: ")
            << joined(gNot) << std::endl;
  if (!unknown.empty())
    std::cerr << "  No answer yet, may have been submitted: " << joined(unknown) << std::endl;
}

}  // namespace

int main(int argc, char **argv)
{
  // Run from a terminal there is no wrapper (#1287).
  Ecce::commandEnvironment();

  string on, profile, queue, wall, procs, gpus, gpuType;
  bool move = false;
  vector<string> args;
  for (int i = 1; i < argc; i++) {
    string a = argv[i];
    if (a.compare(0, 3, "on=") == 0) on = a.substr(3);
    else if (a.compare(0, 8, "profile=") == 0) profile = a.substr(8);
    else if (a.compare(0, 6, "queue=") == 0) queue = a.substr(6);
    else if (a.compare(0, 5, "wall=") == 0) wall = a.substr(5);
    else if (a.compare(0, 6, "procs=") == 0) {
      procs = a.substr(6);
      char *e = 0;
      long n = strtol(procs.c_str(), &e, 10);
      if (procs.empty() || *e || n < 1) {
        std::cerr << "ecce-launch: procs= needs a whole number of cores, 1 or more" << std::endl;
        return 64;
      }
    }
    else if (a.compare(0, 5, "gpus=") == 0) {
      //  gpus=N or gpus=N:TYPE; gpus=0 drops a stored request.
      gpus = a.substr(5);
      size_t colon = gpus.find(':');
      if (colon != string::npos) { gpuType = gpus.substr(colon + 1); gpus.erase(colon); }
      char *e = 0;
      long n = strtol(gpus.c_str(), &e, 10);
      if (gpus.empty() || *e || n < 0 || (colon != string::npos && gpuType.empty())) {
        std::cerr << "ecce-launch: gpus= needs a whole number, 0 or more, optionally :TYPE (gpus=1:h100)" << std::endl;
        return 64;
      }
    }
    else if (a == "--move") move = true;
    // Batch submission already accepts size warnings without a dialog.
    else if (a == "--accept-large-qm") continue;
    else if (a == "--help" || a == "-h") {
      std::cout << "usage: ecce-launch [--move] [--accept-large-qm] [on=MACHINE] "
                   "[profile=NAME] [queue=QUEUE] [wall=H:MM] [procs=N] [gpus=N[:TYPE]] <calculation path or URL>...\n"
                   "  --accept-large-qm  Accept the Large ECCE-QM calculation warning.\n"
                   "                     Batch launches already accept it; this makes consent explicit.\n"
                   "  procs=N            Cores to use; checked against the queue's limits.\n"
                   "                     With none stored, on= fills the machine's default.\n"
                   "  gpus=N[:TYPE]      GPUs to request (gpus=1:h100); 0 drops a stored request.\n"
                   "                     Checked against the queue's GPU limit.\n"
                   "  --move             Move a pending Slurm job; needs on=MACHINE.\n";
      return 0;
    }
    else args.push_back(a);
  }
  if (args.empty() || (move && on.empty())) {
    std::cerr << "usage: ecce-launch [--move] [--accept-large-qm] [on=MACHINE] [profile=NAME] [queue=QUEUE] "
                 "[wall=H:MM] [procs=N] [gpus=N[:TYPE]] <calculation path or URL>...\n"
                 "       --move needs on=MACHINE" << std::endl;
    return 64;
  }

  const string sessKey = sessionKey();
  if (sessKey.empty()) return notRunning();

  gMove = move;
  vector<string> urls, given;
  for (size_t i = 0; i < args.size(); i++) {
    string url, why;
    if (toUrl(args[i], url, why)) { urls.push_back(url); given.push_back(args[i]); }
    else {
      std::cout << args[i] << ": not launched: " << why << std::endl;
      gNot.push_back(args[i]);
      gAllOk = false;
    }
  }
  if (urls.empty()) return 1;

  // Needed for a session on a TCP broker (central server), where the
  // account's data server login is the broker login.
  MqttLink::setCredentialProvider(AuthCache::brokerCredential);

  JMSSubscriber sub("EcceLaunch");
  if (!sub.messagingEnabled() || !sub.subscribe("ecce_launch_reply", replyCB) ||
      !sub.startSubscriber())
    return notRunning();

  using clock = std::chrono::steady_clock;
  auto end = clock::now() + std::chrono::seconds(kAckSeconds);
  while (!MqttLink::instance().connected() && clock::now() < end) std::this_thread::sleep_for(std::chrono::milliseconds(50));
  if (!MqttLink::instance().connected()) return notRunning();

  gReplyId = std::to_string(getpid()) + "-" + std::to_string(time(0));
  // Armed before the request: the pid that will answer it (#816).
  SessionLease::ProgramWatch organizer(sessKey, "organizer");
  organizer.arm();
  JMSPublisher pub("EcceLaunch");
  JMSMessage *msg = pub.newMessage();
  msg->addProperty("reply_id", gReplyId);
  msg->addProperty("on", on);
  msg->addProperty("profile", profile);
  msg->addProperty("queue", queue);
  msg->addProperty("wall", wall);
  msg->addProperty("procs", procs);
  msg->addProperty("gpus", gpus);
  msg->addProperty("gputype", gpuType);
  msg->addProperty("move", move ? "yes" : "no");
  msg->addProperty("progress", "1");
  msg->addIntProperty("n", (int)urls.size());
  for (size_t i = 0; i < urls.size(); i++)
    msg->addProperty("url" + std::to_string(i), urls[i]);
  std::signal(SIGINT, onInterrupt);
  bool sent = pub.publish("ecce_launch_request", *msg);
  delete msg;
  if (!sent) return notRunning();

  end = clock::now() + std::chrono::seconds(kAckSeconds);
  bool organizerEnded = false;
  bool timedOut = false, acknowledged = false, leaving = false;
  int interruptsSeen = 0;
  while (!gDone) {
    sub.processMessage();
    if (gAck && gHeard) end = clock::now() + std::chrono::seconds(kQuietSeconds);
    gHeard = false;
    if (!gDone && clock::now() >= end) { timedOut = true; break; }
    if (!gDone && gInterrupts > interruptsSeen) {
      if (interruptsSeen > 0) { leaving = true; break; }
      interruptsSeen = 1;
      JMSMessage *stop = pub.newMessage();
      stop->addProperty("reply_id", gReplyId);
      pub.publish("ecce_launch_cancel", *stop);
      delete stop;
      std::cerr << "ecce-launch: stopping after the calculation being submitted; "
                   "press Ctrl-C again to leave at once" << std::endl;
    }
    if (gDone) break;
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    if (gAck && !gDone && organizer.gone()) { organizerEnded = true; break; }
    if (gAck && !gDone && !acknowledged) {
      acknowledged = true;
      if (gQueued)
        std::cerr << "ecce-launch: queued behind a launch that is running; waiting"
                  << std::endl;
    }
  }
  vector<string> missingGiven, missingUrls;
  withoutLine(given, urls, missingGiven, missingUrls);
  if (leaving) {
    sayStopped(missingGiven);
    return 4;
  }
  if (organizerEnded) {
    std::cerr << "ecce-launch: " << kOrganizerEnded << std::endl;
    if (!gAnswered.empty() && !missingGiven.empty())
      std::cerr << "  No answer for: " << joined(missingGiven) << std::endl;
    return 5;
  }
  if (timedOut) {
    if (!gAck) return notRunning();
    for (size_t i = 0; i < missingUrls.size(); i++)
      std::cout << missingGiven[i] << ": " << kNoAnswer << " (job name submit__"
                << leafOf(missingUrls[i]) << ")" << std::endl;
    return 4;  // no answer: may have been carried out
  }
  if (gBusy) {
    std::cerr << "ecce-launch: ECCE is submitting a Launch Selected batch; "
                 "try again when it has finished" << std::endl;
    return 3;
  }

  if (!missingUrls.empty()) {
    unanswered(missingGiven, missingUrls, "ECCE's answer has no line for it");
    gAllOk = false;
  }
  if (gInterrupts > 0) sayStopped(missingGiven);
  return gAllOk ? 0 : 1;
}
