#include <dirent.h>
#include <sys/stat.h>
#include <zlib.h>

#include <algorithm>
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

// A zip file whose entries are not compressed (the packages compress it).
class Archive {
public:
  explicit Archive(const string& path) : p_in(path.c_str(), std::ios::binary)
  {
    if (!index()) {
      std::cerr << "Example archive cannot be read: " << path << std::endl;
      p_entries.clear();
    }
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
    string head;
    if (!bytes(it->second.header, 30, head) || head.compare(0, 4, "PK\3\4") != 0)
      return false;
    return bytes(it->second.header + 30ULL + num(head, 26, 2) + num(head, 28, 2),
                 it->second.size, out) &&
           crc32(crc32(0, 0, 0), reinterpret_cast<const Bytef*>(out.data()),
                 out.size()) == it->second.crc;
  }

private:
  struct Entry { unsigned long header, size, crc; };

  static unsigned long num(const string& s, size_t at, int n)
  {
    unsigned long v = 0;
    while (n--) v = v << 8 | (unsigned char)s[at + n];
    return v;
  }

  bool bytes(unsigned long long at, size_t n, string& out)
  {
    out.clear();
    if (at + n > p_size) return false;
    out.resize(n);
    p_in.clear();
    p_in.seekg(at);
    return n == 0 || p_in.read(&out[0], n);
  }

  bool index()
  {
    if (!p_in.seekg(0, std::ios::end)) return false;
    p_size = p_in.tellg();
    const size_t tail = std::min<unsigned long long>(p_size, 22 + 65535);
    string end, dir;
    if (!bytes(p_size - tail, tail, end)) return false;
    const size_t e = end.rfind("PK\5\6");
    if (e == string::npos || e + 22 > end.size()) return false;
    if (!bytes(num(end, e + 16, 4), num(end, e + 12, 4), dir)) return false;
    size_t at = 0;
    for (unsigned long n = num(end, e + 10, 2); n > 0; n--) {
      if (at + 46 > dir.size() || dir.compare(at, 4, "PK\1\2") != 0) return false;
      const size_t len = num(dir, at + 28, 2);
      if (at + 46 + len > dir.size() || num(dir, at + 10, 2) != 0) return false;
      p_entries[dir.substr(at + 46, len)] = {
          num(dir, at + 42, 4), num(dir, at + 24, 4), num(dir, at + 16, 4)};
      at += 46 + len + num(dir, at + 30, 2) + num(dir, at + 32, 2);
    }
    return true;
  }

  std::ifstream p_in;
  unsigned long long p_size = 0;
  map<string, Entry> p_entries;
};

bool onDisk(const string& path)
{
  struct stat st;
  return stat(path.c_str(), &st) == 0;
}

// The archive that holds this path and the path's name in it; null for a
// path in a plain folder.
Archive *archiveOf(const string& path, string& inside)
{
  static map<string, std::unique_ptr<Archive> > archives;
  const string whole = path + "/";
  const size_t at = whole.rfind("/stored/");
  if (at == string::npos) return 0;
  // <set>/<example> or <set>/<topic>/<example>
  size_t cut = at;
  for (int up = 0; up < 2 && cut != 0; up++) {
    cut = path.rfind('/', cut - 1);
    if (cut == string::npos) return 0;
    const string dir = path.substr(0, cut);
    auto it = archives.find(dir);
    if (it == archives.end()) {
      const string zip = dir + "/stored.zip";
      it = archives.emplace(dir, std::unique_ptr<Archive>(
               onDisk(zip) ? new Archive(zip) : 0)).first;
    }
    if (it->second &&
        it->second->holds(path.substr(cut + 1, at + 7 - cut - 1))) {
      inside = path.substr(cut + 1);
      return it->second.get();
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

}  // namespace StoredFiles
