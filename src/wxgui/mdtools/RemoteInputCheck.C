#include "wxgui/RemoteInputCheck.H"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include "util/Spawn.H"

using std::string;
using std::vector;
namespace fs = std::filesystem;

namespace {

string trimmed(const string& s)
{
  const size_t a = s.find_first_not_of(" \n"), b = s.find_last_not_of(" \n");
  return a == string::npos ? "" : s.substr(a, b - a + 1);
}

Spawn::Result local(vector<string> argv, const vector<string>& more, const string& dir)
{
  argv.insert(argv.end(), more.begin(), more.end());
  Spawn::Options o;
  o.dir = dir;
  o.noInput = true;
  o.err = Spawn::WITH_OUTPUT;
  o.timeout = 60;
  // Also when this computer has GROMACS: the machine's is the one asked for.
  o.env.push_back(std::make_pair(string("ECCE_REMOTE_CHECK"), string("1")));
  Spawn::Result r = Spawn::run(argv, o);
  r.out.erase(std::remove(r.out.begin(), r.out.end(), '\r'), r.out.end());
  return r;
}

string quoted(const string& s)
{
  string q = "'";
  for (char c : s) q += c == '\'' ? string("'\\''") : string(1, c);
  return q + "'";
}

// Names a folder that can be made there, and removes what a check left there
// more than a day ago (its connection or ECCE ended): only our own folders,
// with a name as made here.  A relative $TMPDIR would depend on the login.
const char *const FIND_FOLDER = R"sh(umask 077; use=
nl='
'
for d in "${TMPDIR:-/tmp}" /tmp "$HOME"; do
  case $d in *"$nl"*) continue;; /*) ;; *) continue;; esac
  for f in "$d"/ecce-verify-*; do
    expr "${f##*/}" : 'ecce-verify-[0-9][0-9]*-[0-9][0-9]*$' >/dev/null || continue
    old=$(find "$f" -prune -type d -user "$(id -u)" -mtime +0 2>/dev/null)
    [ -z "$old" ] || rm -rf "$f"
  done
  [ -z "$use" ] || continue
  f=$d/ecce-verify-$$-$(date +%s)
  mkdir "$f" 2>/dev/null && rmdir "$f" && use=$f
done
[ -z "$use" ] || echo "FOLDER $use")sh";

// The answer to FIND_FOLDER; "" unless absolute and with a name as made there.
string folderIn(string out)
{
  out.erase(std::remove(out.begin(), out.end(), '\r'), out.end());
  const size_t at = out.find("FOLDER /"), end = at == string::npos ? at : out.find('\n', at);
  if (at == string::npos) return "";
  const string path = out.substr(at + 7, end == string::npos ? end : end - at - 7);
  const string name = path.substr(path.rfind('/') + 1), ours = "ecce-verify-";
  return name.compare(0, ours.size(), ours) == 0 && name.size() > ours.size() &&
         name.find_first_not_of("0123456789-", ours.size()) == string::npos ? path : "";
}

struct Folder {           // of this computer; gone however the check ends
  const string path;
  ~Folder() { std::error_code e; fs::remove_all(fs::u8path(path), e); }
};

string check(const RemoteInputCheck::Job& job, RemoteInputCheck::Machine& on,
             const std::atomic<bool>& cancelled)
{
  const string notRun = "The input was not checked on " + job.machine + ": ";
  for (const string& f : job.inputs->files) {
    if (cancelled) return "";
    std::error_code e;
    fs::copy_file(fs::u8path(job.inputs->dir + "/" + f), fs::u8path(job.dir + "/" + f), e);
    if (e) return notRun + f + " could not be copied: " + e.message();
  }
  if (cancelled) return "";
  std::ofstream(fs::u8path(job.dir + "/ecce-check.params")) << "inputFile: " << job.input << "\n";
  Spawn::Result r = local(job.launchpp, {"-p", "ecce-check.params"}, job.dir);
  if (!r.ok()) return notRun + "\n" + trimmed(r.out + "\n" + r.problem);
  if (r.out.find("ECCE-REMOTE-CHECK") == string::npos)
    return "There is nothing for " + job.code + " to check on " + job.machine + " yet.\n" +
           trimmed(r.out.substr(0, r.out.find("ECCE-LAUNCH-WARNING")));
  // The copy to the machine reads wildcards in a path of this computer.
#ifdef _WIN32
  const char *const wild = "*?[";
#else
  const char *const wild = "*?[\\";
#endif
  if (job.dir.find_first_of(wild) != string::npos)
    return notRun + "files cannot be copied from the temporary folder " + job.dir +
           ", whose name has one of the characters " + wild + ".";
  vector<string> files;             // names
  for (const auto& f : fs::directory_iterator(fs::u8path(job.dir)))
    if (f.is_regular_file() && f.path().filename() != "ecce-check.params")
      files.push_back(f.path().filename().u8string());

  string why, out;
  if (cancelled) return "";
  if (!on.open(why))
    return notRun + trimmed(why) + "\nIf " + job.machine +
           " wants a password, log in to it from Launch first, then check again.";
  if (cancelled) return "";
  if (!on.run(FIND_FOLDER, out, 30, why)) return notRun + trimmed(why);
  const string folder = folderIn(out), noFolder = "no temporary folder could be made there.";
  if (folder.empty()) return notRun + noFolder;
  r = local(job.gensub, {"-Q", "sh", "-H", job.machine, "-c", job.code, "-r", folder,
                         "-i", job.input, "-o", "ecce-check.log", "-S", "check", "-C", "check",
                         "-f", job.dir + "/ecce-check.job", "-k", job.checkScript}, job.dir);
  const string script = job.dir + "/ecce-check.sh";
  if (!fs::exists(fs::u8path(script)))
    return notRun + "\n" + trimmed(r.out + "\n" + r.problem);
  if (cancelled) return "";

  // The folder exists from here on only: every return below removes it.
  const string remove = "cd /; rm -rf " + quoted(folder);
  auto leave = [&](const string& text) {
    string o, w;
    // Again on a new login when the connection was lost.
    if (!on.run(remove, o, 30, w) && !(on.open(w) && on.run(remove, o, 30, w)))
      return text + (text.empty() ? "" : "\n") + "The folder " + folder + " on " + job.machine +
             " could not be removed: " + trimmed(w) +
             "\nA check there on a later day removes it.";
    return text;
  };
  if (!on.run("umask 077; mkdir " + quoted(folder) + " && echo FOLDER-MADE", out, 30, why))
    return leave(notRun + trimmed(why));
  if (out.find("FOLDER-MADE") == string::npos) return notRun + noFolder;
  files.push_back("ecce-check.sh");
  // They travel under plain names, as a name can have wildcards too.
  string names;
  for (size_t i = 0; i < files.size(); i++) {
    if (cancelled) return leave("");
    const string plain = "ecce-send-" + std::to_string(i), copy = job.dir + "/" + plain;
    std::error_code e;
    fs::copy_file(fs::u8path(job.dir + "/" + files[i]), fs::u8path(copy), e);
    if (e) why = e.message();
    if (e || !on.put({copy}, folder, why))
      return leave(notRun + files[i] + " could not be copied. " + trimmed(why));
    fs::remove(fs::u8path(copy), e);
    names += "mv " + plain + " " + quoted("./" + files[i]) + " && ";
  }
  if (cancelled) return leave("");
  // The trap: the folder also goes when the connection ends in the middle.
  const bool ran = on.run("trap " + quoted(remove) + " 0; trap 'exit 1' 1 2 13 15\ncd " +
                          quoted(folder) + " && " + names + "sh ./ecce-check.sh " + std::to_string(job.limit),
                          out, job.limit + 15, why);
  if (cancelled || !ran) return leave(cancelled ? "" : notRun + trimmed(why));

  out.erase(std::remove(out.begin(), out.end(), '\r'), out.end());
  const string begin = "ECCE-CHECK-BEGIN\n", ready = "ECCE-CHECK-READY\n", finish = "ECCE-CHECK-END ";
  const size_t from = out.find(begin), start = out.find(ready), to = out.rfind(finish);
  const int status = to == string::npos ? 125 : atoi(out.c_str() + to + finish.size());
  if (status == 124)
    return leave(notRun + "the check took more than " + std::to_string(job.limit) + " s.");
  const bool judged = from != string::npos && start != string::npos && to != string::npos &&
                      from < start && start < to && (status < 125 || status > 127);
  const size_t text = start != string::npos ? start + ready.size() :
                      from != string::npos ? from + begin.size() : 0;
  const string said = to != string::npos && to > text ? out.substr(text, to - text) : "";
  if (!judged) return leave(notRun + "the check could not be run there.\n" + trimmed(said));

  std::ofstream(fs::u8path(job.dir + "/ecce-check.txt"), std::ios::binary) << status << "\n" << said;
  r = local(job.reader, {"-r", "ecce-check.txt"}, job.dir);
  string answer = r.ok() ? r.out : said;
  const string warning = "ECCE-LAUNCH-WARNING\n", original = "ECCE-ORIGINAL-MESSAGE\n";
  size_t mark = answer.find(warning);
  if (mark != string::npos) answer.erase(0, mark + warning.size());
  mark = answer.find(original);
  if (mark != string::npos)
    answer.replace(mark, original.size(), "\n" + job.code + "'s own message:\n\n");
  return leave(trimmed(answer));
}

}

void RemoteInputCheck::Staged::list()
{
  files.clear();
  std::error_code e;
  for (fs::directory_iterator f(fs::u8path(dir), e), end; !e && f != end; f.increment(e))
    if (f->is_regular_file()) files.push_back(f->path().filename().u8string());
}

RemoteInputCheck::Staged::~Staged()
{
  std::error_code e;
  if (!dir.empty()) fs::remove_all(fs::u8path(dir), e);
}

string RemoteInputCheck::run(const Job& job, Machine& on, const std::atomic<bool>& cancelled)
{
  Folder mine{job.dir};
  return check(job, on, cancelled);
}

int RemoteInputCheck::timeLimit()
{
  const char *set = getenv("ECCE_REMOTE_CHECK_TIMEOUT");
  const int limit = set ? atoi(set) : 30;
  return limit < 1 ? 30 : limit;
}
