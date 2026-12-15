#include <algorithm>
#include <cerrno>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>

#ifndef _WIN32
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "tdat/MachineProfile.H"
#include "tdat/ConfigFile.H"
#include "tdat/QueueMgr.H"
#include "tdat/RefMachine.H"
#include "util/Ecce.H"
#include "util/MiniJson.H"
#include "util/StringConverter.H"

using std::map;
using std::string;

namespace {

static const size_t MAX_PROFILE_FILE = 1024 * 1024;

string quote(const string& value)
{
  string out = "\"";
  for (unsigned char c : value) {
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
          char buf[7];
          std::snprintf(buf, sizeof buf, "\\u%04x", c);
          out += buf;
        } else out += (char)c;
    }
  }
  out += '"';
  return out;
}

bool validConfigName(const string& name)
{
  if (name.size() < 8 || name.compare(0, 7, "CONFIG.") != 0)
    return false;
  for (size_t i = 7; i < name.size(); ++i) {
    unsigned char c = name[i];
    if (!(std::isalnum(c) || c == '_' || c == '-' || c == '.'))
      return false;
  }
  return true;
}

bool validConfigKey(const string& key)
{
  if (key.empty() || key.size() > 128) return false;
  for (unsigned char c : key)
    if (!(std::isalnum(c) || c == '_' || c == '-' || c == '.' || c == '+'))
      return false;
  return true;
}

bool validIdentifier(const string& value)
{
  if (value.empty() || value.size() > 64) return false;
  for (unsigned char c : value)
    if (!(std::isalnum(c) || c == '_' || c == '-' || c == '.')) return false;
  return true;
}

string upper(const string& value)
{
  string result;
  StringConverter::toUpper(value, result);
  return result;
}

bool writePrivateFile(const string& path, const string& contents,
                      string& error)
{
#ifdef _WIN32
  (void)path; (void)contents;
  error = "machine profiles require a Unix data server";
  return false;
#else
  int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
  if (fd < 0) {
    error = "cannot create private machine-profile file";
    return false;
  }
  size_t done = 0;
  bool ok = true;
  while (done < contents.size()) {
    ssize_t n = write(fd, contents.data() + done, contents.size() - done);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) { ok = false; break; }
    done += (size_t)n;
  }
  if (ok && fsync(fd) != 0) ok = false;
  if (close(fd) != 0) ok = false;
  if (!ok) {
    unlink(path.c_str());
    error = "cannot write private machine-profile file";
  }
  return ok;
#endif
}

bool readFile(const string& path, string& contents, string& error)
{
  std::ifstream in(path.c_str(), std::ios::binary);
  if (!in) {
    error = "cannot read the selected machine's queue definition";
    return false;
  }
  std::ostringstream buf;
  buf << in.rdbuf();
  contents = buf.str();
  if (contents.size() > MAX_PROFILE_FILE ||
      contents.find('\0') != string::npos) {
    error = "the selected machine's queue definition is too large or invalid";
    return false;
  }
  return true;
}

bool validMachineLine(const string& line, const string& name)
{
  if (line.empty() || line.size() > 8192 ||
      line.find('\n') != string::npos || line.find('\r') != string::npos ||
      line.find('\0') != string::npos)
    return false;
  size_t pos = 0;
  string fields[9];
  for (int i = 0; i < 8; ++i) {
    size_t tab = line.find('\t', pos);
    if (tab == string::npos) return false;
    fields[i] = line.substr(pos, tab - pos);
    pos = tab + 1;
  }
  fields[8] = line.substr(pos);
  if (fields[0] != name) return false;
  for (int i = 0; i < 9; ++i) {
    if ((i == 0 && fields[i].empty()) ||
        fields[i].find('\t') != string::npos)
      return false;
  }
  return true;
}

} // namespace

bool MachineProfile::validMachineName(const string& name)
{
  if (name.empty() || name.size() > 255 || name[0] == '.') return false;
  for (unsigned char c : name)
    if (!(std::isalnum(c) || c == '_' || c == '-' || c == '.')) return false;
  return true;
}

bool MachineProfile::capture(const string& name, string& error)
{
  machineName.clear(); machineLine.clear(); queueManager.clear();
  queueFile.clear(); configs.clear();
  if (!validMachineName(name)) {
    error = "the selected machine name is invalid";
    return false;
  }
  RefMachine* machine = RefMachine::refLookup(name);
  if (!machine) {
    error = name + " is not registered on this client";
    return false;
  }

  std::ostringstream row;
  row << machine->refname() << '\t' << machine->fullname() << '\t'
      << machine->vendor() << '\t' << machine->model() << '\t'
      << machine->proctype() << '\t' << machine->proccount() << ':'
      << machine->nodes() << '\t' << machine->remshellsString() << '\t'
      << machine->codesString() << '\t' << machine->launchOptions();
  machineName = name;
  machineLine = row.str();

  string prefFile;
  if (!QueueManager::machineSettings(name, queueManager, prefFile)) {
    delete machine;
    error = "the selected machine has no queue-manager registration";
    return false;
  }
  if (queueManager != "Shell") {
    if (prefFile.empty()) {
      delete machine;
      error = "the selected machine has no queue definition file";
      return false;
    }
    if (!readFile(QueueManager::queueConfigFile(prefFile, name), queueFile,
                  error)) {
      delete machine;
      return false;
    }
  }

  vector<string> names;
  names.push_back("CONFIG." + name);
  const string vendor = upper(machine->vendor());
  const string model = upper(machine->model());
  const string processor = upper(machine->proctype());
  if (!vendor.empty()) names.push_back("CONFIG." + vendor);
  if (!vendor.empty() && !model.empty())
    names.push_back("CONFIG." + vendor + "." + model);
  if (!vendor.empty() && !model.empty() && !processor.empty())
    names.push_back("CONFIG." + vendor + "." + model + "." + processor);
  delete machine;

  std::sort(names.begin(), names.end());
  names.erase(std::unique(names.begin(), names.end()), names.end());
  for (const string& file : names) {
    if (!validConfigName(file)) {
      error = "the selected machine has an invalid configuration name";
      return false;
    }
    configs[file] = RefMachine::config(file.substr(7));
    for (const auto& kv : configs[file]) {
      if (!validConfigKey(kv.first) || kv.second.find('\0') != string::npos ||
          kv.second.find('\r') != string::npos) {
        error = "the selected machine has an invalid configuration value";
        return false;
      }
    }
  }
  return validMachineLine(machineLine, machineName);
}

string MachineProfile::encode() const
{
  string out = "{\"version\":1,\"machine_name\":" + quote(machineName) +
    ",\"machine_line\":" + quote(machineLine) +
    ",\"queue_manager\":" + quote(queueManager) +
    ",\"queue_file\":" + quote(queueFile) + ",\"configs\":{";
  bool firstFile = true;
  for (const auto& file : configs) {
    if (!firstFile) out += ',';
    firstFile = false;
    out += quote(file.first) + ":{";
    bool firstKey = true;
    for (const auto& kv : file.second) {
      if (!firstKey) out += ',';
      firstKey = false;
      out += quote(kv.first) + ':' + quote(kv.second);
    }
    out += '}';
  }
  out += "}}";
  return out;
}

bool MachineProfile::decode(const string& text, string& error)
{
  *this = MachineProfile();
  MiniJson root;
  if (!MiniJson::parse(text, root, error) || root.type() != MiniJson::Object ||
      root.members().size() != 6 ||
      root.get("version").type() != MiniJson::Number ||
      root.get("version").str() != "1" ||
      !root.get("machine_name").isString() ||
      !root.get("machine_line").isString() ||
      !root.get("queue_manager").isString() ||
      !root.get("queue_file").isString() ||
      root.get("configs").type() != MiniJson::Object) {
    error = "invalid machine profile";
    return false;
  }
  machineName = root.get("machine_name").str();
  machineLine = root.get("machine_line").str();
  queueManager = root.get("queue_manager").str();
  queueFile = root.get("queue_file").str();
  if (!validMachineName(machineName) ||
      !validMachineLine(machineLine, machineName) ||
      !validIdentifier(queueManager) ||
      queueFile.size() > MAX_PROFILE_FILE ||
      queueFile.find('\0') != string::npos ||
      queueFile.find('\r') != string::npos) {
    error = "invalid machine-profile values";
    return false;
  }
  if ((queueManager == "Shell" && !queueFile.empty()) ||
      (queueManager != "Shell" && queueFile.empty())) {
    error = "machine profile queue settings do not match the manager";
    return false;
  }
  for (const auto& file : root.get("configs").members()) {
    if (!validConfigName(file.first) || file.second.type() != MiniJson::Object) {
      error = "invalid configuration entry in machine profile";
      return false;
    }
    map<string,string> values;
    for (const auto& kv : file.second.members()) {
      if (!validConfigKey(kv.first) || !kv.second.isString() ||
          kv.second.str().find('\0') != string::npos ||
          kv.second.str().find('\r') != string::npos) {
        error = "invalid configuration value in machine profile";
        return false;
      }
      values[kv.first] = kv.second.str();
    }
    configs[file.first] = values;
  }
  if (configs.empty() || configs.size() > 4) {
    error = "machine profile does not contain the expected configuration files";
    return false;
  }
  string fields[9];
  size_t pos = 0;
  for (int i = 0; i < 8; ++i) {
    size_t tab = machineLine.find('\t', pos);
    fields[i] = machineLine.substr(pos, tab - pos);
    pos = tab + 1;
  }
  fields[8] = machineLine.substr(pos);
  const string vendor = upper(fields[2]);
  const string model = upper(fields[3]);
  const string processor = upper(fields[4]);
  map<string, map<string,string> > expected;
  expected["CONFIG." + machineName];
  if (!vendor.empty()) expected["CONFIG." + vendor];
  if (!vendor.empty() && !model.empty())
    expected["CONFIG." + vendor + "." + model];
  if (!vendor.empty() && !model.empty() && !processor.empty())
    expected["CONFIG." + vendor + "." + model + "." + processor];
  if (expected.size() != configs.size()) {
    error = "machine profile configuration does not match its machine entry";
    return false;
  }
  for (const auto& item : configs)
    if (expected.find(item.first) == expected.end()) {
      error = "machine profile configuration does not match its machine entry";
      return false;
    }
  return true;
}

bool MachineProfile::writeTo(const string& directory, string& error) const
{
#ifdef _WIN32
  (void)directory;
  error = "machine profiles require a Unix data server";
  return false;
#else
  if (!validMachineName(machineName) ||
      !validMachineLine(machineLine, machineName) ||
      !validIdentifier(queueManager) ||
      (queueManager == "Shell" && !queueFile.empty()) ||
      (queueManager != "Shell" && queueFile.empty()) ||
      queueFile.size() > MAX_PROFILE_FILE ||
      queueFile.find('\0') != string::npos ||
      queueFile.find('\r') != string::npos ||
      configs.empty() || configs.size() > 4) {
    error = "invalid machine profile";
    return false;
  }
  if (mkdir(directory.c_str(), 0700) != 0) {
    error = "cannot create private machine-profile directory";
    return false;
  }

  string content = machineLine + "\n";
  if (!writePrivateFile(directory + "/MyMachines", content, error)) return false;

  std::ostringstream queues;
  queues << "Queues:\t" << machineName << "\n"
         << machineName << "|queueMgrName:\t" << queueManager << "\n";
  if (queueManager != "Shell")
    queues << machineName << "|prefFile:\t" << machineName << ".Q\n";
  if (!writePrivateFile(directory + "/Queues", queues.str(), error))
    return false;
  if (queueManager != "Shell" &&
      !writePrivateFile(directory + "/" + machineName + ".Q", queueFile,
                        error))
    return false;

  for (const auto& file : configs) {
    if (!validConfigName(file.first)) {
      error = "invalid machine-profile configuration filename";
      return false;
    }
    const map<string,string> serverConfig = RefMachine::config(file.first.substr(7));
    ConfigFile config;
    for (const auto& kv : serverConfig)
      if (file.second.find(kv.first) == file.second.end())
        config.clear(kv.first);
    for (const auto& kv : file.second) {
      if (!validConfigKey(kv.first) || kv.second.find('\0') != string::npos ||
          kv.second.find('\r') != string::npos) {
        error = "invalid machine-profile configuration value";
        return false;
      }
      if (!config.set(kv.first, kv.second, &error)) return false;
    }
    if (!writePrivateFile(directory + "/" + file.first, config.text(), error))
      return false;
  }
  return true;
#endif
}
