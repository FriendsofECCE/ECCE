// Files of a launch over a stand-in ssh that counts its sessions (#1504):
// all in one session or none at all, with every shell a host may have; and
// joined commands whose answers a path or an error text cannot imitate.
//   testPutAll WORKDIR
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include "comm/DirectTransport.H"
#include "comm/OpenSshTransport.H"
#include "comm/RCommand.H"
#include "comm/RemoteSteps.H"
#include "comm/SendFile.H"
using std::string;
typedef RemoteTransport RT;

static int bad = 0;
static void check(bool ok, const string& what)
{ std::cout << (ok ? "ok   " : "FAIL ") << what << std::endl; if (!ok) bad++; }
static string slurp(const string& f)
{ std::ifstream i(f.c_str(), std::ios::binary);
  return string(std::istreambuf_iterator<char>(i), std::istreambuf_iterator<char>()); }
static void write(const string& f, const string& s, int mode = 0644)
{ unlink(f.c_str()); { std::ofstream o(f.c_str(), std::ios::binary); o << s; } chmod(f.c_str(), mode); }
static int entries(const string& d)
{ int n = -2; if (DIR *p = opendir(d.c_str())) { while (readdir(p)) n++; closedir(p); } return n; }
static string which(const string& name)
{ for (const char *d : {"/usr/bin/", "/bin/"}) if (access((d + name).c_str(), X_OK) == 0) return d + name;
  return ""; }

int main(int argc, char **argv)
{
  if (argc < 2) return 2;
  const string w = argv[1], log = w + "/sessions";
  for (const char *d : {"/bin", "/a", "/b dir", "/none", "/state", "/real", "/real/run", "/logical"})
    mkdir((w + d).c_str(), 0700);
  // ssh joins its arguments and hands them to the user's login shell.
  // ECCE_TEST_DATA filters what follows the script line on the way over.
  write(w + "/bin/ssh",
    "#!/bin/bash\nfor a; do [ \"$a\" = -G ] && exit 0; done\necho x >> '" + log + "'\n"
    "for a; do case \"$a\" in ControlPath=*) [ -e \"${a#*=}\" ] || : > \"${a#*=}\";; esac; done\n"
    "sleep ${ECCE_TEST_DELAY:-0}\nfor last; do :; done\n"
    "[ -n \"$ECCE_TEST_PATH\" ] && export PATH=\"$ECCE_TEST_PATH\"\n"
    "[ -n \"$ECCE_TEST_NOISE\" ] && echo \"$ECCE_TEST_NOISE\"\n"
    "if [ -n \"$ECCE_TEST_DATA\" ]; then\n"
    "  { IFS= read -r l; printf '%s\\n' \"$l\"; eval \"$ECCE_TEST_DATA\"; } |\n"
    "    ${ECCE_TEST_LOGIN:-/bin/sh} -c \"$last\"\n"
    "else exec ${ECCE_TEST_LOGIN:-/bin/sh} -c \"$last\"; fi\n", 0755);
  const string path = getenv("PATH");
  setenv("PATH", (w + "/bin:" + path).c_str(), 1);
  setenv("ECCE_SSH_BACKEND", "openssh", 1);
  setenv("XDG_RUNTIME_DIR", (w + "/state").c_str(), 1);

  std::vector<string> files, names;
  for (int i = 0; i < 8; i++) {
    names.push_back(i == 3 ? "-it's 3" : i == 5 ? "new\nline" : "file" + std::to_string(i));
    files.push_back(w + (i % 2 ? "/b dir/" : "/a/") + names.back());
    string s;
    // one is empty, one ends without a newline on a read boundary
    for (int k = 0; k < (i == 4 ? 0 : i == 6 ? 65536 : 130000 + i); k++) s += (char)(k * 7 + i);
    write(files.back(), s, i == 2 ? 0755 : 0640);
  }
  auto same = [&](const string& dir) {
    if (entries(dir) != (int)files.size()) return false;
    for (size_t i = 0; i < files.size(); i++) {
      struct stat sb;
      if (slurp(files[i]) != slurp(dir + "/" + names[i]) ||
          stat((dir + "/" + names[i]).c_str(), &sb) != 0 ||
          (sb.st_mode & 07777) != (i == 2 ? 0755u : 0640u)) return false;
    }
    return true;
  };
  auto count = [&]() { size_t n = slurp(log).size() / 2; unlink(log.c_str()); return n; };
  OpenSshTransport t("host", 22, "");
  string err;

  // A host whose sh and tools are all the named shell's own.
  std::vector<std::pair<string, string> > hosts;   // name, PATH; login = csh too
  for (const char *n : {"dash", "bash", "busybox", "ksh"}) {
    if (which(n).empty()) { std::cout << "skip " << n << ": not here" << std::endl; continue; }
    const string d = w + "/sh-" + n;
    mkdir(d.c_str(), 0700);
    symlink(which(n).c_str(), (d + "/sh").c_str());
    const bool bb = string(n) == "busybox";
    if (bb) {
      for (const char *c : {"head", "tail", "wc", "ln", "cp", "mv", "rm", "chmod", "mkdir", "cat", "find", "test", "chgrp", "stat", "base64"})
        symlink(which(n).c_str(), (d + "/" + c).c_str());
      const bool own = system((which(n) + " cksum </dev/null >/dev/null 2>&1").c_str()) == 0;
      symlink((own ? which(n) : which("cksum")).c_str(), (d + "/cksum").c_str());
    }
    hosts.push_back(std::make_pair(string(n), bb ? d : d + ":" + path));
  }
  for (size_t h = 0; h < hosts.size(); h++)
    for (const char *login : {"/bin/sh", "csh"}) {
      const string shell = login[0] == '/' ? login : which(login);
      if (shell.empty()) continue;
      const string n = hosts[h].first + ", login " + login, d = w + "/run" + std::to_string(h) + login[0];
      setenv("ECCE_TEST_PATH", hosts[h].second.c_str(), 1);
      setenv("ECCE_TEST_LOGIN", (shell + (login[0] == '/' ? "" : " -f")).c_str(), 1);
      mkdir(d.c_str(), 0755);
      count();
      write(d + "/file0", "old", 0444);
      const auto a = std::chrono::steady_clock::now();
      check(t.putAll(files, d, err) == RT::PUT_DONE && count() == 1 && same(d), n + ": all, in one session " + err);
      std::cout << "     " << std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count()
                << " s for 0.9 MB" << std::endl;
      check(t.putAll(files, d, err) == RT::PUT_DONE && same(d), n + ": again over the same files");
      check(t.putAll(files, d + "/new dir", err) == RT::PUT_DONE && same(d + "/new dir"), n + ": a new folder");
      mkdir((d + "/cut").c_str(), 0755);
      write(d + "/cut/file0", "old");
      for (const char *cut : {"head -c 130000", "head -c 130005", "head -c 500000"}) {
        setenv("ECCE_TEST_DATA", cut, 1);
        err = "";
        const RT::PutAll r = t.putAll(files, d + "/cut", err);
        check(r == RT::PUT_FAILED && err.find("did not arrive whole") != string::npos &&
              entries(d + "/cut") == 1 && slurp(d + "/cut/file0") == "old", n + ": cut off by '" + cut + "'");
        check(err.find(cut == string("head -c 500000") ? "/-it's 3:" : "/file1:") != string::npos, "     " + err);
      }
      setenv("ECCE_TEST_DATA", "cat; echo more", 1);
      check(t.putAll(files, d + "/cut", err) == RT::PUT_FAILED && err.find("more arrived") != string::npos &&
            entries(d + "/cut") == 1, n + ": more than was sent");
      setenv("ECCE_TEST_DATA", "tr '\\1' '\\2'", 1);
      check(t.putAll(files, d + "/cut", err) == RT::PUT_FAILED && err.find("/file0:") != string::npos &&
            entries(d + "/cut") == 1 && slurp(d + "/cut/file0") == "old", n + ": changed on the way: " + err);
      unsetenv("ECCE_TEST_DATA");
      mkdir((d + "/cut/file7").c_str(), 0755);
      check(t.putAll(files, d + "/cut", err) == RT::PUT_FAILED && err.find("file7") != string::npos &&
            slurp(d + "/cut/file0") == "old" && entries(d + "/cut") == 2, n + ": a folder in the way: " + err);

      // One file on its own over an older one.
      const string one = d + "/one", to = one + "/it's";
      auto id = [](const string& f) { struct stat s; return lstat(f.c_str(), &s) ? 0 : (long)s.st_ino; };
      auto mode = [](const string& f) { struct stat s; return stat(f.c_str(), &s) ? 0 : (int)(s.st_mode & 07777); };
      mkdir(one.c_str(), 0755);
      write(to, "old", 0644);
      std::ifstream reader(to.c_str());
      check(t.put(files[2], to, err) && slurp(to) == slurp(files[2]) && mode(to) == 0755 &&
            entries(one) == 1, n + ": one file over an old one, with its mode " + err);
      string was;
      std::getline(reader, was);
      check(was == "old", n + ": who had the old file open keeps it whole");
      write(to, "old", 0644);
      for (const char *cut : {"head -c 100000", "true"}) {
        setenv("ECCE_TEST_DATA", cut, 1);
        check(!t.put(files[0], to, err) && slurp(to) == "old" && mode(to) == 0644 && entries(one) == 1 &&
              err.find("did not arrive whole") != string::npos,
              n + ": one file cut off by '" + cut + "', the old one stays: " + err);
      }
      unsetenv("ECCE_TEST_DATA");
      check(!t.put(files[0], one, err) && entries(one) == 1, n + ": a folder of that name: " + err);
      symlink("it's", (one + "/link").c_str());
      const long link = id(one + "/link");
      check(t.put(files[0], one + "/link", err) && id(one + "/link") == link &&
            slurp(to) == slurp(files[0]) && entries(one) == 2, n + ": through a link, which stays " + err);
      struct stat dev;
      if (geteuid() != 0) t.put(files[0], "/dev/null", err);
      check(stat("/dev/null", &dev) == 0 && S_ISCHR(dev.st_mode), n + ": a device stays one");
      const long inode = id(to);
      chmod(one.c_str(), 0555);
      check(geteuid() == 0 || (t.put(files[2], to, err) && id(to) == inode && slurp(to) == slurp(files[2]) &&
            mode(to) == 0755), n + ": in place in a folder where nothing can be made " + err);
      check(geteuid() == 0 || (!t.put(files[2], one + "/new", err) && !err.empty() && entries(one) == 2),
            n + ": no new file there: " + err);
      chmod(one.c_str(), 0755);
      // A login through another one sends base64 behind the script.
      write(w + "/five", "12345", 0640);
      for (const char *data : {"MTIzNDU=", "MTIz"}) {
        const bool whole = data[4] != 0;
        write(to, "old", 0644);
        write(w + "/nested", "{\n" + SendFile(w + "/five").storeScript("'" + one + "/it'\\''s'", "base64 -d") +
              "} <<'END'\n" + data + "\nEND\n");
        const int rc = system(("PATH='" + hosts[h].second + "' sh '" + w + "/nested' 2>/dev/null").c_str());
        check((rc == 0) == whole && slurp(to) == (whole ? "12345" : "old") && entries(one) == 2,
              n + ": base64 behind the script, " + (whole ? "whole" : "cut off"));
      }
    }

  // One file on its own: what is cut off on the way, or cannot be read to its
  // end here, does not stay there under the file's name.
  setenv("ECCE_TEST_LOGIN", "/bin/sh", 1);
  {
    const string to = w + "/none/single";
    string err;
    setenv("ECCE_TEST_DATA", "head -c 100000", 1);
    check(!t.put(files[0], to, err) && !err.empty() && access(to.c_str(), F_OK) != 0,
          "one file cut off on the way is not left: " + err);
    unsetenv("ECCE_TEST_DATA");
    write(to, "old");
    // A folder can be opened, but not read: a read error after the start.
    check(!t.put(w + "/a", to, err) && err.find("cannot read") != string::npos &&
          slurp(to) == "old" && entries(w + "/none") == 1,
          "a file that cannot be read here leaves the old one: " + err);
    write(to, "old", 0444);
    check(geteuid() == 0 || (!t.put(files[0], to, err) && slurp(to) == "old"),
          "a protected file there is left as it is");
    unlink(to.c_str());
    check(t.put(files[4], to, err) && slurp(to).empty() && t.put(files[0], to, err) &&
          slurp(to) == slurp(files[0]), "one file, and an empty one, arrive whole");
    unlink(to.c_str());
  }

  // A rename that fails, or a session that ends, among the renames: every
  // file is as it was, also those whose new version was in place already.
  mkdir((w + "/badmv").c_str(), 0755);
  setenv("ECCE_TEST_LOGIN", "/bin/sh", 1);
  for (const char *fault : {"exit 1", "kill -TERM $PPID; exit 1"}) {
    write(w + "/badmv/mv", string("#!/bin/sh\ncase \"$*\" in *\"/4 ./-it's 3\") ") + fault +
          ";; esac\nexec " + which("mv") + " \"$@\"\n", 0755);
    setenv("ECCE_TEST_PATH", (w + "/badmv:" + path).c_str(), 1);
    const string d = w + "/half" + (fault[0] == 'k' ? "k" : "e");
    mkdir(d.c_str(), 0755);
    write(d + "/file0", "old 0", 0444);
    write(d + "/file2", "old 2");
    write(d + "/-it's 3", "old 3");
    check(t.putAll(files, d, err) == RT::PUT_FAILED && entries(d) == 3 && slurp(d + "/file0") == "old 0" &&
          slurp(d + "/file2") == "old 2" && slurp(d + "/-it's 3") == "old 3",
          string("the old files are back after '") + fault + "' among the renames: " + err);
  }
  unsetenv("ECCE_TEST_PATH"); unsetenv("ECCE_TEST_LOGIN");

  // A path that goes up from a link: the folder the kernel finds, also with
  // CDPATH set, is the one that is filled and entered.
  symlink((w + "/real/run").c_str(), (w + "/logical/link").c_str());
  mkdir((w + "/real/job").c_str(), 0755); mkdir((w + "/logical/job").c_str(), 0755);
  const string up = w + "/logical/link/../job";
  setenv("CDPATH", (w + "/logical").c_str(), 1);
  setenv("TAR_OPTIONS", "--exclude=file1", 1);
  check(t.putAll(files, up, err) == RT::PUT_DONE && same(w + "/real/job") && entries(w + "/logical/job") == 0,
        "link/.. is the physical folder");
  mkdir((w + "/links").c_str(), 0755);
  std::vector<string> twin(1, files[0]);
  twin.push_back(w + "/a/twin");
  link(files[0].c_str(), twin[1].c_str());
  struct stat s1, s2;
  check(t.putAll(twin, w + "/links", err) == RT::PUT_DONE && stat((w + "/links/file0").c_str(), &s1) == 0 &&
        stat((w + "/links/twin").c_str(), &s2) == 0 && s1.st_ino != s2.st_ino && s2.st_nlink == 1,
        "two names of one file become two files");

  // No checksum tool there: said before anything is done.
  setenv("ECCE_TEST_PATH", (w + "/none:" + path).c_str(), 1);
  write(w + "/none/cksum", "#!/bin/sh\nexit 127\n", 0755);
  check(t.putAll(files, w + "/none/x", err) == RT::PUT_NOT_HERE && access((w + "/none/x").c_str(), F_OK) != 0,
        "a host without the tools: one by one");
  unsetenv("ECCE_TEST_PATH");
  std::vector<string> two(files);
  two.push_back(w + "/a/" + names[1]);
  write(two.back(), "other");
  check(t.putAll(two, w + "/none/x", err) == RT::PUT_NOT_HERE, "two files of one name: one by one");

  // As on Windows: text gets the line ends of the other side, a file with a
  // NUL or a Ctrl-Z arrives byte for byte, and sizes are of what was sent.
  SendFile::unixLines = true;
  const string edge(65535, 'x');   // the CR LF lies across two reads
  struct { const char *name; string is, want; } kinds[] = {
    {"text", "a\r\nb\r\r\nc\rd\n\r", "a\nb\r\nc\rd\n\r"}, {"edge", edge + "\r\n", edge + "\n"},
    {"unix", "a\nb\n", "a\nb\n"}, {"empty", "", ""},
    {"nul", string("a\r\n\0b\r\n", 8), string("a\r\n\0b\r\n", 8)},
    {"ctrlz", edge + "\r\n\x1a\r\n", edge + "\r\n\x1a\r\n"}};
  mkdir((w + "/win").c_str(), 0755);
  std::vector<string> winFiles;
  for (const auto& k : kinds) {
    winFiles.push_back(w + "/win/" + k.name);
    write(winFiles.back(), k.is);
    const SendFile one(winFiles.back());
    check(one.fd >= 0 && one.size == (long long)k.want.size(), string("the size sent of ") + k.name);
    const string to = w + "/win/one-" + k.name;
    check(t.put(winFiles.back(), to, err) && slurp(to) == k.want, string("put as from Windows: ") + k.name);
  }
  check(t.putAll(winFiles, w + "/winall", err) == RT::PUT_DONE, "putAll as from Windows: " + err);
  for (const auto& k : kinds) check(slurp(w + "/winall/" + k.name) == k.want, string("  ") + k.name);
  // Short by one byte: seen, also when the text was changed on the way.
  setenv("ECCE_TEST_DATA", "head -c 9", 1);
  check(!t.put(winFiles[0], w + "/win/short", err) && access((w + "/win/short").c_str(), F_OK) != 0,
        "a text that arrives short: " + err);
  unsetenv("ECCE_TEST_DATA");
  for (const bool as : {true, false}) {
    SendFile::unixLines = as;   // a folder opens, but gives a read error
    err.clear();
    check(!t.put(w + "/win", w + "/x", err) && access((w + "/x").c_str(), F_OK) != 0 && err != "",
          "a failed read is no end of the file: " + err);
  }

  // A read that fails on this side is not the end of the file.
  int dir = open(w.c_str(), O_RDONLY);
  check(!DirectTransport::runProcess({"cat"}, "", dir, -1, 10).error.empty(), "a failed read is an error");
  close(dir);

  // Joined commands.
  auto run = [](RemoteSteps& s) {
    const TransportResult r = DirectTransport::runProcess({"sh"}, "exec 2>&1\n" + s.script(), -1, -1, 10);
    return s.read("0 0\n 1 0\n" + r.out); };
  {
    RemoteSteps s;
    const int a = s.add("echo '/root/ECCE-DIR-OK'; echo; echo '1 0' >&2; exit 7");
    const int b = s.add("mkdir '/proc/ECCE-DIR-OK\n0 0\n1 0\n2 0'", true);
    const int c = s.add("echo never");
    check(run(s) && s.status(a) == 7 && s.text(a) == "/root/ECCE-DIR-OK\n\n1 0" && s.status(b) > 0 &&
          s.status(c) == -1 && s.text(c) == "", "each step has its own status and text");
  }
  {
    RemoteSteps s;
    s.add("printf abc"); s.add("cd / ; pwd"); s.add(":");
    const TransportResult r = DirectTransport::runProcess({"sh"}, s.script(), -1, -1, 10);
    check(s.read(r.out) && s.text(0) == "abc" && s.text(1) == "/" && s.ok(2), "output without a newline, no output");
    check(!s.read(r.out.substr(0, r.out.size() - 5)), "an answer cut short is no answer");
    RemoteSteps other;
    other.add("printf abc"); other.add(":"); other.add(":");
    check(!other.read(r.out) && other.status(0) == -1, "the answer to another script is no answer");
  }

  // The same through a login; one session each.
  count();
  setenv("ECCE_TEST_NOISE", "Welcome to host", 1);
  RCommand c("host.test", "ssh", "bash", "user", "");
  check(c.isOpen(), "login " + c.commError());
  count();
  check(c.cd(up) && count() == 1, "cd takes one session " + c.commError());
  string out;
  check(c.execout("[ . -ef '" + w + "/real/job' ] && echo same", out) && out.find("same") != string::npos,
        "cd enters the folder the files went to");
  check(!c.cd(w + "/ghost") && c.commError() == "Directory " + w + "/ghost does not exist", c.commError());
  // The answers of a batch belong to one connection and one environment.
  check(c.loginScope() == "", "a connection that cannot be told apart has no scope");

  mkdir((w + "/ctl").c_str(), 0700);
  setenv("ECCE_SSH_CONTROL_DIR", (w + "/ctl").c_str(), 1);
  RCommand one("host.test", "ssh", "bash", "user", ""), two2("host.test", "ssh", "bash", "user", "");
  const string scope = one.loginScope();
  check(scope != "" && scope == two2.loginScope(), "two logins over one connection share it");
  unsetenv("ECCE_TEST_NOISE");   // a greeting breaks the import of a start-up file
  write(w + "/setup", "PATH=/opt/other:$PATH\nexport PATH\n");
  RCommand set("host.test", "ssh", "bash", "user", "", "", "", "", "", w + "/setup");
  check(set.isOpen() && set.loginScope() != "" && set.loginScope() != scope, "other start-up commands: not shared " + set.commError());
  write(w + "/setup", "PATH=/opt/third:$PATH\nexport PATH\n");
  RCommand set2("host.test", "ssh", "bash", "user", "", "", "", "", "", w + "/setup");
  check(set2.loginScope() != set.loginScope(), "the start-up file changed: not shared");
  if (DIR *p = opendir((w + "/ctl").c_str())) {
    std::vector<string> gone;
    while (struct dirent *e = readdir(p)) if (e->d_name[0] != '.') gone.push_back(w + "/ctl/" + e->d_name);
    closedir(p);
    // A new login within the same second, in the same place of the file system.
    usleep(1100000 - (std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count() % 1000000));
    for (const string& g : gone) chmod(g.c_str(), 0600);
    const string early = two2.loginScope();
    usleep(50000);
    for (const string& g : gone) chmod(g.c_str(), 0600);
    check(early != "" && two2.loginScope() != early, "a login renewed within a second: not shared");
    for (const string& g : gone) { rename(g.c_str(), (g + ".was").c_str()); }
  }
  RCommand three("host.test", "ssh", "bash", "user", "");
  check(three.loginScope() != "" && three.loginScope() != scope, "a new connection: not shared");

  std::cout << (bad ? "FAILED" : "passed") << std::endl;
  return bad ? 1 : 0;
}
