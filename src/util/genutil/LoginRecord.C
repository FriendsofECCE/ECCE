#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "util/Ecce.H"
#include "util/LoginRecord.H"

using std::string;

static string recordDir()
{ return string(Ecce::realUserPrefPath()) + "logins/"; }

// One file per login, so that two programs never rewrite the same list.
static string recordFile(const string& host, const string& user)
{
  const string who = user.empty() ? string(Ecce::realUser()) : user;
  string name;
  for (unsigned char c : who + "@" + host) {
    char hex[8];
    if (isalnum(c) || c == '.' || c == '-' || c == '_' || c == '@')
      name += (char)tolower(c);
    else {
      snprintf(hex, sizeof hex, "%%%02X", c);
      name += hex;
    }
  }
  return recordDir() + name;
}

static bool makeDir()
{
  const string dir = recordDir();
  struct stat st;
  if (stat(dir.c_str(), &st) == 0) return true;
#ifdef _WIN32
  return mkdir(dir.c_str()) == 0;
#else
  return mkdir(dir.c_str(), 0700) == 0;
#endif
}

static void writeRecord(const string& path, const string& state,
                        std::time_t when, std::time_t worked,
                        const string& reason)
{
  if (!makeDir()) return;
  const string part = path + "." + std::to_string((long)getpid()) + ".part";
  {
    std::ofstream out(part.c_str());
    out << state << "\n" << (long long)when << "\n" << (long long)worked
        << "\n" << reason << "\n";
    out.close();
    if (!out) { remove(part.c_str()); return; }
  }
  chmod(part.c_str(), 0600);
#ifdef _WIN32
  remove(path.c_str());          // rename() does not replace a file there
#endif
  if (rename(part.c_str(), path.c_str()) != 0) remove(part.c_str());
}

LoginRecord LoginRecord::read(const string& host, const string& user)
{
  LoginRecord r;
  std::ifstream in(recordFile(host, user).c_str());
  string state, when, worked;
  if (!getline(in, state) || !getline(in, when) || !getline(in, worked))
    return r;
  getline(in, r.reason);
  r.when = (std::time_t)atoll(when.c_str());
  r.worked = (std::time_t)atoll(worked.c_str());
  r.state = state == "worked" ? WORKED : state == "failed" ? FAILED :
            state == "earlier" ? EARLIER : UNTESTED;
  return r;
}

void LoginRecord::record(const string& host, const string& user, bool ok,
                         const string& reason)
{
  const std::time_t now = time(0);
  string line;
  for (unsigned char c : reason.substr(0, reason.find_first_of("\r\n")))
    if (c >= 32 && c != 127) line += (char)c;
  if (line.size() > 300) {
    line.resize(300);
    // never half a UTF-8 character
    while (!line.empty() && ((unsigned char)line.back() & 0xC0) == 0x80)
      line.pop_back();
    if (!line.empty() && ((unsigned char)line.back() & 0x80)) line.pop_back();
  }
  const LoginRecord last = read(host, user);
  // A job monitor or a transfer logs in often: once a minute is enough.
  if (ok && last.state == WORKED && now >= last.when && now - last.when < 60)
    return;
  writeRecord(recordFile(host, user), ok ? "worked" : "failed", now,
              ok ? now : last.worked, ok ? "" : line);
}

void LoginRecord::begin(
    const std::vector<std::pair<string, string> >& hostsAndUsers)
{
  const string mark = recordDir() + "started";
  struct stat st;
  if (stat(mark.c_str(), &st) == 0 || !makeDir()) return;
  for (const auto& hu : hostsAndUsers)
    if (read(hu.first, hu.second).state == UNTESTED)
      writeRecord(recordFile(hu.first, hu.second), "earlier", 0, 0, "");
  writeRecord(mark, "started", time(0), 0, "");
}

static string day(std::time_t t)
{
  char buf[32] = "";
  struct tm *lt = localtime(&t);
  if (lt) strftime(buf, sizeof buf, "%Y-%m-%d %H:%M", lt);
  return buf;
}

string LoginRecord::text() const
{
  switch (state) {
    case WORKED:
      return "Login worked (" + day(when) + ")";
    case FAILED:
      return "Last login failed (" + day(when) + ")" +
             (reason.empty() ? string("") : ":\n" + reason) +
             (worked ? "\nIt last worked " + day(worked) + "." : string(""));
    case EARLIER:
      return "Settings saved, no login recorded yet\n(set up with an "
             "earlier version of ECCE; the next login fills this in)";
    default:
      return "Settings saved, not tested yet";
  }
}
