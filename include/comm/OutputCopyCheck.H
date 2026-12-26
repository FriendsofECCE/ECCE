// The checks the job store makes on the outputs it copies back from the
// compute host (#732).  Header only, no ECCE dependencies, so
// tests/jobstore compiles it with plain g++.
#ifndef OUTPUTCOPYCHECK_H
#define OUTPUTCOPYCHECK_H

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include "util/Filesystem.H"
#include <string>
#include <map>
#include <vector>
#include <system_error>

namespace OutputCopyCheck {

// The line a code prints only when it ends normally.  An output copied back
// without it is not a finished result, whatever the job's exit status said.
inline std::string normalTerminationMarker(const std::string& code)
{
  std::string lc;
  for (size_t i = 0; i < code.size(); i++)
    lc += (char)tolower((unsigned char)code[i]);
  if (lc == "orca") return "ORCA TERMINATED NORMALLY";
  if (lc == "cp2k") return "PROGRAM ENDED AT";
  if (lc == "ecce-qm") return "end_of_output";
  if (lc == "xtb") return "normal termination of xtb";
  if (lc == "crest") return "CREST terminated normally";
  if (lc == "mlp") return "ecce-mlp terminated normally";
  return "";
}

// The monitor's file message carries the count as "1" or, since #732,
// "1:<size on the host>".  An older store reads the count with atoi and
// ignores the size; an older monitor gives no size (-1 here).
inline int parseCountToken(const char* tok, long long& hostSize)
{
  hostSize = -1;
  if (tok == 0) return 0;
  int count = atoi(tok);
  const char* colon = strchr(tok, ':');
  if (colon && colon[1] >= '0' && colon[1] <= '9')
    hostSize = atoll(colon + 1);
  return count;
}

// -1 when the file does not exist.
// std::filesystem: plain stat() has a 32-bit size on MinGW.
inline long long localSize(const std::string& path)
{
  std::error_code ec;
  const auto n = ecce::fs::file_size(ecce::fs::path(path), ec);
  return ec ? -1 : (long long)n;
}

// True when the copy is missing or shorter than the file the host named.
// An unknown host size (-1) only fails a missing copy.
inline bool copyIsShort(long long local, long long host)
{
  if (local < 0) return true;
  return host >= 0 && local < host;
}

// Whether a copy is not the host's file.  final: the job had ended when the
// host was asked, so a larger copy is damaged too; while a job runs the file
// may have grown since.
inline bool copyIsNotWhole(long long local, long long host, bool final)
{
  return copyIsShort(local, host) || (final && host >= 0 && local > host);
}

// What is wrong with such a copy, after the file's name.
inline std::string notWholeText(long long local, long long host)
{
  if (local < 0) return "did not arrive";
  if (local <= host)
    return "arrived short: " + std::to_string(local) + " of " +
           std::to_string(host) + " bytes";
  return "arrived damaged: " + std::to_string(local) + " bytes, the compute "
         "host has " + std::to_string(host);
}

// The size to hold a second copy against: a file still written in between
// may have any size from the first answer to the second.
inline long long sizeAfterRecopy(long long local, long long before, long long after)
{
  return local >= before && local <= after ? local : after;
}

// The shell lines that print "<bytes> <name>" for each file in dir that one of
// the patterns matches, then a last line.  Both arguments are quoted already.
// One stat for all: a folder can hold thousands of files on a slow disk.  It
// also gives the size of a file that may not be read.
inline std::string sizesScript(const std::string& dir, const std::string& patterns)
{
  return "cd " + dir + " || exit 1\n"
         "LC_ALL=C; export LC_ALL\n"
         "{ if \\stat -Lc %s . >/dev/null; then\n"
         "\\stat -Lc '%F:%s %n' -- " + patterns + "\n"
         "elif \\stat -Lf %z . >/dev/null; then\n"
         "\\stat -Lf '%HT:%z %N' -- " + patterns + "\n"
         "else for f in " + patterns + "; do\n"
         "[ -f \"$f\" ] || continue\n"
         "s=$(\\ls -lnL -- \"$f\") || continue\n"
         "set -f; set -- $s; set +f\n"
         "printf 'regular:%s %s\\n' \"$5\" \"$f\"\n"
         "done; fi; } 2>/dev/null | sed -n 's/^[Rr]egular[^:]*://p'\n"
         "echo ecce-sizes-end";
}

// "<inode>|<bytes>|<time, all digits>| <name>" for each file.  Nothing on a
// host without stat: no file is then called old.
inline std::string identityLines(const std::string& files)
{
  return "{ if \\stat -c %s . >/dev/null; then\n"
         "\\stat -c '%i|%s|%y| %n' -- " + files + "\n"
         "elif \\stat -f %z . >/dev/null; then\n"
         "\\stat -f '%i|%z|%Fm| %N' -- " + files + "\n"
         "fi; } 2>/dev/null";
}

// Lists the run folder before the job starts.
inline std::string listEarlierScript(const std::string& dir)
{
  return "cd " + dir + " || exit 1\n"
         "LC_ALL=C; export LC_ALL\n"
         "rm -f .ecce.before\n" +
         identityLines("*") + " > .ecce.before\n:";
}

// The matching files that the job left as they were, printed as sizesScript
// does.
inline std::string earlierScript(const std::string& dir, const std::string& patterns)
{
  return "cd " + dir + " || exit 1\n"
         "[ -s .ecce.before ] || { echo ecce-sizes-end; exit 0; }\n"
         "LC_ALL=C; export LC_ALL\n" +
         identityLines(patterns) + " | grep -xF -f .ecce.before |\n"
         "sed 's/^[^|]*|[^|]*|[^|]*| /0 /'\n"
         "echo ecce-sizes-end";
}

// Whether a file that only a wildcard asked for is stored in the calculation.
// trajectories: they are kept there, not in an archive or on the host.
inline bool storedByPattern(const std::string& name, bool trajectories,
                            bool metadynamics)
{
  if (name == "results.h5") return true;
  const size_t dot = name.rfind('.');
  const std::string ext = dot == std::string::npos ? "" : name.substr(dot + 1);
  if (ext == "cub" || ext == "cube" || ext == "pdos") return true;
  if (ext == "trj" || ext == "rst" || ext == "pmf") return trajectories;
  return metadynamics && (ext == "db" || ext == "movecs" || ext == "vmovecs" ||
                          ext == "vpp" || ext == "psp");
}

// The name a file is stored under: a code may map its suffix to another.
inline std::string storedName(const std::string& name,
                              const std::map<std::string, std::string>& suffixes)
{
  const size_t dot = name.rfind('.');
  if (dot == std::string::npos || dot + 1 == name.size()) return name;
  const auto m = suffixes.find(name.substr(dot + 1));
  if (m == suffixes.end()) return name;
  return (dot == 0 ? std::string() : name.substr(0, dot + 1)) + m->second;
}

// The names a stored main output can have on the host: its own, every suffix
// that is mapped to its, and each with a batch number (foo???.out).
inline std::vector<std::string> hostNames(const std::string& stored,
                              const std::map<std::string, std::string>& suffixes)
{
  std::vector<std::string> names(1, stored);
  for (const auto& m : suffixes) {
    const std::string to = "." + m.second;
    if (stored.size() > to.size() &&
        stored.compare(stored.size() - to.size(), to.size(), to) == 0)
      names.push_back(stored.substr(0, stored.size() - m.second.size()) + m.first);
  }
  const size_t plain = names.size();
  for (size_t i = 0; i < plain; i++) {
    std::string n = names[i];
    const size_t dot = n.rfind('.');
    if (dot != std::string::npos && dot > 0) names.push_back(n.insert(dot, "???"));
  }
  return names;
}

// Reads what sizesScript printed; false when its last line is missing, for
// then the list may be cut off too.
inline bool readSizes(const std::string& text, std::map<std::string, long long>& sizes)
{
  std::istringstream in(text);
  std::string line;
  std::map<std::string, long long> got;
  while (std::getline(in, line)) {
    if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
    if (line == "ecce-sizes-end") {
      sizes.swap(got);
      return true;
    }
    const size_t sp = line.find(' ');
    if (sp == std::string::npos || sp == 0 || sp + 1 == line.size() ||
        line.find_first_not_of("0123456789") != sp) continue;
    got[line.substr(sp + 1)] = atoll(line.c_str());
  }
  return false;
}

// Whether the marker occurs in the file's last 4 MB (the codes print it at
// the end; a 60 MB output need not be read whole).
inline bool hasMarker(const std::string& path, const std::string& marker)
{
  if (marker.empty()) return true;
  std::ifstream in(path.c_str(), std::ios::binary);
  if (!in) return false;
  const std::streamoff tail = 4 * 1024 * 1024;
  in.seekg(0, std::ios::end);
  std::streamoff size = in.tellg();
  in.seekg(size > tail ? size - tail : 0, std::ios::beg);
  std::ostringstream oss;
  oss << in.rdbuf();
  return oss.str().find(marker) != std::string::npos;
}

inline std::string sizeText(long long n)
{
  char buf[64];
  if (n < 0) return "no file";
  if (n < 10 * 1024) snprintf(buf, sizeof buf, "%lld bytes", n);
  else if (n < 10LL * 1024 * 1024) snprintf(buf, sizeof buf, "%lld KB", n / 1024);
  else snprintf(buf, sizeof buf, "%lld MB", n / (1024 * 1024));
  return buf;
}

// The reason a run's state gives when the output that came back is not the
// whole of what the run wrote.  marker is empty when the code has none.
inline std::string incompleteOutputReason(const std::string& fileName,
                                          const std::string& marker,
                                          long long local, long long host)
{
  std::string r = "The output copied back is incomplete: " + fileName;
  if (local < 0) r += " did not arrive";
  else if (local == 0) r += " arrived empty";
  else if (host > local) r += " has " + sizeText(local) + " of " + sizeText(host);
  else if (!marker.empty()) r += " has no '" + marker + "'";
  if (local <= 0 && host > 0)
    r += " (" + sizeText(host) + " in the run directory)";
  r += ". Use ecce-fetch to copy it from the run directory.";
  return r;
}

// A reason that describes ECCE's contact with the job rather than the job
// itself; the job's own reason always replaces it.
inline bool isContactReason(const std::string& reason)
{
  return reason.rfind("Could not reconnect to the job", 0) == 0;
}

} // namespace OutputCopyCheck

#endif // OUTPUTCOPYCHECK_H
