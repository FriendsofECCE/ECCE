#include <dirent.h>
#include <sys/stat.h>
#include <zlib.h>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>

#include "dsm/StoredFiles.H"

using std::map;
using std::string;
using std::vector;

namespace {

// A zip file.  ECCE's own are not compressed (the packages are); one made by
// another tool may be.  The file is open only while it is read: Windows can
// neither replace nor remove an open one.
class Archive {
public:
  Archive(const string& path, const struct stat& st)
    : p_path(path), p_size(st.st_size), p_time(st.st_mtime)
  {
    if (!index()) p_reason = "it is damaged";
    if (p_reason.empty()) {
      p_reason = StoredFiles::badName(p_all);
    }
    if (!p_reason.empty()) {
      p_reason = "archive " + path + " refused: " + p_reason;
      std::cerr << "Example " << p_reason << std::endl;
      p_entries.clear();
    }
    p_all.clear();
  }

  const string& reason() const { return p_reason; }

  bool same(const struct stat& st) const
  {
    return p_size == (unsigned long long)st.st_size && p_time == st.st_mtime;
  }

  bool holds(const string& dir) const
  {
    auto it = p_entries.lower_bound(dir + "/");
    return it != p_entries.end() &&
           it->first.compare(0, dir.size() + 1, dir + "/") == 0;
  }

  vector<string> names(const string& dir) const
  {
    vector<string> out;
    const string base = dir + "/";
    auto it = p_entries.lower_bound(base);
    while (it != p_entries.end() && it->first.compare(0, base.size(), base) == 0) {
      const string name = it->first.substr(
          base.size(), it->first.find('/', base.size()) - base.size());
      const bool folder = it->first.size() > base.size() + name.size();
      out.push_back(name);
      // '0' follows '/': the first entry behind everything in the folder
      if (folder) it = p_entries.lower_bound(base + name + "0");
      else ++it;
    }
    return out;
  }

  bool has(const string& name) const { return p_entries.count(name) > 0; }

  bool read(const string& name, string& out)
  {
    auto it = p_entries.find(name);
    if (it == p_entries.end()) return false;
    const Entry& e = it->second;
    std::ifstream in(p_path.c_str(), std::ios::binary);
    string head;
    if (!bytes(in, e.header, 30, head) || head.compare(0, 4, "PK\3\4") != 0)
      return false;
    const unsigned long long at =
        e.header + 30ULL + num(head, 26, 2) + num(head, 28, 2);
    if (e.deflated) {
      string body;
      if (!bytes(in, at, e.packed, body) || !unpack(body, e.size, out))
        return false;
    } else if (!bytes(in, at, e.size, out)) {
      return false;
    }
    return crc32(crc32(0, 0, 0), reinterpret_cast<const Bytef*>(out.data()),
                 out.size()) == e.crc;
  }

private:
  struct Entry { unsigned long header, packed, size, crc; bool deflated; };

  // False unless it gives exactly the size the index says, so a small file
  // cannot fill the memory.
  static bool unpack(string& body, size_t size, string& out)
  {
    out.clear();
    z_stream z = z_stream();
    if (inflateInit2(&z, -MAX_WBITS) != Z_OK) return false;
    z.next_in = reinterpret_cast<Bytef*>(&body[0]);
    z.avail_in = body.size();
    char buf[65536];
    int state = Z_OK;
    while (state == Z_OK && out.size() <= size) {
      z.next_out = reinterpret_cast<Bytef*>(buf);
      z.avail_out = sizeof buf;
      state = inflate(&z, Z_NO_FLUSH);
      out.append(buf, sizeof buf - z.avail_out);
    }
    inflateEnd(&z);
    return state == Z_STREAM_END && out.size() == size;
  }

  static unsigned long num(const string& s, size_t at, int n)
  {
    unsigned long v = 0;
    while (n--) v = v << 8 | (unsigned char)s[at + n];
    return v;
  }

  bool bytes(std::ifstream& in, unsigned long long at, size_t n,
             string& out) const
  {
    out.clear();
    if (at + n > p_size) return false;
    out.resize(n);
    in.clear();
    in.seekg(at);
    return n == 0 || in.read(&out[0], n);
  }

  bool index()
  {
    std::ifstream in(p_path.c_str(), std::ios::binary);
    if (!in) return false;
    const size_t tail = std::min<unsigned long long>(p_size, 22 + 65535);
    string end, dir;
    if (!bytes(in, p_size - tail, tail, end)) return false;
    const size_t e = end.rfind("PK\5\6");
    if (e == string::npos || e + 22 > end.size()) return false;
    if (!bytes(in, num(end, e + 16, 4), num(end, e + 12, 4), dir)) return false;
    size_t at = 0;
    for (unsigned long n = num(end, e + 10, 2); n > 0; n--) {
      if (at + 46 > dir.size() || dir.compare(at, 4, "PK\1\2") != 0) return false;
      const size_t len = num(dir, at + 28, 2);
      if (at + 46 + len > dir.size()) return false;
      p_all.push_back(dir.substr(at + 46, len));
      const unsigned long method = num(dir, at + 10, 2);
      if ((method != 0 && method != 8) || num(dir, at + 8, 2) & 1) {
        p_reason = "it is encrypted or compressed in a way ECCE cannot read";
        return true;
      }
      // A folder's own entry says nothing the files in it don't say.
      if (p_all.back().empty() || p_all.back().back() != '/')
        p_entries[p_all.back()] = {
            num(dir, at + 42, 4), num(dir, at + 20, 4), num(dir, at + 24, 4),
            num(dir, at + 16, 4), method == 8};
      at += 46 + len + num(dir, at + 30, 2) + num(dir, at + 32, 2);
    }
    return true;
  }

  string p_path;
  unsigned long long p_size;
  time_t p_time;
  map<string, Entry> p_entries;
  vector<string> p_all;   // every name as written, repeated ones too
  string p_reason;
};

string lower(string s)
{
  for (char& c : s)
    if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
  return s;
}

// What is wrong with one file or folder name, "" if nothing.
string badPart(const string& part)
{
  if (part.empty()) return "an empty name";
  if (part == "." || part == "..") return "it leads out of its folder";
  for (unsigned char c : part) {
    if (c < 32 || c == 127) return "a control character";
    // Windows' file calls would turn these into other letters.
    if (c > 127) return "a letter outside ASCII";
    if (strchr("\\:<>\"|?*", c)) return string("the character ") + char(c);
  }
  if (part.back() == '.' || part.back() == ' ')
    return "a dot or a space at the end";
  // Devices on Windows, with any extension.
  string stem = lower(part.substr(0, part.find('.')));
  stem.erase(stem.find_last_not_of(' ') + 1);
  static const char *const devices[] = {"con", "prn", "aux", "nul", "conin$",
                                        "conout$"};
  for (const char *d : devices)
    if (stem == d) return "a device name on Windows";
  if (stem.size() == 4 && stem[3] >= '0' && stem[3] <= '9' &&
      (stem.compare(0, 3, "com") == 0 || stem.compare(0, 3, "lpt") == 0))
    return "a device name on Windows";
  return "";
}

string printable(string s)
{
  for (char& c : s)
    if ((unsigned char)c < 32 || (unsigned char)c > 126) c = '?';
  return "\"" + s + "\"";
}

bool onDisk(const string& path)
{
  struct stat st;
  return stat(path.c_str(), &st) == 0;
}

map<string, std::unique_ptr<Archive> > archives;   // by the set's folder

// The archive that holds this path and the path's name in it; null for a
// path in a plain folder.
Archive *archiveOf(const string& path, string& inside)
{
  const string whole = path + "/";
  const size_t at = whole.rfind("/stored/");
  if (at == string::npos) return 0;
  // <set>/<example> or <set>/<topic>/<example>
  size_t cut = at;
  for (int up = 0; up < 2 && cut != 0; up++) {
    cut = path.rfind('/', cut - 1);
    if (cut == string::npos) return 0;
    const string dir = path.substr(0, cut);
    // Looked up each time: one may be downloaded or replaced while ECCE runs.
    const string zip = dir + "/stored.zip";
    struct stat st;
    if (stat(zip.c_str(), &st) != 0) {
      archives.erase(dir);
      continue;
    }
    std::unique_ptr<Archive>& a = archives[dir];
    if (!a || !a->same(st)) a.reset(new Archive(zip, st));
    if (a->holds(path.substr(cut + 1, at + 7 - cut - 1))) {
      inside = path.substr(cut + 1);
      return a.get();
    }
  }
  return 0;
}

}  // namespace

namespace StoredFiles {

bool isDir(const string& path)
{
  string inside;
  if (Archive *a = archiveOf(path, inside)) return a->holds(inside);
  struct stat st;
  return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

vector<string> names(const string& dir)
{
  vector<string> out;
  string inside;
  if (Archive *a = archiveOf(dir, inside)) {
    out = a->names(inside);
  } else if (DIR *d = opendir(dir.c_str())) {
    while (struct dirent *e = readdir(d)) out.push_back(e->d_name);
    closedir(d);
  }
  out.erase(std::remove_if(out.begin(), out.end(), [](const string& n) {
              return n == "." || n == ".." || n.compare(0, 10, ".ecce-meta") == 0;
            }), out.end());
  std::sort(out.begin(), out.end());
  return out;
}

bool exists(const string& path)
{
  string inside;
  if (Archive *a = archiveOf(path, inside)) return a->has(inside);
  return onDisk(path);
}

bool read(const string& path, string& out)
{
  string inside;
  if (Archive *a = archiveOf(path, inside)) return a->read(inside, out);
  out.clear();
  std::ifstream in(path.c_str(), std::ios::binary);
  if (!in) return false;
  out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  return !in.bad();
}

string badName(const vector<string>& entries)
{
  // lower-case path -> as written, with a "/" at the end for a folder
  map<string, string> seen;
  for (const string& entry : entries) {
    const string bad = "bad name " + printable(entry) + ": ";
    if (!entry.empty() && entry[0] == '/') return bad + "it starts with /";
    size_t from = 0;
    do {
      const size_t slash = entry.find('/', from);
      const bool folder = slash != string::npos;
      string part = entry.substr(from, folder ? slash - from : slash);
      string why = badPart(part);
      if (why.empty() && !folder && part.size() > 3 &&
          part.compare(part.size() - 3, 3, ".gz") == 0) {
        part.resize(part.size() - 3);
        why = badPart(part);
      }
      if (!why.empty()) return bad + why;
      const string path = entry.substr(0, from) + part;
      const string mine = folder ? path + "/" : path;
      auto put = seen.emplace(lower(path), mine);
      if (!put.second && !(folder && put.first->second == mine))
        return bad + "the same file or folder as " +
               printable(put.first->second) +
               " where upper and lower case are one";
      from = folder ? slash + 1 : entry.size();
    } while (from < entry.size());
  }
  return "";
}

string refused(const string& path)
{
  string inside;
  if (archiveOf(path, inside)) return "";
  for (string dir = path; dir.find('/') != string::npos;) {
    dir.erase(dir.rfind('/'));
    auto it = archives.find(dir);
    if (it != archives.end() && it->second && !it->second->reason().empty())
      return it->second->reason();
  }
  return "";
}

}  // namespace StoredFiles
