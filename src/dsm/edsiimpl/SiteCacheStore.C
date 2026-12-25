//  SiteCache without the network: which names and contents are accepted, and
//  how the folder is brought up to date.  Standard library and OpenSSL only,
//  so that tests/dsm/site_cache_test.py builds it alone.

#include "dsm/SiteCache.H"

#include <openssl/evp.h>
#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>

namespace fs = std::filesystem;
using std::string;
using std::vector;

static const size_t INDEX_LIMIT = 256 * 1024;
static const size_t FILE_LIMIT = 1024 * 1024;
static const size_t TOTAL_LIMIT = 16 * 1024 * 1024;
static const size_t MAX_FILES = 2000;

static string lower(string s)
{
  for (char& c : s) c = (char)tolower((unsigned char)c);
  return s;
}

static bool endsWith(const string& s, const string& tail)
{
  return s.size() > tail.size() &&
         s.compare(s.size() - tail.size(), tail.size(), tail) == 0;
}

static string sha256(const string& data)
{
  unsigned char md[EVP_MAX_MD_SIZE];
  unsigned int n = 0;
  if (EVP_Digest(data.data(), data.size(), md, &n, EVP_sha256(), NULL) != 1)
    return "";
  string hex;
  char two[3];
  for (unsigned int i = 0; i < n; i++) {
    snprintf(two, sizeof two, "%02x", md[i]);
    hex += two;
  }
  return hex;
}

// The hash of the file at PATH; "" for anything but a readable plain file.
static string fileHash(const fs::path& path)
{
  std::error_code ec;
  if (!fs::is_regular_file(fs::symlink_status(path, ec))) return "";
  if (fs::file_size(path, ec) > FILE_LIMIT || ec) return "";
  std::ifstream in(path, std::ios::binary);
  if (!in) return "";
  return sha256(string((std::istreambuf_iterator<char>(in)),
                       std::istreambuf_iterator<char>()));
}

// Written under another name first, so a reader never meets half a file.
static bool writeWhole(const fs::path& path, const string& data)
{
  fs::path tmp = path;
  tmp += ".new";
  std::error_code ec;
  fs::remove(tmp, ec);
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    out << data;
    out.close();
    if (!out) { fs::remove(tmp, ec); return false; }
  }
  fs::rename(tmp, path, ec);
  if (ec) { std::error_code e2; fs::remove(tmp, e2); }
  return !ec;
}

// RefMachine::parseFile ends the program on a line with too few fields.
static bool machinesReadable(const string& text)
{
  std::istringstream in(text);
  string line, whole;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    size_t b = line.find_first_not_of(" \t");
    if (b == string::npos || line[b] == '#') continue;
    whole += line;
    if (whole.back() == '\\') { whole.back() = ' '; continue; }
    std::istringstream fields(whole);
    string field;
    int n = 0;
    while (std::getline(fields, field, '\t'))
      if (!field.empty()) n++;
    if (n < 8) return false;
    whole.clear();
  }
  return whole.empty() && text.find('\0') == string::npos;
}

// The gateway host is the one CONFIG value the user's own computer puts into
// a command (ssh -J), so it must be a host name.
static bool gatewayIsHost(const string& text)
{
  std::istringstream in(text);
  string line;
  while (std::getline(in, line)) {
    const size_t b = line.find_first_not_of(" \t");
    if (b == string::npos ||
        lower(line.substr(b, 15)) != "frontendmachine") continue;
    string value = line.substr(b + 15);
    if (value.find('{') != string::npos) {
      // A value that goes on over several lines is no host.
      if (value.find('}') == string::npos) return false;
      for (char& c : value) if (c == '{' || c == '}') c = ' ';
    }
    std::istringstream rest(value);
    string word;
    while (rest >> word) {
      if (word[0] == ':') word.erase(0, 1);
      if (word.empty() || word == "-") continue;
      if (!isalnum((unsigned char)word[0]) ||
          word.find_first_not_of("abcdefghijklmnopqrstuvwxyz"
                                 "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
                                 "0123456789._-@:") != string::npos)
        return false;
    }
  }
  return true;
}

// A folder of the user's own.  Through a link the clean-up below would
// delete files somewhere else.
static bool ownFolder(const fs::path& path)
{
  std::error_code ec;
  const fs::file_status st = fs::symlink_status(path, ec);
  if (st.type() == fs::file_type::not_found) return true;
  if (st.type() != fs::file_type::directory) return false;
#ifndef _WIN32
  struct stat sb;
  if (lstat(path.c_str(), &sb) != 0 || sb.st_uid != geteuid()) return false;
  // Nobody else may write what decides the commands of this user's jobs.
  if ((sb.st_mode & 077) && chmod(path.c_str(), 0700) != 0) return false;
#endif
  return true;
}

bool SiteCache::accepts(const string& name, bool& unsafe)
{
  unsafe = name.empty() || name.size() > 128 ||
           !isalnum((unsigned char)name[0]) || name.back() == '.' ||
           name.find("..") != string::npos ||
           name.find_first_not_of("abcdefghijklmnopqrstuvwxyz"
                                  "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
                                  "0123456789._+-") != string::npos;
  if (unsafe) return false;

  const string low = lower(name);
  // Device names on Windows, whatever follows the first dot.
  const string stem = low.substr(0, low.find('.'));
  static const std::set<string> devices = {"con", "prn", "aux", "nul"};
  if (devices.count(stem) ||
      (stem.size() == 4 && isdigit((unsigned char)stem[3]) &&
       (stem.compare(0, 3, "com") == 0 || stem.compare(0, 3, "lpt") == 0)))
    return false;
  // localhost is always the user's own computer.
  if (low == "config.localhost" || low == "localhost.q") return false;

  static const std::set<string> plain = {"Machines", "Queues", "submit.site",
      "QueueManagers", "StartupMessage", "NewUserMessage"};
  return plain.count(name) ||
         (name.size() > 7 && name.compare(0, 7, "CONFIG.") == 0) ||
         endsWith(name, ".Q");
}

bool SiteCache::parseIndex(const string& text, vector<Entry>& entries,
                           string& why)
{
  entries.clear();
  std::set<string> seen;
  std::istringstream in(text);
  string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty() || line[0] == '#') continue;
    Entry e;
    if (line.size() < 67 || line.compare(64, 2, "  ") != 0) {
      why = "the server's INDEX has a line that is not a hash and a name";
      return false;
    }
    e.sha256 = line.substr(0, 64);
    e.name = line.substr(66);
    if (e.sha256.find_first_not_of("0123456789abcdef") != string::npos) {
      why = "the server's INDEX has a line that is not a hash and a name";
      return false;
    }
    bool unsafe;
    const bool wanted = accepts(e.name, unsafe);
    if (unsafe) {
      why = "the server's INDEX has a name that is not allowed";
      return false;
    }
    if (!wanted) continue;
    // Two names that are one file on Windows and macOS would never agree
    // with the INDEX, so the first is taken.
    if (!seen.insert(lower(e.name)).second) continue;
    entries.push_back(e);
    if (entries.size() > MAX_FILES) {
      why = "the server's INDEX lists too many files";
      return false;
    }
  }
  if (!seen.count("machines")) {
    why = "the server's INDEX lists no Machines";
    return false;
  }
  return true;
}

SiteCache::Result SiteCache::update(const string& dirName, const Fetch& fetch,
                                    string& why)
{
  why.clear();
  string index;
  const int status = fetch("INDEX", INDEX_LIMIT, index);
  if (status == 404) return NOT_PUBLISHED;
  if (status != 200) {
    why = "the server's INDEX could not be read";
    return FAILED;
  }
  vector<Entry> entries;
  if (!parseIndex(index, entries, why)) return FAILED;

  const fs::path dir(dirName), part(dirName + ".part");
  std::error_code ec;
  fs::create_directories(dir.parent_path(), ec);
  if (!ownFolder(dir.parent_path().parent_path()) ||
      !ownFolder(dir.parent_path()) || !ownFolder(dir) || !ownFolder(part)) {
    why = dir.parent_path().string() + " is a link or not a folder of yours";
    return FAILED;
  }
  vector<string> changed;
  std::set<string> names;
  size_t total = 0;
  for (const Entry& e : entries) {
    names.insert(e.name);
    if (fileHash(dir / e.name) == e.sha256) continue;
    changed.push_back(e.name);
    // Left by a start that ran out of time.
    if (fileHash(part / e.name) == e.sha256) continue;
    string body;
    if (fetch(e.name, FILE_LIMIT, body) != 200 || body.size() > FILE_LIMIT) {
      why = e.name + " could not be fetched";
      return FAILED;
    }
    total += body.size();
    if (total > TOTAL_LIMIT) {
      why = "the server publishes too much";
      return FAILED;
    }
    if (sha256(body) != e.sha256) {
      why = e.name + " is not the file the server's INDEX lists";
      return FAILED;
    }
    if (e.name == "Machines" && !machinesReadable(body)) {
      why = "the server's Machines has an incomplete line";
      return FAILED;
    }
    if (e.name.compare(0, 7, "CONFIG.") == 0 && !gatewayIsHost(body)) {
      why = e.name + " has a gateway that is not a host name";
      return FAILED;
    }
    fs::create_directories(part, ec);
    if (!ownFolder(part)) {
      why = "cannot protect " + part.string();
      return FAILED;
    }
    if (!writeWhole(part / e.name, body)) {
      why = "cannot write in " + part.string();
      return FAILED;
    }
  }

  vector<fs::path> gone;
  for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
    const string name = it->path().filename().string();
    if (name != "INDEX" && !names.count(name)) gone.push_back(it->path());
  }
  if (changed.empty() && gone.empty()) return UNCHANGED;

  // A CONFIG or queue file is there before the lists that name it.
  std::stable_partition(changed.begin(), changed.end(), [](const string& n) {
    return n != "Machines" && n != "Queues"; });
  if (!fs::exists(dir, ec)) {
    // The first time the folder appears complete or not at all.
    vector<fs::path> extra;
    for (fs::directory_iterator it(part, ec), end; !ec && it != end; it.increment(ec))
      if (!names.count(it->path().filename().string())) extra.push_back(it->path());
    for (const fs::path& p : extra) fs::remove(p, ec);
    fs::rename(part, dir, ec);
    if (ec) {
      why = "cannot make " + dirName;
      return FAILED;
    }
  } else {
    for (const string& n : changed) {
      fs::rename(part / n, dir / n, ec);
      if (ec) {
        why = "cannot replace " + (dir / n).string();
        return FAILED;
      }
    }
    for (const fs::path& p : gone) fs::remove(p, ec);
    fs::remove_all(part, ec);
  }
  writeWhole(dir / "INDEX", index);   // for people; the hashes decide
  return UPDATED;
}
