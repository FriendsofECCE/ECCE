// The examples' stored calculations read the same from the installed archives
// (<set>/stored.zip) as from the source tree's folders (#569).
//   stored_files_test EXAMPLES ARCHIVES SCRATCH
#include <chrono>
#include <fstream>
#include <iostream>
#include <string>

#include "dsm/StoredFiles.H"
#include "util/Filesystem.H"
#include "zipWriter.H"

namespace fs = ecce::fs;
using std::string;

static int failures = 0;
static void check(bool ok, const string& what)
{
  if (!ok && ++failures <= 20) std::cout << "FAIL " << what << std::endl;
}

static size_t compared = 0;
static double seconds[2] = {0, 0};

static bool timedRead(int arm, const string& path, string& out)
{
  const auto t0 = std::chrono::steady_clock::now();
  const bool ok = StoredFiles::read(path, out);
  seconds[arm] += std::chrono::duration<double>(
      std::chrono::steady_clock::now() - t0).count();
  return ok;
}

static void same(const string& a, const string& b)
{
  string x, y;
  if (fs::exists(a + "/.ecce-meta"))
    check(timedRead(0, a + "/.ecce-meta", x) &&
              timedRead(1, b + "/.ecce-meta", y) && x == y, b + "/.ecce-meta");
  const auto names = StoredFiles::names(a);
  check(names == StoredFiles::names(b), "names in " + b);
  for (const string& n : names) {
    const string p = a + "/" + n, q = b + "/" + n;
    check(StoredFiles::isDir(p) == StoredFiles::isDir(q), "folder or file: " + q);
    if (StoredFiles::isDir(p)) { same(p, q); continue; }
    check(timedRead(0, p, x) && timedRead(1, q, y) && x == y, q);
    compared++;
  }
}

static void write(const fs::path& p, const string& text)
{
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary) << text;
}

// Archives made here: one bad name refuses the whole archive.
static void badNames(const string& scratch)
{
  const string in = "x/stored/c/";
  const std::vector<std::vector<string> > bad = {
    {in + "../../../../evil"}, {in + "..\\..\\evil"}, {"/etc/evil"},
    {"../evil"}, {in + "C:evil"}, {in + "a//b"}, {in + "./b"}, {""},
    {in + "...gz"}, {in + "..gz"}, {in + "a..gz"}, {in + "a .gz"},
    {in + "NUL"}, {in + "nul.txt"}, {in + "Aux.gz"}, {in + "com1.log"},
    {in + "LPT9/b"}, {in + "con .txt"}, {in + "a."}, {in + "a "},
    {in + "d./b"}, {in + "a\nb"}, {in + string(1, '\0') + "a"},
    {in + "a?b"}, {in + "\303\205"},
    {in + "Output", in + "output"}, {in + "foo", in + "FOO.gz"},
    {in + "foo", in + "foo.gz"}, {in + "Run/a", in + "run"},
    {in + "Run/a", in + "run/b"}, {in + "a", in + "a"},
    {in + "run.gz", in + "run/a"}, {in + "sub", in + "sub/"}};
  int n = 0;
  string text;
  for (const auto& names : bad) {
    check(!StoredFiles::badName(names).empty(), "refused: " + names.back());
    const string set = scratch + "/bad-names/" + std::to_string(n++);
    ZipWriter zip;
    zip.add(in + "good", "good");
    for (const string& name : names) zip.add(name, "evil");
    write(set + "/stored.zip", zip.bytes());
    check(!StoredFiles::read(set + "/" + in + "good", text) &&
              StoredFiles::names(set + "/x/stored/c").empty(),
          "nothing is given of " + names.back());
    check(!StoredFiles::refused(set + "/" + in + "good").empty(),
          "the reason for " + names.back());
  }
  const std::vector<string> good = {
    in + ".ecce-meta", in + "a.gz", in + "b", in + ".gz", in + "console.txt",
    in + "com10", in + "..a", in + "sub/", in + "sub/a", in + "sub/b.gz/c",
    in + "sub/b", in + "(1) x+y,z~", "y/stored/c/a"};
  const string why = StoredFiles::badName(good);
  check(why.empty(), "good names: " + why);
}

// What other zip programs write: compressed files and entries for folders.
static void otherZips(const string& scratch)
{
  const string set = scratch + "/other", in = "x/stored/c/";
  const string file = set + "/" + in;
  string text, big;
  for (int i = 0; i < 40000; i++) big += std::to_string(i * 7919 % 10007) + "\n";
  fs::remove_all(set);
  check(!StoredFiles::isDir(set + "/x/stored/c"), "no archive yet");
  ZipWriter zip;
  zip.add("x/", "");
  zip.add("x/stored/", "");
  zip.add(in, "");
  zip.add(in + "sub/", "", true);
  zip.add(in + "sub/big", big, true);
  zip.add(in + "empty", "", true);
  zip.add(in + "plain", "plain");
  write(set + "/stored.zip", zip.bytes());
  check(StoredFiles::names(set + "/x/stored/c") ==
            std::vector<string>({"empty", "plain", "sub"}),
        "an archive that came later is seen, without its folder entries");
  check(StoredFiles::isDir(file + "sub") && !StoredFiles::isDir(file + "plain"),
        "folders and files");
  check(StoredFiles::read(file + "sub/big", text) && text == big, "compressed");
  check(StoredFiles::read(file + "empty", text) && text.empty(), "compressed, empty");
  check(StoredFiles::read(file + "plain", text) && text == "plain", "not compressed");
#ifdef __linux__
  for (const auto& e : fs::directory_iterator("/proc/self/fd")) {
    std::error_code ec;
    const string to = fs::read_symlink(e.path(), ec).generic_string();
    check(to.find("stored.zip") == string::npos, "held open: " + to);
  }
#endif
  // More than the index says, or cut short
  string lies = zip.bytes();
  const size_t at = lies.rfind(in + "sub/big") - 46 + 24;
  lies[at] ^= 1;
  write(set + "/lies/stored.zip", lies);
  check(!StoredFiles::read(set + "/lies/" + in + "sub/big", text), "wrong size");
  zip.damage(in + "sub/big");
  write(set + "/hurt/stored.zip", zip.bytes());
  check(!StoredFiles::read(set + "/hurt/" + in + "sub/big", text), "damaged stream");
  check(StoredFiles::exists(set + "/hurt/" + in + "sub/big"), "but it is there");
  // Replaced and removed while the program runs
  ZipWriter next;
  next.add(in + "new", "new", true);
  write(set + "/stored.zip", next.bytes());
  check(StoredFiles::read(file + "new", text) && text == "new" &&
            !StoredFiles::exists(file + "plain"), "a replaced archive is read anew");
  fs::remove(set + "/stored.zip");
  check(!StoredFiles::isDir(set + "/x/stored/c"), "a removed one is gone");
}

int main(int argc, char **argv)
{
  if (argc != 4) return 2;
  fs::remove_all(string(argv[3]) + "/bad-names");
  badNames(argv[3]);
  otherZips(argv[3]);
  const string examples = argv[1], archives = argv[2], scratch = argv[3];
  size_t folders = 0;
  for (const auto& e : fs::recursive_directory_iterator(examples))
    if (e.is_directory() && e.path().filename() == "stored") {
      const string a = e.path().generic_string();
      same(a, archives + a.substr(examples.size()));
      folders++;
    }
  std::cout << folders << " examples, " << compared << " files; read from folders "
            << seconds[0] << " s, from archives " << seconds[1] << " s" << std::endl;
  check(folders > 200 && compared > 5000, "the example sets were found");

  // A folder left by an older version beside the archive is not read; an
  // example that is not in the archive is read from its folder.
  const string set = scratch + "/getting-started", water = set + "/ecceqm-water/stored";
  fs::remove_all(set);
  string zip, text;
  check(StoredFiles::read(archives + "/getting-started/stored.zip", zip), "archive");
  write(set + "/stored.zip", zip);
  write(water + "/stamp", "old");
  write(set + "/mine/stored/stamp", "mine");
  check(StoredFiles::read(water + "/stamp", text) && text != "old", "archive first");
  check(StoredFiles::read(set + "/mine/stored/stamp", text) && text == "mine", "own folder");
  check(!StoredFiles::read(water + "/none", text), "a missing file");
  check(!StoredFiles::isDir(water + "/none"), "a missing folder");

  // Damage: a changed byte is noticed, a cut archive gives nothing.
  const size_t at = zip.find("ecceqm-water/stored/stamp");
  string bad = zip;
  bad[at + 25] ^= 1;
  write(scratch + "/bad/stored.zip", bad);
  check(!StoredFiles::read(scratch + "/bad/ecceqm-water/stored/stamp", text), "changed byte");
  write(scratch + "/cut/stored.zip", zip.substr(0, zip.size() / 2));
  check(StoredFiles::names(scratch + "/cut/ecceqm-water/stored").empty(), "cut archive");

  std::cout << (failures ? "FAILED" : "ok") << std::endl;
  return failures ? 1 : 0;
}
