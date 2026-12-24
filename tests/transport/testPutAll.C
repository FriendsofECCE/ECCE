// Copies of a launch over a stand-in ssh that counts its sessions (#1504):
// all files in one session, byte for byte, with their modes, over an older
// read-only copy; one by one again where the host has no tar.
//   testPutAll WORKDIR   (WORKDIR/bin/ssh is written here)
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>
#include "comm/OpenSshTransport.H"
using std::string;

static string slurp(const string& f)
{ std::ifstream i(f.c_str(), std::ios::binary);
  return string(std::istreambuf_iterator<char>(i), std::istreambuf_iterator<char>()); }
static int bad = 0;
static void check(bool ok, const string& what)
{ std::cout << (ok ? "ok   " : "FAIL ") << what << std::endl; if (!ok) bad++; }

int main(int argc, char **argv)
{
  if (argc < 2) return 2;
  const string w = argv[1], log = w + "/sessions";
  for (const char *d : {"/bin", "/a", "/b dir", "/run", "/notar"}) mkdir((w + d).c_str(), 0755);
  { std::ofstream s((w + "/bin/ssh").c_str());
    s << "#!/bin/sh\nfor a; do [ \"$a\" = -G ] && exit 0; done\necho x >> '" << log << "'\nsleep ${ECCE_TEST_DELAY:-0}\n"
         "[ -n \"$ECCE_TEST_NOTAR\" ] && PATH='" << w << "/notar':$PATH\n"
         "for last; do :; done\neval \"$last\"\n"; }
  chmod((w + "/bin/ssh").c_str(), 0755);
  { std::ofstream s((w + "/notar/tar").c_str()); s << "#!/bin/sh\nexit 127\n"; }
  chmod((w + "/notar/tar").c_str(), 0755);
  setenv("PATH", (w + "/bin:" + getenv("PATH")).c_str(), 1);
  setenv("ECCE_SSH_BACKEND", "openssh", 1);
  std::vector<string> files, names;
  for (int i = 0; i < 8; i++) {
    names.push_back(i == 3 ? "-it's 3" : "file" + std::to_string(i));
    files.push_back(w + (i % 2 ? "/b dir/" : "/a/") + names.back());
    std::ofstream f(files.back().c_str(), std::ios::binary);
    for (int k = 0; k < 130000; k++) f.put((char)(k * 7 + i));
    f.close();
    chmod(files.back().c_str(), i == 2 ? 0755 : 0640);
  }
  { std::ofstream o((w + "/run/file0").c_str()); o << "old"; }
  chmod((w + "/run/file0").c_str(), 0444);
  OpenSshTransport t("host", 22, "");
  auto same = [&](const string& dir) {
    for (size_t i = 0; i < files.size(); i++) {
      struct stat sb;
      if (slurp(files[i]) != slurp(dir + "/" + names[i]) ||
          stat((dir + "/" + names[i]).c_str(), &sb) != 0 ||
          (sb.st_mode & 0777) != (i == 2 ? 0755u : 0640u)) return false;
    }
    return true;
  };
  auto now = []() { return std::chrono::steady_clock::now(); };
  auto count = [&]() { size_t n = slurp(log).size() / 2; unlink(log.c_str()); return n; };
  auto secs = [&](std::chrono::steady_clock::time_point a)
    { return std::chrono::duration<double>(now() - a).count(); };

  auto a = now();
  check(t.putAll(files, w + "/run"), "all files in one go");
  double s = secs(a);
  size_t n = count();
  std::cout << "     together: " << n << " sessions, " << s << " s" << std::endl;
  check(n == 1, "one session");
  check(same(w + "/run"), "same bytes and modes");
  check(t.putAll(files, w + "/new dir") && same(w + "/new dir"), "a new directory is made");
  count();
  mkdir((w + "/single").c_str(), 0755);
  string err;
  bool ok = true;
  a = now();
  for (const string& f : files) ok = t.putTree(f, w + "/single", err) && ok;
  s = secs(a);
  std::cout << "     one by one: " << count() << " sessions, " << s << " s" << std::endl;
  check(ok && same(w + "/single"), "one by one gives the same");
  files.push_back(w + "/b dir/file0");
  check(!t.putAll(files, w + "/run"), "two files of one name are refused");
  files.pop_back();
  setenv("ECCE_TEST_NOTAR", "1", 1);
  check(!t.putAll(files, w + "/run"), "a failed copy says so");
  return bad ? 1 : 0;
}
