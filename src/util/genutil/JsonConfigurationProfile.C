#include "util/JsonConfigurationProfile.H"
#include "util/SecretMask.H"

#include "util/MiniJson.H"

#include <cstdio>
#include <climits>
#include <cstdlib>
#include <fstream>
#include <regex>
#include <sstream>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

using std::string;
using std::vector;

namespace {

string quote(const string& s)
{
  string out = "\"";
  for (size_t i = 0; i < s.size(); ++i) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\b': out += "\\b"; break;
      case '\f': out += "\\f"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char hex[7];
          snprintf(hex, sizeof(hex), "\\u%04x", c);
          out += hex;
        } else out += static_cast<char>(c);
    }
  }
  out += '"';
  return out;
}

string lower(const string& s)
{
  string out = s;
  for (size_t i = 0; i < out.size(); ++i)
    if (out[i] >= 'A' && out[i] <= 'Z') out[i] += 'a' - 'A';
  return out;
}

// What a file may hold to be read; one that is written holds less.
bool readable(const string& value)
{
  if (value.find('\0') != string::npos) return false;
  static const std::regex placeholder(
      "(--account[= ]+|\\baccount=)?\"?\\$(\\{account\\}|account\\b)\"?",
      std::regex::icase);
  static const std::regex project(
      "(^|\n)[ \t]*#(SBATCH|PBS|MSUB|\\$)[ \t]+-A[ \t]*[^ \t\r\n]");
  const string bare = std::regex_replace(value, placeholder, "");
  const string text = lower(bare);
  const char* const sensitive[] = {
    "password", "passwd", "passphrase", "credential", "token", "secret",
    "private key", "api_key", "apikey", "username", "user=", "--account",
    "account="
  };
  for (size_t i = 0; i < sizeof(sensitive)/sizeof(sensitive[0]); ++i)
    if (text.find(sensitive[i]) != string::npos) return false;
  size_t account = text.find("account");
  while (account != string::npos) {
    const size_t end = account + 7;
    const bool leftBoundary = account == 0 ||
        !((text[account - 1] >= 'a' && text[account - 1] <= 'z'));
    const bool rightBoundary = end == text.size() ||
        !(text[end] >= 'a' && text[end] <= 'z');
    if (leftBoundary && rightBoundary) return false;
    account = text.find("account", end);
  }
  return !std::regex_search(bare, project);
}

bool safeCodeText(const string& value, bool saving)
{
  return saving ? JsonConfigurationProfile::shareable(value) : readable(value);
}

bool validEnvironment(const string& value)
{
  std::istringstream lines(value);
  string line;
  while (std::getline(lines, line)) {
    const size_t first = line.find_first_not_of(" \t\r");
    if (first == string::npos) continue;
    const size_t last = line.find_last_not_of(" \t\r");
    line = line.substr(first, last - first + 1);
    const size_t split = line.find_first_of(" \t");
    if (split == string::npos || split == 0) return false;
    const string name = line.substr(0, split);
    if (!((name[0] >= 'A' && name[0] <= 'Z') ||
          (name[0] >= 'a' && name[0] <= 'z') || name[0] == '_')) return false;
    for (size_t i = 1; i < name.size(); ++i)
      if (!((name[i] >= 'A' && name[i] <= 'Z') ||
            (name[i] >= 'a' && name[i] <= 'z') ||
            (name[i] >= '0' && name[i] <= '9') || name[i] == '_')) return false;
  }
  return true;
}

bool validCodeBlock(const string& value)
{
  if (value == "-") return false;
  if (value.find('\n') == string::npos && value.find('{') == string::npos)
    return true;
  std::istringstream lines(value);
  string line;
  while (std::getline(lines, line))
    if (!line.empty() && line[0] == '}') return false;
  return true;
}

// The settings an ECCE before revision 4 takes; it refuses a file that has
// others under "settings", so those go under "moreSettings".
bool firstSetting(const string& key)
{
  static const char* const first[] = {
    "shell", "sourcefile", "allocationcommand", "frontendmachine",
    "frontendbypass", "perlpath", "pythonpath", "qmgrpath", "libpath",
    "xappspath", "noremoteaccess", "usersubmit", "singleconnect",
    "checkscratch", "issamedomain" };
  const string k = lower(key);
  for (size_t i = 0; i < sizeof(first)/sizeof(first[0]); ++i)
    if (k == first[i]) return true;
  return false;
}

bool listed(const vector<string>& names, const string& key)
{
  for (size_t i = 0; i < names.size(); ++i)
    if (lower(names[i]) == lower(key)) return true;
  return false;
}

bool validSettings(const vector<JsonConfigurationProfile::Setting>& settings,
                   const vector<string>& names, string& error, bool saving)
{
  for (size_t j = 0; j < settings.size(); ++j) {
    const JsonConfigurationProfile::Setting& s = settings[j];
    if (!listed(names, s.name) || s.value.empty() ||
        (saving && !JsonConfigurationProfile::shareable(s.value)) || !validCodeBlock(s.value) ||
        (firstSetting(s.name) &&
         s.value.find_first_of("\r\n") != string::npos)) {
      error = "The setting '" + s.name + "' is not allowed in a configuration file.";
      return false;
    }
    for (size_t prior = 0; prior < j; ++prior)
      if (lower(settings[prior].name) == lower(s.name)) {
        error = "The setting '" + s.name + "' appears more than once.";
        return false;
      }
  }
  return true;
}

void writeSettings(std::ostringstream& out,
                   const vector<JsonConfigurationProfile::Setting>& settings,
                   bool first)
{
  bool any = false;
  for (size_t j = 0; j < settings.size() && !any; ++j)
    any = firstSetting(settings[j].name) == first;
  if (!any && !first) return;
  out << (first ? ",\"settings\":" : ",\"moreSettings\":") << '[';
  any = false;
  for (size_t j = 0; j < settings.size(); ++j) {
    if (firstSetting(settings[j].name) != first) continue;
    out << (any ? "," : "") << "{\"name\":" << quote(settings[j].name)
        << ",\"value\":" << quote(settings[j].value) << "}";
    any = true;
  }
  out << ']';
}

void strings(std::ostringstream& out, const vector<string>& values)
{
  out << '[';
  for (size_t i = 0; i < values.size(); ++i) {
    if (i) out << ',';
    out << quote(values[i]);
  }
  out << ']';
}

bool credentialFreeUrl(const string& url)
{
  const size_t scheme = url.find("://");
  if (scheme == string::npos) return false;
  const size_t authority = scheme + 3;
  const size_t end = url.find_first_of("/?#", authority);
  const size_t at = url.find('@', authority);
  return at == string::npos || (end != string::npos && at > end);
}

// Own names count only when loading: a teacher may well write a file on the
// machine the students are to use.
// Text of a file inside a message: one line, and not too long.
string shown(const string& text)
{
  string s = text;
  for (size_t i = 0; i < s.size(); ++i)
    if (static_cast<unsigned char>(s[i]) < 0x20 || s[i] == 0x7f) s[i] = ' ';
  if (s.size() <= 60) return s;
  size_t end = 57;
  while (end > 0 && (static_cast<unsigned char>(s[end]) & 0xC0) == 0x80) --end;
  return s.substr(0, end) + "...";
}

bool validMachine(const JsonConfigurationProfile::ComputeResource& r,
                  string& error, bool saving)
{
  using namespace JsonConfigurationProfile;
  if (!machineName(r.name)) {
    error = "The machine name '" + shown(r.name) + "' is not allowed in a "
            "configuration file: only letters, numbers, '.', '-' and '_', "
            "with a letter, a number or '_' first.";
    return false;
  }
  // A version 1 entry may only add codes to a machine that is registered.
  vector<string> hosts;
  if (!r.host.empty()) hosts.push_back(r.host);
  for (size_t j = 0; j < r.settings.size(); ++j)
    if (lower(r.settings[j].name) == "frontendmachine")
      hosts.push_back(r.settings[j].value);
  for (size_t j = 0; j < hosts.size(); ++j)
    if (!plainHost(hosts[j])) {
      error = "The machine '" + r.name + "' needs a plain host name or "
              "address, not '" + shown(hosts[j]) + "'.";
      return false;
    }
  hosts.push_back(r.name);
  for (size_t j = 0; j < hosts.size(); ++j)
    if (saving ? loopbackHost(hosts[j]) : thisComputer(hosts[j])) {
      error = "The machine '" + r.name + "' is this computer ('" + hosts[j] +
              "'). A configuration file can only describe other computers.";
      return false;
    }
  return true;
}

// Why a server can't be in a file for others, "" when it can: ServerList takes
// no plain http from another computer, and one such address would make the
// whole file unusable for everybody.
string serverReason(const JsonConfigurationProfile::DataServer& s)
{
  if (s.url.empty() || !credentialFreeUrl(s.url)) return "";  // valid() says
  const size_t scheme = s.url.find("://");
  string host = scheme == string::npos ? "" : s.url.substr(scheme + 3);
  host = host.substr(0, host.find_first_of(":/?#"));
  if (JsonConfigurationProfile::loopbackHost(host))
    return "The data server '" + s.name + "' (" + s.url +
           ") is on this computer only";
  if (lower(s.url.substr(0, 8)) != "https://")
    return "The data server '" + s.name + "' (" + s.url +
           "): its address does not start with https://";
  return "";
}

bool keepServers(JsonConfigurationProfile::Profile& p,
                 vector<string>* leftOut, string& error)
{
  vector<JsonConfigurationProfile::DataServer> kept;
  vector<string> reasons;
  for (size_t i = 0; i < p.dataServers.size(); ++i) {
    const string reason = serverReason(p.dataServers[i]);
    if (reason.empty()) { kept.push_back(p.dataServers[i]); continue; }
    if (leftOut == NULL) { error = reason; return false; }
    reasons.push_back(reason);
  }
  if (reasons.empty()) return true;
  p.dataServers.swap(kept);
  leftOut->insert(leftOut->end(), reasons.begin(), reasons.end());
  return true;
}

bool keepMachines(JsonConfigurationProfile::Profile& p,
                  vector<string>* leftOut, string& error, bool saving)
{
  vector<JsonConfigurationProfile::ComputeResource> kept;
  vector<string> reasons;
  for (size_t i = 0; i < p.computeResources.size(); ++i) {
    string reason;
    if (validMachine(p.computeResources[i], reason, saving)) {
      kept.push_back(p.computeResources[i]);
      continue;
    }
    if (leftOut == NULL) { error = reason; return false; }
    reasons.push_back(reason);
  }
  if (reasons.empty()) return true;
  if (kept.empty() && p.dataServers.empty()) {
    error = string("Nothing is left to ") + (saving ? "save" : "load") +
            ":\n" + JsonConfigurationProfile::leftOutList(reasons);
    return false;
  }
  p.computeResources.swap(kept);
  leftOut->insert(leftOut->end(), reasons.begin(), reasons.end());
  return true;
}

// A file is never written with a secret in it; one that has some still loads.
bool valid(const JsonConfigurationProfile::Profile& p, string& error,
           bool saving)
{
  for (size_t i = 0; i < p.dataServers.size(); ++i) {
    const JsonConfigurationProfile::DataServer& s = p.dataServers[i];
    if (s.name.empty() || s.url.empty() || !credentialFreeUrl(s.url)) {
      error = "A data server needs a name and a URL without username or password information.";
      return false;
    }
    if (s.username.find_first_not_of(
          "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789") != string::npos) {
      error = "A data server username may contain only letters and numbers.";
      return false;
    }
  }
  for (size_t i = 0; i < p.computeResources.size(); ++i) {
    const JsonConfigurationProfile::ComputeResource& r = p.computeResources[i];
    if (p.version >= 2 &&
        (r.host.empty() || r.processors == 0 || r.queueManager.empty() ||
         r.vendor.find_first_of("\t\r\n") != string::npos ||
         r.model.find_first_of("\t\r\n") != string::npos ||
         r.processor.find_first_of("\t\r\n") != string::npos ||
         r.queueManager.find_first_of("\t\r\n") != string::npos)) {
      error = "A machine is missing required registration details.";
      return false;
    }
    for (size_t prior = 0; prior < i; ++prior) {
      if (p.computeResources[prior].name == r.name) {
        error = "A machine name appears more than once.";
        return false;
      }
    }
    for (size_t j = 0; j < r.codes.size(); ++j) {
      if (r.codes[j].name.empty() ||
          r.codes[j].name.find_first_of(":{}, \t\r\n") != string::npos ||
          r.codes[j].program.find_first_of("\t\r\n") != string::npos ||
          !safeCodeText(r.codes[j].program, saving) ||
          !safeCodeText(r.codes[j].setup, saving) ||
          !safeCodeText(r.codes[j].command, saving) ||
          !safeCodeText(r.codes[j].environment, saving) ||
          !validCodeBlock(r.codes[j].program) ||
          !validCodeBlock(r.codes[j].setup) ||
          !validCodeBlock(r.codes[j].command) ||
          !validCodeBlock(r.codes[j].environment) ||
          !validEnvironment(r.codes[j].environment)) {
        error = "A machine contains a code with no name.";
        return false;
      }
      if (!validSettings(r.codes[j].settings,
                         JsonConfigurationProfile::codeSettings(), error,
                         saving))
        return false;
      for (size_t prior = 0; prior < j; ++prior) {
        if (r.codes[prior].name == r.codes[j].name) {
          error = "A code name appears more than once in a machine.";
          return false;
        }
      }
      for (size_t k = 0; k < r.codes[j].modules.size(); ++k) {
        if (r.codes[j].modules[k].empty() ||
            r.codes[j].modules[k].find_first_of(" \t\r\n") != string::npos) {
          error = "A code module name is empty or contains whitespace.";
          return false;
        }
      }
    }
    for (size_t j = 0; j < r.queues.size(); ++j) {
      const JsonConfigurationProfile::Queue& q = r.queues[j];
      if (q.name.empty() || q.name.find_first_not_of(
              "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-") != string::npos) {
        error = "A queue name contains unsupported characters.";
        return false;
      }
      if (q.memUnits.find_first_of(",|\t\r\n") != string::npos) {
        error = "Queue memory units contain an invalid character.";
        return false;
      }
      if (q.gpuTypes.find_first_of(",|\t\r\n") != string::npos ||
          q.gpuRequest.find_first_of("\r\n") != string::npos ||
          (saving && (!JsonConfigurationProfile::shareable(q.gpuRequest) ||
                      !JsonConfigurationProfile::shareable(q.requestLines)))) {
        error = "The request lines or GPUs of queue " + q.name + " are not valid.";
        return false;
      }
      for (size_t prior = 0; prior < j; ++prior) {
        if (r.queues[prior].name == q.name) {
          error = "A queue name appears more than once in a machine.";
          return false;
        }
      }
    }
    if (!validSettings(r.settings, JsonConfigurationProfile::machineSettings(),
                       error, saving))
      return false;
    if (r.runDirectory.find_first_of("\t\r\n") != string::npos ||
        (saving && !JsonConfigurationProfile::shareable(r.runDirectory))) {
      error = "The run directory of " + r.name + " is not valid.";
      return false;
    }
    if (p.version >= 2 &&
        ((r.queueManager == "None" && !r.queues.empty()) ||
         (r.queueManager != "None" && r.queues.empty()))) {
      error = "A resource must have queues when a queue manager is selected.";
      return false;
    }
  }
  return true;
}

bool readString(const MiniJson& object, const string& key, string& value)
{
  const MiniJson& v = object.get(key);
  if (!v.isString()) return false;
  value = v.str();
  return true;
}

// Optional; a setting of a newer ECCE is passed over.
bool readMoreSettings(const MiniJson& list, const vector<string>& names,
                      vector<JsonConfigurationProfile::Setting>& out)
{
  if (list.isNull()) return true;
  if (list.type() != MiniJson::Array) return false;
  for (size_t j = 0; j < list.items().size(); ++j) {
    JsonConfigurationProfile::Setting s;
    if (!readString(list.items()[j], "name", s.name) ||
        !readString(list.items()[j], "value", s.value))
      return false;
    if (listed(names, s.name)) out.push_back(s);
  }
  return true;
}

bool readStringArray(const MiniJson& value, vector<string>& out)
{
  if (value.type() != MiniJson::Array) return false;
  out.clear();
  for (size_t i = 0; i < value.items().size(); ++i) {
    if (!value.items()[i].isString()) return false;
    out.push_back(value.items()[i].str());
  }
  return true;
}

bool readUnsigned(const MiniJson& object, const string& key, unsigned int& value)
{
  const MiniJson& v = object.get(key);
  if (v.type() != MiniJson::Number || v.str().empty()) return false;
  for (size_t i = 0; i < v.str().size(); ++i)
    if (v.str()[i] < '0' || v.str()[i] > '9') return false;
  char* end = 0;
  const unsigned long parsed = strtoul(v.str().c_str(), &end, 10);
  if (!end || *end || parsed > UINT_MAX) return false;
  value = static_cast<unsigned int>(parsed);
  return true;
}

} // namespace

namespace JsonConfigurationProfile {

const vector<string>& machineSettings()
{
  static const vector<string> names = {
    "shell", "sourceFile", "allocationCommand", "frontendMachine",
    "frontendBypass", "perlPath", "pythonPath", "qmgrPath", "libPath",
    "xappsPath", "noRemoteAccess", "userSubmit", "singleConnect",
    "checkScratch", "isSameDomain",
    "requestLines", "excludeNodes", "setup", "wrapup", "condorAllowTmp" };
  return names;
}

bool inFirstRevision(const string& setting) { return firstSetting(setting); }

const vector<string>& codeSettings()
{
  static const vector<string> names = {
    "PseudoDir", "Gpu", "GpuModules", "_wrapup", "_loophole",
    "FilesToRemove", "PrelimFilesToRemove" };
  return names;
}

bool machineName(const string& name)
{
  return !name.empty() && name[0] != '-' && name[0] != '.' &&
         name.find_first_not_of(
           "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-")
           == string::npos;
}

bool plainHost(const string& host)
{
  if (host.find(':') != string::npos)   // an IPv6 address
    return host.find_first_not_of("0123456789abcdefABCDEF:.") == string::npos;
  return machineName(host);
}

bool loopbackHost(const string& given)
{
  string host = lower(given);
  while (!host.empty() && host[host.size() - 1] == '.')
    host.erase(host.size() - 1);
  // "system" and "-f" are RCommand's words for this computer.
  if (host == "system" || host == "-f" || host == "ip6-localhost" ||
      host == "ip6-loopback") return true;
  if (host.compare(0, 9, "localhost") == 0 &&
      (host.size() == 9 || host[9] == '.' || host[9] == '4' || host[9] == '6'))
    return true;
  if (host.size() > 10 && host.compare(host.size() - 10, 10, ".localhost") == 0)
    return true;
  // ::1, :: and the IPv4 addresses written as IPv6 all start with a zero group.
  const size_t colon = host.find(':');
  if (colon != string::npos)
    return host.substr(0, colon).find_first_not_of('0') == string::npos;
  // An address in digits; the short, octal and hexadecimal spellings
  // (127.1, 0x7f.1) are read by the system too, so only the plain one passes.
  std::istringstream parts(host);
  string part;
  size_t n = 0;
  bool local = false, plain = true;
  while (std::getline(parts, part, '.')) {
    const bool hex = part.compare(0, 2, "0x") == 0 &&
                     part.find_first_not_of("0123456789abcdef", 2) == string::npos;
    if (!hex && part.find_first_not_of("0123456789") != string::npos) return false;
    if (hex || part.empty() || part.size() > 3 || (part.size() > 1 && part[0] == '0'))
      plain = false;
    if (n++ == 0) local = part == "127" || part == "0";
  }
  return n > 0 && (local || !plain || n != 4);
}

bool thisComputer(const string& given)
{
  if (loopbackHost(given)) return true;
  char own[256] = "";
#ifdef _WIN32
  DWORD size = sizeof(own);
  if (!GetComputerNameA(own, &size)) own[0] = 0;
#else
  if (gethostname(own, sizeof(own) - 1) != 0) own[0] = 0;
#endif
  // The host's domain is not compared: RCommand::isRemote takes
  // <own name>.<anything> for this computer as well.
  const string here = lower(own), host = lower(given);
  return !here.empty() &&
         (host == here || host.compare(0, here.size() + 1, here + ".") == 0);
}

bool shareable(const string& value)
{
  if (!readable(value) || SecretMask::mask(value) != value) return false;
  // Projects in the other queue managers' words, the address of a person, and
  // where somebody keeps a key.
  static const std::regex project(
      "(^|\n)[ \t]*#(SBATCH[ \t]([^\n]*[ \t])?-A|BSUB[ \t]([^\n]*[ \t])?-P|"
      "(PBS|MSUB|COBALT|\\$)[ \t]([^\n]*[ \t])?-[AP])[ \t]*[^ \t\r\n]");
  static const std::regex person(
      "group_list=|--project[= ]|--wckey[= ]|"
      "[a-z0-9_.+-]+@[a-z0-9-]+(\\.[a-z0-9-]+)*\\.[a-z]{2,}|"
      "\\.ssh/|\\bid_(rsa|dsa|ecdsa|ed25519)|\\.(pem|ppk|p12|pfx|key)\\b",
      std::regex::icase);
  static const std::regex placeholder("\\$(\\{account\\}|account\\b)",
                                      std::regex::icase);
  const string text = std::regex_replace(value, placeholder, "");
  return !std::regex_search(text, project) && !std::regex_search(text, person);
}

string leftOutList(const vector<string>& leftOut)
{
  const size_t most = 12;
  std::ostringstream out;
  for (size_t i = 0; i < leftOut.size() && i < most; ++i)
    out << (i ? "\n- " : "- ") << leftOut[i];
  if (leftOut.size() > most) out << "\nand " << leftOut.size() - most << " more";
  return out.str();
}

bool save(const string& path, const Profile& given, string& error,
          vector<string>* leftOut)
{
  Profile profile = given;
  if (path.empty()) { error = "Choose a file name."; return false; }
  if (!keepServers(profile, leftOut, error) ||
      !keepMachines(profile, leftOut, error, true) ||
      !valid(profile, error, true)) return false;

  // Legacy overrides lack the registration details required by newer versions.
  std::ostringstream out;
  out << "{\n  \"format\": \"ecce-configuration\",\n  \"version\": "
      << (profile.version == 1 ? 1 : 3) << ",\n";
  if (profile.revision > 3)
    out << "  \"revision\": " << profile.revision << ",\n";
  out << "  \"dataServers\": [";
  for (size_t i = 0; i < profile.dataServers.size(); ++i) {
    const DataServer& s = profile.dataServers[i];
    out << (i ? "," : "") << "\n    {\"name\":" << quote(s.name)
        << ",\"url\":" << quote(s.url)
        << ",\"username\":" << quote(s.username)
        << ",\"tlsCertificatePem\":" << quote(s.tlsCertificatePem) << "}";
  }
  if (!profile.dataServers.empty()) out << '\n' << "  ";
  out << "],\n  \"computeResources\": [";
  for (size_t i = 0; i < profile.computeResources.size(); ++i) {
    const ComputeResource& r = profile.computeResources[i];
    out << (i ? "," : "") << "\n    {\"name\":" << quote(r.name)
        << ",\"host\":" << quote(r.host)
        << ",\"vendor\":" << quote(r.vendor)
        << ",\"model\":" << quote(r.model)
        << ",\"processor\":" << quote(r.processor)
        << ",\"processors\":" << r.processors
        << ",\"nodes\":" << r.nodes
        << ",\"allocationAccounts\":" << (r.allocationAccounts ? 1 : 0)
        << ",\"queueManager\":" << quote(r.queueManager)
        << ",\"codes\":[";
    for (size_t j = 0; j < r.codes.size(); ++j) {
      const Code& c = r.codes[j];
      out << (j ? "," : "") << "{\"name\":" << quote(c.name)
          << ",\"program\":" << quote(c.program) << ",\"modules\":";
      strings(out, c.modules);
      out << ",\"setup\":" << quote(c.setup)
          << ",\"command\":" << quote(c.command)
          << ",\"environment\":" << quote(c.environment);
      writeSettings(out, c.settings, false);
      out << '}';
    }
    out << "],\"queues\":[";
    for (size_t j = 0; j < r.queues.size(); ++j) {
      const Queue& q = r.queues[j];
      out << (j ? "," : "") << "{\"name\":" << quote(q.name)
          << ",\"minProcessors\":" << q.minProcessors
          << ",\"maxProcessors\":" << q.maxProcessors
          << ",\"maxCPU\":" << q.maxCPU
          << ",\"maxMemory\":" << q.maxMemory
          << ",\"minScratch\":" << q.minScratch
          << ",\"defProcessors\":" << q.defProcessors
          << ",\"defRun\":" << q.defRun
          << ",\"defMemory\":" << q.defMemory
          << ",\"defScratch\":" << q.defScratch
          << ",\"memUnits\":" << quote(q.memUnits)
          << ",\"requestLines\":" << quote(q.requestLines);
      if (q.gpusGiven)
        out << ",\"maxGpus\":" << q.maxGpus
            << ",\"gpuTypes\":" << quote(q.gpuTypes)
            << ",\"gpuRequest\":" << quote(q.gpuRequest);
      out << "}";
    }
    out << ']';
    writeSettings(out, r.settings, true);
    writeSettings(out, r.settings, false);
    if (!r.runDirectory.empty())
      out << ",\"runDirectory\":" << quote(r.runDirectory);
    out << "}";
  }
  if (!profile.computeResources.empty()) out << '\n' << "  ";
  out << "],\n  \"jobCreationCodes\": ";
  strings(out, profile.jobCreationCodes);
  out << "\n}\n";

  const string temporary = path + ".tmp";
  {
    std::ofstream file(temporary.c_str(), std::ios::binary | std::ios::trunc);
    if (!file) { error = "Could not open the temporary configuration file."; return false; }
    file << out.str();
    file.close();
    if (!file) {
      std::remove(temporary.c_str());
      error = "Could not write the configuration file.";
      return false;
    }
  }
#ifdef _WIN32
  const bool replaced = MoveFileExA(temporary.c_str(), path.c_str(),
      MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH) != 0;
#else
  const bool replaced = std::rename(temporary.c_str(), path.c_str()) == 0;
#endif
  if (!replaced) {
    std::remove(temporary.c_str());
    error = "Could not replace the configuration file.";
    return false;
  }
  return true;
}

bool load(const string& path, Profile& profile, string& error,
          vector<string>* leftOut)
{
  std::ifstream file(path.c_str(), std::ios::binary);
  if (!file) { error = "Could not open the configuration file."; return false; }
  std::ostringstream contents;
  contents << file.rdbuf();
  if (contents.str().size() > 8 * 1024 * 1024) {
    error = "The configuration file is larger than 8 MB.";
    return false;
  }
  MiniJson root;
  if (!MiniJson::parse(contents.str(), root, error) ||
      root.type() != MiniJson::Object) {
    if (error.empty()) error = "The configuration must be a JSON object.";
    return false;
  }
  string format;
  if (!readString(root, "format", format) || format != "ecce-configuration" ||
      root.get("version").type() != MiniJson::Number ||
      (root.get("version").str() != "1" && root.get("version").str() != "2" &&
       root.get("version").str() != "3")) {
    error = format == "ecce-configuration" &&
        root.get("version").type() == MiniJson::Number &&
        atoi(root.get("version").str().c_str()) > 3
      ? "This configuration file was made by a newer ECCE. Install that version to load it."
      : "This is not an ECCE configuration file.";
    return false;
  }
  const bool fullMachineDefinitions = root.get("version").str() == "2" ||
                                     root.get("version").str() == "3";

  Profile parsed;
  parsed.version = static_cast<unsigned int>(atoi(root.get("version").str().c_str()));
  parsed.revision = parsed.version;
  if (!root.get("revision").isNull() &&
      !readUnsigned(root, "revision", parsed.revision)) {
    error = "The configuration file has an invalid revision.";
    return false;
  }
  const MiniJson& servers = root.get("dataServers");
  if (servers.type() != MiniJson::Array) {
    error = "The configuration has no valid data server list.";
    return false;
  }
  for (size_t i = 0; i < servers.items().size(); ++i) {
    const MiniJson& item = servers.items()[i];
    DataServer s;
    if (!readString(item, "name", s.name) || !readString(item, "url", s.url) ||
        !readString(item, "tlsCertificatePem", s.tlsCertificatePem)) {
      error = "A data server entry is missing a required string field.";
      return false;
    }
    if ((parsed.version >= 3 || !item.get("username").isNull()) &&
        !readString(item, "username", s.username)) {
      error = "A data server entry needs a string username field (required in version 3).";
      return false;
    }
    parsed.dataServers.push_back(s);
  }

  const MiniJson& resources = root.get("computeResources");
  if (resources.type() != MiniJson::Array) {
    error = "The configuration has no valid machine list.";
    return false;
  }
  for (size_t i = 0; i < resources.items().size(); ++i) {
    const MiniJson& item = resources.items()[i];
    ComputeResource r;
    if (!readString(item, "name", r.name) || !readString(item, "host", r.host) ||
        item.get("codes").type() != MiniJson::Array) {
      error = "A machine entry is missing a required field.";
      return false;
    }
    if (fullMachineDefinitions &&
        (!readString(item, "vendor", r.vendor) ||
         !readString(item, "model", r.model) ||
         !readString(item, "processor", r.processor) ||
         !readUnsigned(item, "processors", r.processors) ||
         !readUnsigned(item, "nodes", r.nodes) ||
         !readString(item, "queueManager", r.queueManager) ||
         item.get("queues").type() != MiniJson::Array ||
         item.get("settings").type() != MiniJson::Array)) {
      error = "A machine is missing machine registration details.";
      return false;
    }
    // Older administrator profiles can contain machine definitions whose
    // vendor, model, or processor was left blank.  MyMachines is tokenized
    // on tabs, so empty columns would shift the remaining fields and make
    // the resource unusable.  Use the same generic label as the machine
    // registration UI for those optional descriptors.
    if (fullMachineDefinitions) {
      if (r.vendor.empty()) r.vendor = "Unspecified";
      if (r.model.empty()) r.model = "Unspecified";
      if (r.processor.empty()) r.processor = "Unspecified";
    }
    if (fullMachineDefinitions) {
      unsigned int allocationAccounts = 0;
      if (!readUnsigned(item, "allocationAccounts", allocationAccounts) ||
          allocationAccounts > 1) {
        error = "A machine has an invalid allocation account setting.";
        return false;
      }
      r.allocationAccounts = allocationAccounts != 0;
    }
    const MiniJson& codes = item.get("codes");
    for (size_t j = 0; j < codes.items().size(); ++j) {
      const MiniJson& code = codes.items()[j];
      Code c;
      if (!readString(code, "name", c.name) || !readString(code, "program", c.program) ||
          !readStringArray(code.get("modules"), c.modules)) {
        error = "A code entry is missing a required field.";
        return false;
      }
      const MiniJson& setup = code.get("setup");
      const MiniJson& command = code.get("command");
      const MiniJson& environment = code.get("environment");
      if ((!setup.isNull() && !readString(code, "setup", c.setup)) ||
          (!command.isNull() && !readString(code, "command", c.command)) ||
          (!environment.isNull() && !readString(code, "environment", c.environment))) {
        error = "A code entry has an invalid optional setting.";
        return false;
      }
      if (!readMoreSettings(code.get("moreSettings"), codeSettings(),
                            c.settings)) {
        error = "A code entry has an invalid setting.";
        return false;
      }
      r.codes.push_back(c);
    }
    if (fullMachineDefinitions) {
      const MiniJson& queues = item.get("queues");
      for (size_t j = 0; j < queues.items().size(); ++j) {
        const MiniJson& entry = queues.items()[j];
        Queue q;
        if (!readString(entry, "name", q.name) ||
            !readUnsigned(entry, "minProcessors", q.minProcessors) ||
            !readUnsigned(entry, "maxProcessors", q.maxProcessors) ||
            !readUnsigned(entry, "maxCPU", q.maxCPU) ||
            !readUnsigned(entry, "maxMemory", q.maxMemory) ||
            !readUnsigned(entry, "minScratch", q.minScratch) ||
            !readUnsigned(entry, "defProcessors", q.defProcessors) ||
            !readUnsigned(entry, "defRun", q.defRun) ||
            !readUnsigned(entry, "defMemory", q.defMemory) ||
            !readUnsigned(entry, "defScratch", q.defScratch) ||
            !readString(entry, "memUnits", q.memUnits) ||
            !readString(entry, "requestLines", q.requestLines)) {
          error = "A queue entry is missing a required field.";
          return false;
        }
        q.gpusGiven = !entry.get("maxGpus").isNull();
        if (q.gpusGiven &&
            (!readUnsigned(entry, "maxGpus", q.maxGpus) ||
             !readString(entry, "gpuTypes", q.gpuTypes) ||
             !readString(entry, "gpuRequest", q.gpuRequest))) {
          error = "The GPUs of a queue are not valid.";
          return false;
        }
        r.queues.push_back(q);
      }
      const MiniJson& settings = item.get("settings");
      for (size_t j = 0; j < settings.items().size(); ++j) {
        Setting setting;
        if (!readString(settings.items()[j], "name", setting.name) ||
            !readString(settings.items()[j], "value", setting.value)) {
          error = "A machine setting is missing a required field.";
          return false;
        }
        r.settings.push_back(setting);
      }
      if (!readMoreSettings(item.get("moreSettings"), machineSettings(),
                            r.settings) ||
          (!item.get("runDirectory").isNull() &&
           !readString(item, "runDirectory", r.runDirectory))) {
        error = "A machine setting is not valid.";
        return false;
      }
    }
    parsed.computeResources.push_back(r);
  }
  if (!readStringArray(root.get("jobCreationCodes"), parsed.jobCreationCodes)) {
    error = "The configuration has no valid job creation code list.";
    return false;
  }
  if (!keepServers(parsed, leftOut, error) ||
      !keepMachines(parsed, leftOut, error, false) ||
      !valid(parsed, error, false)) return false;
  profile = parsed;
  return true;
}

} // namespace JsonConfigurationProfile
