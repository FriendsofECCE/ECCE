#include "util/JsonConfigurationProfile.H"

#include "util/MiniJson.H"

#include <cstdio>
#include <climits>
#include <cstdlib>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#include <windows.h>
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

<<<<<<< HEAD
=======
bool safeCodeText(const string& value)
{
  const string text = lower(value);
  const char* const sensitive[] = {
    "password", "passwd", "credential", "token", "secret", "username",
    "user=", "--account", "account="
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
  return value.find('\0') == string::npos;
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

>>>>>>> origin/codex/server-tui-rpm
bool allowedMachineSetting(const string& key)
{
  const string k = lower(key);
  return k == "shell" || k == "sourcefile" || k == "allocationcommand" ||
      k == "frontendmachine" || k == "frontendbypass" || k == "perlpath" ||
      k == "qmgrpath" || k == "libpath" || k == "xappspath" ||
      k == "noremoteaccess" || k == "usersubmit" ||
      k == "singleconnect" || k == "checkscratch" || k == "issamedomain";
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

bool valid(const JsonConfigurationProfile::Profile& p, string& error)
{
  for (size_t i = 0; i < p.dataServers.size(); ++i) {
    const JsonConfigurationProfile::DataServer& s = p.dataServers[i];
    if (s.name.empty() || s.url.empty() || !credentialFreeUrl(s.url)) {
<<<<<<< HEAD
      error = "A data server needs a name and a URL without embedded credentials.";
      return false;
    }
    if (s.username.find_first_of("\t\r\n") != string::npos) {
      error = "A data-server username cannot contain tabs or line breaks.";
=======
      error = "A data server needs a name and a URL without username or password information.";
      return false;
    }
    if (s.username.find_first_not_of(
          "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789") != string::npos) {
      error = "A data server username may contain only letters and numbers.";
>>>>>>> origin/codex/server-tui-rpm
      return false;
    }
  }
  for (size_t i = 0; i < p.computeResources.size(); ++i) {
    const JsonConfigurationProfile::ComputeResource& r = p.computeResources[i];
    if (r.name.empty() || r.name.find_first_of("/\\\t\r\n") != string::npos ||
        r.host.find('@') != string::npos ||
        r.host.find_first_of("\t\r\n") != string::npos) {
      error = "A compute resource needs a name and a host without a login prefix.";
      return false;
    }
    if (p.version >= 2 &&
<<<<<<< HEAD
        (r.host.empty() || r.vendor.empty() || r.model.empty() ||
         r.processor.empty() || r.processors == 0 || r.queueManager.empty() ||
=======
        (r.host.empty() || r.processors == 0 || r.queueManager.empty() ||
>>>>>>> origin/codex/server-tui-rpm
         r.vendor.find_first_of("\t\r\n") != string::npos ||
         r.model.find_first_of("\t\r\n") != string::npos ||
         r.processor.find_first_of("\t\r\n") != string::npos ||
         r.queueManager.find_first_of("\t\r\n") != string::npos)) {
      error = "A compute resource is missing required registration details.";
      return false;
    }
    for (size_t prior = 0; prior < i; ++prior) {
      if (p.computeResources[prior].name == r.name) {
        error = "A compute resource name appears more than once.";
        return false;
      }
    }
    for (size_t j = 0; j < r.codes.size(); ++j) {
      if (r.codes[j].name.empty() ||
          r.codes[j].name.find_first_of(":{}, \t\r\n") != string::npos ||
<<<<<<< HEAD
          r.codes[j].program.find_first_of("\t\r\n") != string::npos) {
=======
          r.codes[j].program.find_first_of("\t\r\n") != string::npos ||
          !safeCodeText(r.codes[j].program) || !safeCodeText(r.codes[j].setup) ||
          !safeCodeText(r.codes[j].command) ||
          !safeCodeText(r.codes[j].environment) ||
          !validCodeBlock(r.codes[j].program) ||
          !validCodeBlock(r.codes[j].setup) ||
          !validCodeBlock(r.codes[j].command) ||
          !validCodeBlock(r.codes[j].environment) ||
          !validEnvironment(r.codes[j].environment)) {
>>>>>>> origin/codex/server-tui-rpm
        error = "A compute resource contains a code with no name.";
        return false;
      }
      for (size_t prior = 0; prior < j; ++prior) {
        if (r.codes[prior].name == r.codes[j].name) {
          error = "A code name appears more than once in a compute resource.";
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
      for (size_t prior = 0; prior < j; ++prior) {
        if (r.queues[prior].name == q.name) {
          error = "A queue name appears more than once in a compute resource.";
          return false;
        }
      }
    }
    for (size_t j = 0; j < r.settings.size(); ++j) {
      const JsonConfigurationProfile::Setting& setting = r.settings[j];
      if (!allowedMachineSetting(setting.name) || setting.value.empty() ||
          setting.name.find_first_of(":{}\t\r\n") != string::npos ||
          setting.value.find_first_of("\r\n") != string::npos) {
        error = "A machine setting is not allowed in a configuration profile.";
        return false;
      }
      for (size_t prior = 0; prior < j; ++prior) {
        if (lower(r.settings[prior].name) == lower(setting.name)) {
          error = "A machine setting appears more than once.";
          return false;
        }
      }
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

bool save(const string& path, const Profile& profile, string& error)
{
  if (path.empty()) { error = "Choose a file name."; return false; }
  if (!valid(profile, error)) return false;

  std::ostringstream out;
<<<<<<< HEAD
  out << "{\n  \"format\": \"ecce-configuration\",\n  \"version\": 3,\n";
=======
  out << "{\n  \"format\": \"ecce-configuration\",\n  \"version\": 2,\n";
>>>>>>> origin/codex/server-tui-rpm
  out << "  \"dataServers\": [";
  for (size_t i = 0; i < profile.dataServers.size(); ++i) {
    const DataServer& s = profile.dataServers[i];
    out << (i ? "," : "") << "\n    {\"name\":" << quote(s.name)
        << ",\"url\":" << quote(s.url)
<<<<<<< HEAD
        << ",\"username\":" << quote(s.username)
        << ",\"tlsCertificatePem\":" << quote(s.tlsCertificatePem) << "}";
=======
        << ",\"tlsCertificatePem\":" << quote(s.tlsCertificatePem)
        << ",\"username\":" << quote(s.username) << "}";
>>>>>>> origin/codex/server-tui-rpm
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
<<<<<<< HEAD
=======
      out << ",\"setup\":" << quote(c.setup)
          << ",\"command\":" << quote(c.command)
          << ",\"environment\":" << quote(c.environment);
>>>>>>> origin/codex/server-tui-rpm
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
          << ",\"requestLines\":" << quote(q.requestLines) << "}";
    }
    out << "],\"settings\":[";
    for (size_t j = 0; j < r.settings.size(); ++j) {
      const Setting& setting = r.settings[j];
      out << (j ? "," : "") << "{\"name\":" << quote(setting.name)
          << ",\"value\":" << quote(setting.value) << "}";
    }
    out << "]}";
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

bool load(const string& path, Profile& profile, string& error)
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
<<<<<<< HEAD
      (root.get("version").str() != "1" && root.get("version").str() != "2" &&
       root.get("version").str() != "3")) {
    error = "This is not a supported ECCE configuration profile.";
    return false;
  }
  const bool fullMachineDefinitions = root.get("version").str() == "2" ||
                                     root.get("version").str() == "3";
=======
      (root.get("version").str() != "1" && root.get("version").str() != "2")) {
    error = "This is not a supported ECCE configuration profile.";
    return false;
  }
  const bool fullMachineDefinitions = root.get("version").str() == "2";
>>>>>>> origin/codex/server-tui-rpm

  Profile parsed;
  parsed.version = static_cast<unsigned int>(atoi(root.get("version").str().c_str()));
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
<<<<<<< HEAD
    if (parsed.version >= 3 && !readString(item, "username", s.username)) {
      error = "A data server entry is missing its username field.";
=======
    // Older client profiles do not carry a data-server username.
    if (item.get("username").type() != MiniJson::Null &&
        !readString(item, "username", s.username)) {
      error = "A data server username must be a string.";
>>>>>>> origin/codex/server-tui-rpm
      return false;
    }
    parsed.dataServers.push_back(s);
  }

  const MiniJson& resources = root.get("computeResources");
  if (resources.type() != MiniJson::Array) {
    error = "The configuration has no valid compute resource list.";
    return false;
  }
  for (size_t i = 0; i < resources.items().size(); ++i) {
    const MiniJson& item = resources.items()[i];
    ComputeResource r;
    if (!readString(item, "name", r.name) || !readString(item, "host", r.host) ||
        item.get("codes").type() != MiniJson::Array) {
      error = "A compute resource entry is missing a required field.";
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
      error = "A compute resource is missing machine registration details.";
      return false;
    }
<<<<<<< HEAD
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
=======
>>>>>>> origin/codex/server-tui-rpm
    if (fullMachineDefinitions) {
      unsigned int allocationAccounts = 0;
      if (!readUnsigned(item, "allocationAccounts", allocationAccounts) ||
          allocationAccounts > 1) {
        error = "A compute resource has an invalid allocation account setting.";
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
<<<<<<< HEAD
=======
      const MiniJson& setup = code.get("setup");
      const MiniJson& command = code.get("command");
      const MiniJson& environment = code.get("environment");
      if ((!setup.isNull() && !readString(code, "setup", c.setup)) ||
          (!command.isNull() && !readString(code, "command", c.command)) ||
          (!environment.isNull() && !readString(code, "environment", c.environment))) {
        error = "A code entry has an invalid optional setting.";
        return false;
      }
>>>>>>> origin/codex/server-tui-rpm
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
    }
    parsed.computeResources.push_back(r);
  }
  if (!readStringArray(root.get("jobCreationCodes"), parsed.jobCreationCodes)) {
    error = "The configuration has no valid job creation code list.";
    return false;
  }
  if (!valid(parsed, error)) return false;
  profile = parsed;
  return true;
}

} // namespace JsonConfigurationProfile
