/**
 * Which input files count as edited by hand (#1513): input_mark_test SOURCE BUILD.
 * The codes' own launch scripts are run, so a script and its <LaunchAdds>
 * cannot drift apart.
 */
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

#include "dsm/InputMark.H"

using std::string;
using namespace InputMark;

static int failures = 0;

static void check(State got, State want, const string& what)
{
  const bool ok = got == want;
  std::cout << (ok ? "ok    " : "FAIL  ") << what << "\n";
  if (!ok) failures++;
}

static string slurp(const string& path)
{
  std::ifstream is(path.c_str(), std::ios::binary);
  return string(std::istreambuf_iterator<char>(is), std::istreambuf_iterator<char>());
}

static void spill(const string& path, const string& text)
{
  std::ofstream(path.c_str(), std::ios::binary) << text;
}

static string launchAdds(const string& edml)
{
  const string text = slurp(edml), open = "<LaunchAdds>";
  const size_t a = text.find(open);
  if (a == string::npos) return "";
  return text.substr(a + open.size(), text.find("</LaunchAdds>", a) - a - open.size());
}

int main(int argc, char **argv)
{
  if (argc < 3) return 2;
  const string src = argv[1], work = argv[2];
  const string deck = "# B3LYP/6-31G* Opt\n\nwater\n\n0 1\nO 0 0 0\n\n";
  const string mark = raw(deck), both = full(deck);

  check(compare("", "", deck, ""), UNTOUCHED, "no mark: an import");
  // The name of a copy is in neither the file nor the marks.
  check(compare(mark, both, deck, ""), UNTOUCHED, "untouched or renamed copy");
  string crlf;
  for (char c : deck) { if (c == '\n') crlf += '\r'; crlf += c; }
  check(compare(mark, both, crlf, ""), UNTOUCHED, "other line ends");
  check(compare(mark, "", crlf, ""), UNTOUCHED, "other line ends, older version");
  check(compare(mark, both, deck + "\n", ""), UNTOUCHED, "one more empty line at the end");
  string edited = deck;
  edited.replace(edited.find("6-31G*"), 6, "3-21G*");
  check(compare(mark, both, edited, ""), EDITED, "edited");
  check(compare(mark, "", edited, ""), UNSURE, "edited, or an older version");
  check(compare(raw(edited), both, deck, ""), UNSURE, "an older version wrote the file last");

  const struct { const char *edml, *script, *text; } codes[] = {
    {"Gaussian-16", "gaussian-16", "%mem=1GB\n# HF/STO-3G\n\nt\n\n0 1\nH 0 0 0\n\n"},
    {"Gaussian-09", "gaussian-09", "%mem=1GB\n# HF/STO-3G\n\nt\n\n0 1\nH 0 0 0\n\n"},
    {"ORCA", "orca", "! HF def2-SVP\n* xyz 0 1\nH 0 0 0\n*\n"},
    {"NWChem", "nwchem", "title \"t\"\necce_print ecce.out\ntask scf\n"},
    {"MOPAC", "mopac", "PM7 CHARGE=0\nt\n\nH 0 0 0\n"},
  };
  const string input = work + "/input_mark.in", params = work + "/input_mark.params";
  for (const auto& c : codes) {
    const string name = c.edml, text = c.text;
    const string adds = launchAdds(src + "/data/client/cap/" + name + ".edml");
    spill(input, text);
    spill(params, "inputFile: " + input + "\nnumProcs: 4\nnumNodes: 1\n"
                  "runDir: /home/student/run\nscratchDir: /scratch/student\n");
    const string cmd = "python3 \"" + src + "/scripts/parsers/" + c.script +
                       ".launchpp\" -p \"" + params + "\"";
    const int rc = std::system(cmd.c_str());
    const string launched = slurp(input);
    if (rc != 0 || launched == text) {
      std::cout << "FAIL  " << name << ": the launch script changed nothing\n";
      failures++;
    }
    check(compare(raw(text), "", launched, adds), UNTOUCHED, name + " launched by an older version");
    check(compare(raw(text), "", launched + "x\n", adds), UNSURE, name + " launched, then edited");
    check(compare(raw(launched), full(launched), launched, adds), UNTOUCHED, name + " launched by this version");
  }
  std::remove(input.c_str());
  std::remove(params.c_str());
  std::cout << failures << " failures\n";
  return failures ? 1 : 0;
}
