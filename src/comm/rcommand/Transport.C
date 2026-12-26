#include "comm/Transport.H"

#include <cstdlib>

Transport::~Transport() {}

TransportResult Transport::notSent(TransportResult r, const std::string& host)
{
  if (r.error.empty() || r.timedOut) r.error = "no connection to " + host;
  if (r.error[r.error.size()-1] != '.') r.error += ".";
  r.error += " The command was not sent.";
  r.status = -1;
  r.timedOut = r.lost = false;
  r.out.clear();
  return r;
}

void Transport::setEnv(const std::string& name, const std::string& value)
{
  p_unset.erase(name);
  p_env[name] = value;
}

void Transport::unsetEnv(const std::string& name)
{
  p_env.erase(name);
  p_unset[name] = true;
}

std::string Transport::envKey() const
{
  std::string s;
  for (std::map<std::string, std::string>::const_iterator i = p_env.begin();
       i != p_env.end(); ++i)
    s += i->first + "=" + std::to_string(i->second.size()) + ":" + i->second;
  for (std::map<std::string, bool>::const_iterator i = p_unset.begin();
       i != p_unset.end(); ++i)
    s += "-" + i->first + ";";
  return s;
}

// One word for sh.
static std::string quoted(const std::string& s)
{
  std::string q = "'";
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '\'') q += "'\\''";
    else q += s[i];
  }
  return q + "'";
}

std::string Transport::spawnScript(const std::string& script, const std::string& logFile)
{
  //  macOS has no setsid command; nohup alone keeps the job past the
  //  connection there.  sh -c because the login shell may be csh.  The line
  //  is tagged, as the login shell may print text and numbers of its own.
  return "sh -c " + quoted(
      "s=$(command -v setsid); $s nohup sh -c " + quoted(script) + " >>" +
      (logFile.empty() ? "/dev/null" : quoted(logFile)) +
      " 2>&1 </dev/null & printf '\\nECCE-PID %s\\n' \"$!\"") + "\n";
}

long Transport::spawnedPid(const TransportResult& r, std::string& error, bool* lost)
{
  if (lost) *lost = r.lost;
  const std::string tag = "ECCE-PID ";
  long pid = -1;
  int tags = 0;
  for (size_t at = 0; at < r.out.size();) {
    size_t end = r.out.find('\n', at);
    if (end == std::string::npos) end = r.out.size();
    std::string line = r.out.substr(at, end - at);
    at = end + 1;
    if (!line.empty() && line[line.size()-1] == '\r') line.erase(line.size()-1);
    if (line.compare(0, tag.size(), tag) != 0) continue;
    ++tags;
    const std::string n = line.substr(tag.size());
    if (!n.empty() && n.size() < 10 && n.find_first_not_of("0123456789") == std::string::npos)
      pid = strtol(n.c_str(), 0, 10);
  }
  if (r.status == 0 && r.error.empty() && !r.lost && tags == 1 && pid > 1) return pid;
  // Started, or an answer without a number that can be trusted.
  if (lost && (r.status == 0 || tags > 0)) *lost = true;
  error = !r.error.empty() ? r.error : r.status != 0 ? "spawn failed: " + r.err
        : "no process id returned: " + r.out;
  return -1;
}

std::string Transport::withDir(const std::string& script) const
{
  if (p_dir.empty()) return script;
  return "cd -- " + quoted(p_dir) + " || exit 97\n" + script;
}
