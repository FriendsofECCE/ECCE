// wx-free tests of the Details engine: parser, expressions, ranges, number
// formatting, and each .dlg construct through the Model with a recording
// transport (tests/dialogs/grammar_test.dlg).
#include "DetailsModel.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

using namespace details;
using std::string;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { failures++; \
  fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); } } while (0)
#define CHECK_EQ(a, b) do { string x_ = (a), y_ = (b); if (x_ != y_) { \
  failures++; fprintf(stderr, "FAIL line %d: %s\n  got  [%s]\n  want [%s]\n", \
  __LINE__, #a, x_.c_str(), y_.c_str()); } } while (0)

struct Recorder : Transport, View {
  Strings lines, statuses;
  bool closed = false;
  void send(const string& d) override
  {
    for (const string& l : split(d, '\n'))
      if (!l.empty()) lines.push_back(l);
  }
  void itemUpdated(int) override {}
  void status(const string& t, Severity s) override
  {
    statuses.push_back(std::to_string(s) + ":" + t);
  }
  void resetEnabled(bool) override {}
  void layoutChanged() override {}
  void closeRequested() override { closed = true; }
};

static Params params(const string& category = "DFT", const string& runtype = "Energy")
{
  Params p;
  p.vars = {{"category", category}, {"theory", "HF"}, {"runtype", runtype},
            {"mult", "1"}, {"nfrozen", "3"}, {"nocc", "5"}};
  p.restoreFlag = "GUIValues";
  p.readOnly = "Writable";
  return p;
}

static Description load()
{
  Description d;
  if (!d.load("../dialogs/grammar_test.dlg")) {
    fprintf(stderr, "%s\n", d.error.c_str());
    exit(1);
  }
  return d;
}

static void expressions()
{
  Lists lists = {{"L", {"a", "b"}}};
  std::map<string, string> v = {{"x", "5"}, {"s", "DFT"}, {"e", ""}, {"T.y", "1"}};
  Lookup lk = [&v](const string& n, string& out) {
    if (!v.count(n)) return false;
    out = v[n];
    return true;
  };
  auto E = [&](const string& e) { return evalExpr(e, lk, lists); };
  CHECK(E(""));
  CHECK(E("s==DFT"));
  CHECK(!E("s!=DFT"));
  CHECK(E("x>4 && x<=5"));
  CHECK(E("x>10 || s==DFT"));
  CHECK(E("x == 5.0"));                     // numbers compare as numbers
  CHECK(E("!e"));
  CHECK(E("T.y"));
  CHECK(E("(x>10 || x<6) && s==DFT"));
  CHECK(!E("x>10 || x<6 && s==SCF"));       // && binds tighter than ||
  v["s"] = "a";
  CHECK(E("s in @L"));
  CHECK(!E("s not in @L"));
  v["s"] = "z";
  CHECK(!E("s in @L"));
  CHECK(E("s not in @L"));
  CHECK(E("x == $x"));                      // $ on the right is a variable
  string err;
  evalExpr("s in @NOPE", lk, lists, &err);
  CHECK(!err.empty());
  err.clear();
  evalExpr("x = 5", lk, lists, &err);
  CHECK(!err.empty());
  CHECK_EQ(substitute("[0..$x] $nope", lk), "[0..5] $nope");
}

static void numbers()
{
  CHECK_EQ(pyFloatStr(1.0), "1.0");
  CHECK_EQ(pyFloatStr(0.1), "0.1");
  CHECK_EQ(pyFloatStr(-2.5), "-2.5");
  CHECK_EQ(pyFloatStr(100.0), "100.0");
  CHECK_EQ(pyFloatStr(0.0001), "0.0001");
  CHECK_EQ(pyFloatStr(0.00001), "1e-05");
  CHECK_EQ(pyFloatStr(1e-6), "1e-06");
  CHECK_EQ(pyFloatStr(1e16), "1e+16");
  CHECK_EQ(pyFloatStr(1e15), "1000000000000000.0");
  CHECK_EQ(pyFloatStr(1.5e-7), "1.5e-07");
  CHECK_EQ(pyFloatStr(0.0), "0.0");

  bool hl, hh;
  double lo, hi;
  CHECK(rangeBounds("[0..5]", hl, lo, hh, hi) && hl && hh && lo == 0 && hi == 5);
  CHECK(rangeBounds("(0..)", hl, lo, hh, hi) && hl && !hh);
  CHECK(rangeBounds("", hl, lo, hh, hi) && !hl && !hh);
  CHECK(!rangeBounds("5", hl, lo, hh, hi));
  string m;
  CHECK(inRange("[0..5]", 5, m));
  CHECK(!inRange("[0..5]", 6, m)); CHECK_EQ(m, "less than or equal to 5.");
  CHECK(!inRange("(0..5]", 0, m)); CHECK_EQ(m, "greater than 0.");
  CHECK(!inRange("[1..5)", 5, m)); CHECK_EQ(m, "less than 5.");
  CHECK(!inRange("[1..5]", -1, m)); CHECK_EQ(m, "greater than or equal to 1.");
  CHECK(!inRange("[1.0..)", 0, m)); CHECK_EQ(m, "greater than or equal to 1.0.");
  CHECK(!inRange("(0..0.5]", 1, m)); CHECK_EQ(m, "less than or equal to 0.5.");
  CHECK(inRange("", 1e9, m));
}

static void parser()
{
  Description d;
  std::istringstream in("# c\nlist A = x | y z|w   # trailing\n"
                        "combo name=N choices=@A label=\"a b # not a comment\"\n");
  CHECK(d.parse(in));
  CHECK(d.lists["A"].size() == 3 && d.lists["A"][1] == "y z");
  CHECK(d.lines.size() == 1);
  CHECK_EQ(d.lines[0].get("label"), "a b # not a comment");
  std::istringstream bad("list = a|b\n");
  Description e;
  CHECK(!e.parse(bad));
}

// include: the fragment's lines stand in place, %NAME% filled, if blocks kept
// for the values given.
static void include()
{
  Description d;
  d.base = "../dialogs";
  std::istringstream in("dialog title=T\n"
                        "include file=grammar_fragment.dlgi P=X.Y STEPS=5 HEAT=1 CODE=lammps\n"
                        "include file=grammar_fragment.dlgi P=Z STEPS=7 HEAT=0 CODE=\n");
  CHECK(d.parse(in));
  CHECK(d.lists.count("FRAG") == 1);
  Strings got;
  for (const Line& L : d.lines) got.push_back(L.cmd + " " + L.get("name", L.get("label", L.get("title"))));
  const char *want[] = {"dialog T", "box Fragment", "int X.Y.Steps", "check X.Y.Heat",
                        "float X.Y.Strain", "box Fragment", "int Z.Steps",
                        "note No heating", "text Z.Plain"};
  CHECK(got.size() == 9);
  for (size_t i = 0; i < got.size() && i < 9; i++) CHECK_EQ(got[i], want[i]);
  CHECK_EQ(d.lines[2].get("default"), "5");
  CHECK_EQ(d.lines[4].get("unit"), "%");
  std::istringstream missing("include file=grammar_fragment.dlgi P=X HEAT=1\n");
  Description e;
  e.base = "../dialogs";
  CHECK(!e.parse(missing));
  CHECK(e.error.find("%STEPS%") != std::string::npos);
  std::istringstream open("if A\nbox label=x\n");
  Description f;
  CHECK(!f.parse(open));
  std::istringstream nofile("include file=no_such.dlgi\n");
  Description g;
  CHECK(!g.parse(nofile));
}

static void build()
{
  Description d = load();
  Params p = params();
  Model m(d, p);
  string err;
  CHECK(m.build(err));
  CHECK_EQ(m.items()[0].name, "T.Func");
  CHECK(m.items()[0].choices.size() == 4);                 // choices=@FUNCS
  CHECK_EQ(m.items()[0].def, "PBE");                       // default by name
  CHECK(m.find("T.Hidden") < 0);                           // box when= false
  CHECK_EQ(m.items()[m.find("T.Core")].soft, "[0..3]");    // $nfrozen
  CHECK_EQ(m.items()[m.find("T.Core")].hard, "[0..5]");    // $nocc
  CHECK_EQ(m.boxes()[0].label, "Functional for HF");
  Params pn = params();
  pn.vars["nocc"] = "-1";                                  // hard_if
  Model mn(d, pn);
  CHECK(mn.build(err));
  CHECK_EQ(mn.items()[mn.find("T.Core")].hard, "[0..0]");

  Model m2(d, params("DFT", "Opt"));
  CHECK(m2.build(err));
  CHECK_EQ(m2.items()[0].def, "B3LYP");                    // default_if, 1st
  Model m3(d, params("UHF"));
  CHECK(m3.build(err));
  CHECK_EQ(m3.items()[0].def, "SVWN");                     // default_if, 2nd
  Model m4(d, params("SCF"));                              // not in @OPENSHELL
  CHECK(m4.build(err));
  CHECK(m4.find("T.Func") < 0 && m4.find("T.Flag") < 0 && m4.find("T.Core") >= 0);
  Params p5 = params();
  p5.vars["mult"] = "0";                                   // mult >= 1 false
  Model m5(d, p5);
  CHECK(m5.build(err));
  CHECK(m5.find("T.Func") < 0);
}

static void live()
{
  Description d = load();
  Recorder r;
  Model m(d, params());
  string err;
  CHECK(m.build(err));
  m.attach(&r, &r);
  m.initialize();
  // every setting, then the dependency pass reports Core and Pair becoming
  // disabled (combo/number widgets report that, toggles do not), then done
  CHECK_EQ(r.lines[0], "T.Func|PBE||1|1|menu_input");     // export_if: default!=@0
  CHECK_EQ(r.lines[2], "T.Pair|0||1|1|toggle_input");
  CHECK_EQ(r.lines[3], "T.Core|0|orbitals|1|0|integer_input");
  CHECK_EQ(r.lines[4], "T.Conv|1.0|Hartree|1|0|float_input");
  CHECK_EQ(r.lines[r.lines.size() - 2], "T.Core|0|orbitals|0|0|integer_input");
  CHECK_EQ(r.lines.back(), "#INITIALIZED");
  CHECK(!m.items()[m.find("T.Pair")].enabled);
  CHECK(m.items()[m.find("T.Guess")].choices.size() == 1);  // "(none)" only

  r.lines.clear();
  m.userEdit(m.find("T.Flag"), "1");                       // enable_if
  // Core is enabled during the nested pass, so its line precedes Flag's
  CHECK(r.lines.size() == 2);
  CHECK_EQ(r.lines[0], "T.Core|0|orbitals|1|0|integer_input");
  CHECK_EQ(r.lines[1], "T.Flag|1||1|1|toggle_input");
  CHECK(m.items()[m.find("T.Pair")].enabled);

  r.lines.clear();
  m.userEdit(m.find("T.Core"), "9");                       // hard clamp
  CHECK_EQ(m.items()[m.find("T.Core")].value, "5");
  CHECK_EQ(r.lines.back(), "T.Core|5|orbitals|1|1|integer_input");
  bool warned = false, said = false;
  for (const string& s : r.statuses) {
    if (s.compare(0, 2, "1:") == 0) warned = true;        // soft [0..3]
    if (s.find("Frozen core above 3 of 5") != string::npos) said = true;
  }
  CHECK(warned && said);                                    // status text, $nocc
  // the non-silent force of Conv=2.5 sent its own line, before Core's
  CHECK_EQ(r.lines[0], "T.Conv|2.5|Hartree|1|1|float_input");
}

static void floats()
{
  Description d = load();
  Recorder r;
  Model m(d, params());
  string err;
  m.build(err);
  m.attach(&r, &r);
  m.initialize();
  r.lines.clear();
  r.statuses.clear();
  int c = m.find("T.Conv");
  m.userEdit(c, "20");                                     // hard [0..10]
  CHECK(r.lines.empty());
  CHECK_EQ(m.items()[c].value, "1.0");
  CHECK(r.statuses.size() == 1 && r.statuses[0].compare(0, 8, "2:Error:") == 0);
  m.userEdit(c, "abc");
  CHECK(r.lines.empty() && m.items()[c].value == "1.0");
  m.userEdit(c, "1.5");                                    // soft (0..1]: warns
  CHECK(r.statuses.back().compare(0, 10, "1:Warning:") == 0);
  CHECK_EQ(r.lines.size() ? r.lines[0] : "", "T.Conv|1.5|Hartree|1|1|float_input");
  r.lines.clear();
  m.userEdit(c, "1.50");                                   // reformatted, same
  CHECK_EQ(m.items()[c].value, "1.5");
  CHECK(r.lines.empty());
  int e = m.find("T.Exp");                                 // exp=1: power of ten
  r.lines.clear();
  m.userEdit(e, "3e-06");
  CHECK(r.lines.empty() && m.items()[e].value == "1e-08");
  CHECK(r.statuses.back().find("power of 10") != string::npos);
  m.userEdit(e, "1e-06");
  CHECK_EQ(r.lines.size() ? r.lines[0] : "", "T.Exp|1e-06||1|1|float_input");
}

static void silentForce()
{
  Description d = load();
  Recorder r;
  Model m(d, params());
  string err;
  m.build(err);
  m.attach(&r, &r);
  m.initialize();
  r.lines.clear();
  m.userEdit(m.find("T.Func"), "PBE0");
  CHECK_EQ(m.items()[m.find("T.Flag")].value, "1");        // forced ...
  bool flagSent = false;
  for (const string& l : r.lines)
    if (l.compare(0, 7, "T.Flag|") == 0) flagSent = true;
  CHECK(!flagSent);                                        // ... silently
  CHECK_EQ(r.lines.back(), "T.Func|PBE0||1|1|menu_input");
}

static void calcpick()
{
  string cand = "grammar_candidates.tmp";
  { std::ofstream f(cand); f << "opt1\tfile:///p/opt1\toptimised\nbad line\n"
                              << "in1\tfile:///p/in1\tinput\n"; }
  Description d = load();
  Params p = params();
  p.candidatesFile = cand;
  Recorder r;
  Model m(d, p);
  string err;
  m.build(err);
  m.attach(&r, &r);
  int g = m.find("T.Guess");
  const Item& it = m.items()[g];
  CHECK(it.choices.size() == 3);
  CHECK_EQ(it.choices[0], "(none)");
  CHECK_EQ(it.choices[1], "opt1 (optimised structure)");
  CHECK_EQ(it.urls[2], "file:///p/in1");
  m.initialize();
  r.lines.clear();
  m.userEdit(g, "file:///p/in1");
  CHECK_EQ(r.lines.back(), "T.Guess|file:///p/in1||1|1|menu_input");
  m.userEdit(g, "file:///nope");                           // unknown -> (none)
  CHECK_EQ(m.items()[g].value, "");
  remove(cand.c_str());
}

static void restore()
{
  string rf = "grammar_restore.tmp";
  { std::ofstream f(rf);
    f << "T.Func|PBE0||1|1|menu_input\n"
      << "T.Flag|1||0|1|toggle_input\n"          // stored disabled flag
      << "T.Conv|7.5|Bohr|1|1|float_input\n"     // stale unit
      << "T.Nothing|1||1|1|text_input\n"         // unknown key
      << "T.Text|xyz||1|1|text_input\n"
      << "END_GUIValues\n"; }
  Description d = load();
  Params p = params();
  p.restoreFile = rf;
  Recorder r;
  Model m(d, p);
  string err;
  m.build(err);
  m.attach(&r, &r);
  m.initialize();
  CHECK_EQ(m.items()[m.find("T.Func")].value, "PBE0");
  CHECK_EQ(m.items()[m.find("T.Conv")].value, "1.0");      // not applied
  CHECK_EQ(m.items()[m.find("T.Text")].value, "xyz");
  CHECK_EQ(r.lines.back(), "T.Conv|1.0|Hartree|1|0|float_input");  // re-sent
  CHECK_EQ(r.lines[r.lines.size() - 2], "#INITIALIZED");

  // the headless defaults pass: one batch, then #CLOSING
  Params q = params();
  q.restoreFlag = "NO_GUIValues";
  Recorder r2;
  Model m2(d, q);
  m2.build(err);
  m2.attach(&r2, &r2);
  m2.initialize();
  CHECK(r2.closed);
  CHECK_EQ(r2.lines.back(), "#CLOSING");
  CHECK_EQ(r2.lines[r2.lines.size() - 2], "#INITIALIZED");

  // reset reports every setting and restores the defaults
  r.lines.clear();
  m.reset();
  CHECK_EQ(m.items()[m.find("T.Func")].value, "PBE");
  CHECK(r.lines.size() >= 6);
  remove(rf.c_str());
}

static void inventory()
{
  Description d = load();
  Model m(d, params());
  string err;
  m.build(err);
  string j = m.inventoryJson();
  CHECK(j.find("\"name\": \"T.Core\"") != string::npos);
  CHECK(j.find("\"hardRange\": \"[0..5]\"") != string::npos);
  CHECK(j.find("\"choices\": [\"SVWN\", \"PBE\", \"B3LYP\", \"PBE0\"]") != string::npos);
  CHECK(j.find("\"enabled\": false") != string::npos);   // Core, before Flag
}

// ligandpick + filenote read side files next to the restore file (#1277).
static void sideFiles()
{
  const char *dlg =
      "box label=L\n"
      "ligandpick name=Pick label=\"Ligand:\" target=T.Lig file=molecules other=\"Other\"\n"
      "text name=T.Lig default=\"\" export=1\n"
      "filenote name=Note file=note show_if=\"!T.Lig\"\n"
      "filenote name=Grid file=hints key=kpoints\n"
      "filenote name=None file=hints key=k\n";
  Description d;
  std::istringstream in(dlg);
  CHECK(d.parse(in));
  string rf = "grammar_side.tmp";
  { std::ofstream f(rf); f << "END_GUIValues\n"; }
  { std::ofstream f(rf + ".molecules");
    f << "LIG 101 (6 atoms)\t10-15\nbad line\nNA 301 (1 atom)\t27\n"; }
  { std::ofstream f(rf + ".hints");
    f << "cutoff\t44 Ry\nkpoints\t5 x 5 x 1\n"; }
  { std::ofstream f(rf + ".note"); f << "Automatic: residue LIG 101\n"; }
  Params p = params();
  p.restoreFile = rf;

  // values-only: the first candidate is in the batch, the pick never is
  Params q = p;
  q.restoreFlag = "NO_GUIValues";
  Recorder r0;
  Model m0(d, q);
  string err;
  CHECK(m0.build(err));
  m0.attach(&r0, &r0);
  m0.initialize();
  CHECK_EQ(r0.lines[0], "T.Lig|10-15||1|1|text_input");
  for (const string& l : r0.lines) CHECK(l.compare(0, 5, "Pick|") != 0);

  // shown dialog: the default is an edit after #INITIALIZED
  Recorder r;
  Model m(d, p);
  CHECK(m.build(err));
  m.attach(&r, &r);
  m.initialize();
  int pick = 0, lig = m.find("T.Lig"), note = 2;
  CHECK(m.find("Pick") < 0);                               // not a setting
  CHECK_EQ(r.lines[r.lines.size() - 2], "#INITIALIZED");
  CHECK_EQ(r.lines.back(), "T.Lig|10-15||1|1|text_input");
  CHECK(m.items()[pick].choices.size() == 3 && m.items()[pick].shown);
  CHECK_EQ(m.items()[pick].value, "LIG 101 (6 atoms)");
  CHECK_EQ(m.items()[note].label, "Automatic: residue LIG 101");
  CHECK(!m.items()[note].shown);                           // field not empty
  CHECK_EQ(m.items()[3].label, "5 x 5 x 1");
  CHECK_EQ(m.items()[4].label, "");                        // the whole key

  // the list follows a typed value; choosing a candidate edits the target
  m.userEdit(lig, "27");
  CHECK_EQ(m.items()[pick].value, "NA 301 (1 atom)");
  m.userEdit(lig, "1-3");
  CHECK_EQ(m.items()[pick].value, "Other");
  r.lines.clear();
  m.userEdit(pick, "LIG 101 (6 atoms)");
  CHECK_EQ(r.lines.size() ? r.lines[0] : "", "T.Lig|10-15||1|1|text_input");
  m.userEdit(lig, "");                                     // no second default
  CHECK_EQ(m.items()[lig].value, "");
  CHECK(m.items()[note].shown);

  // the poll picks up rewritten side files
  { std::ofstream f(rf + ".note"); f << "Automatic: residue NA 301\n"; }
  { std::ofstream f(rf + ".molecules"); f << "NA 301 (1 atom)\t27\n"; }
  m.pollSideFiles();
  CHECK_EQ(m.items()[note].label, "Automatic: residue NA 301");
  CHECK(m.items()[pick].choices.size() == 2);
  CHECK_EQ(m.items()[lig].value, "");
  remove((rf + ".molecules").c_str());
  m.pollSideFiles();
  CHECK(!m.items()[pick].shown);                           // no candidates

  // no side file at the start: list hidden, nothing defaulted
  remove((rf + ".note").c_str());
  remove((rf + ".hints").c_str());
  Recorder r2;
  Model m2(d, p);
  m2.build(err);
  m2.attach(&r2, &r2);
  m2.initialize();
  CHECK(!m2.items()[pick].shown);
  CHECK_EQ(m2.items()[m2.find("T.Lig")].value, "");
  CHECK_EQ(r2.lines.back(), "#INITIALIZED");
  remove(rf.c_str());
}

static void setEnv(const char *name, const char *value)
{
#ifdef _WIN32
  _putenv_s(name, value);
#else
  setenv(name, value, 1);
#endif
}

// envvar decides a default; the dialog's own default holds when it is unset.
static void environmentDefault()
{
  const char *text =
    "envvar name=site var=ECCE_GRAMMAR_TEST_SET\n"
    "envvar name=none var=ECCE_GRAMMAR_TEST_UNSET default=x\n"
    "box label=B\n"
    "combo name=E.A choices=\"PBE0|B3LYP\" default=PBE0 "
    "default_if=\"site==true => B3LYP\"\n"
    "combo name=E.B choices=\"PBE0|B3LYP\" default=PBE0 "
    "default_if=\"none==x => B3LYP\"\n";
  for (const char *v : {"true", "false"}) {
    setEnv("ECCE_GRAMMAR_TEST_SET", v);
    std::istringstream dlg(text);
    Description d;
    CHECK(d.parse(dlg));
    Model m(d, params("DFT", "Energy"));
    string err;
    CHECK(m.build(err));
    CHECK_EQ(err, "");
    CHECK_EQ(m.items()[m.find("E.A")].value,
             string(v) == "true" ? "B3LYP" : "PBE0");
    CHECK_EQ(m.items()[m.find("E.B")].value, "B3LYP");
  }
}

// LAMMPS on a system prepared for GROMACS (#1482): a new calculation takes the
// cutoffs of the .mdp; one stored before that choice keeps its own when opened.
static void lammpsCutoffs()
{
  const string S = "ES.Theory.LAMMPS.PreparedSystem", C = "ES.Theory.LAMMPS.PreparedCutoffs",
               OURS = "those given below", THEIRS = "as in the GROMACS run (.mdp)",
               system = S + "|/some/folder||1|1|text_input\n";
  const struct { string flag, stored, want; } cases[] = {
    {"NO_GUIValues", "", THEIRS}, {"GUIValues", S + "|||1|1|text_input\n", THEIRS}, {"GUIValues", system, OURS},
    {"GUIValues", system + C + "|" + THEIRS + "||1|1|menu_input\n", THEIRS},
    {"GUIValues", system + C + "|" + OURS + "||1|1|menu_input\n", OURS}};
  const string rf = "lammps_restore.tmp";
  for (const auto& c : cases) {
    Description d;
    std::ifstream in("../../scripts/codereg/lammpstheory.dlg");
    CHECK(d.parse(in));
    { std::ofstream f(rf); f << c.stored << "END_GUIValues\n"; }
    Params p = params("FF", "Molecular Dynamics");
    for (auto& v : p.vars) if (v.first == "theory") v.second = "Molecular";
    p.restoreFile = rf;
    p.restoreFlag = c.flag;
    string err;
    Recorder r;
    Model m(d, p);
    CHECK(m.build(err));
    CHECK(m.warnings().empty());
    m.attach(&r, &r);
    m.initialize();
    CHECK_EQ(m.items()[m.find(C)].value, c.want);
  }
  remove(rf.c_str());
}

// The real Quantum ESPRESSO and ECCE-PW dialogs (#349): a new calculation is on
// Automatic, choosing Automatic resets the numbers, and what was stored stays.
static void planeWave()
{
  const string K = "ES.Theory.PW.KPointScheme", N = "ES.Theory.PW.KPointsNk1",
               S = "ES.Theory.PW.KPointsSk2", C = "ES.Theory.PW.EcutWfc",
               R = "ES.Theory.PW.RecommendedCutoff";
  const string rf = "pw_restore.tmp", MP = "Monkhorst-Pack grid",
               AUTO = "Automatic (from the cell)";
  for (const string& name : {string("qetheory"), string("eccepwtheory")}) {
    const bool qe = name == "qetheory";
    Description d;
    std::ifstream in("../../scripts/codereg/" + name + ".dlg");
    CHECK(d.parse(in));
    string err;
    Params p = params("SE");
    p.restoreFile = rf;
    p.restoreFlag = "NO_GUIValues";
    { std::ofstream f(rf); f << "END_GUIValues\n"; }
    Recorder r;
    Model m(d, p);
    CHECK(m.build(err));
    CHECK(m.warnings().empty());
    m.attach(&r, &r);
    m.initialize();
    auto value = [](Model& x, const string& n) { return x.items()[x.find(n)].value; };
    CHECK_EQ(value(m, K), AUTO);
    CHECK(!m.items()[m.find(N)].enabled);
    if (qe) CHECK_EQ(value(m, R), "1");

    { std::ofstream f(rf);
      f << K << "|" << MP << "||1|1|menu_input\n" << N << "|7||1|1|integer_input\n"
        << S << "|1||1|1|integer_input\n" << C << "|60.0|Ry|1|1|float_input\nEND_GUIValues\n"; }
    p.restoreFlag = "GUIValues";
    Recorder r2;
    Model old(d, p);
    CHECK(old.build(err));
    old.attach(&r2, &r2);
    old.initialize();
    CHECK_EQ(value(old, K), MP);
    CHECK_EQ(value(old, N), "7");
    CHECK_EQ(value(old, C), "60.0");
    if (qe) {
      CHECK_EQ(value(old, R), "0");
      old.userEdit(old.find(R), "1");
      CHECK_EQ(value(old, C), "30.0");
      CHECK(!old.items()[old.find(C)].enabled);
    }
    if (qe) {
      // The quiet hints: there only while the settings are not the recommended.
      auto shown = [](Model& x, const string& n) {
        for (const Item& it : x.items()) if (it.name == n) return it.shown;
        return false;
      };
      auto hints = [&](const string& cutoff, const string& grid) {
        std::ofstream(rf + ".hints") << "cutoff\tRecommended: " << cutoff << " Ry\ncutoff-value\t"
          << cutoff << "\ncutoff-why\tw\nkpoints\tRecommended: " << grid
          << "\nkpoints-value\t" << grid << "\nkpoints-why\tw\n";
        old.pollSideFiles();
      };
      CHECK(!shown(old, "CutoffHint") && !shown(old, "KPointsHint"));   // no text yet
      hints("44", "7 5 5");
      CHECK(shown(old, "CutoffHint") && shown(old, "CutoffWhy"));       // 30.0
      CHECK(shown(old, "KPointsHint") && shown(old, "KPointsWhy"));     // 7 4 4
      old.userEdit(old.find("ES.Theory.PW.KPointsNk2"), "5");
      old.userEdit(old.find("ES.Theory.PW.KPointsNk3"), "5");
      CHECK(!shown(old, "KPointsHint") && !shown(old, "KPointsWhy"));
      CHECK(shown(old, "CutoffHint"));
      // Another cell: the hint changes, the numbers typed in stay.
      hints("30", "3 3 3");
      CHECK(!shown(old, "CutoffHint") && shown(old, "KPointsHint"));
      CHECK_EQ(value(old, N), "7");
      old.userEdit(old.find(K), "Gamma point only");
      CHECK(shown(old, "KPointsHint"));
      hints("30", "1 1 1");
      CHECK(!shown(old, "KPointsHint"));
      remove((rf + ".hints").c_str());
    }
    old.userEdit(old.find(K), AUTO);
    CHECK_EQ(value(old, N), "4");
    CHECK_EQ(value(old, S), "0");
  }
  remove(rf.c_str());
}

// restored, filecount with a live note, and onedit (#411, #1340).
static void crossKeysCountsAndClicks()
{
  string rf = "grammar_restore2.tmp", lib = "grammar_lib.tmp";
  { std::ofstream f(rf);
    f << "R.Solvent|ether||1|1|menu_input\n"     // another dialog's setting
      << "R.Solvent| methanol ||1|1|menu_input\n"
      << "C.OT|0||1|1|toggle_input\nEND_GUIValues\n"; }
  { std::ofstream f(lib);
    f << "# Na comment\nH SZV-A\n 1\nNa SZV-A\nH DZVP-A\n"; }
  std::istringstream dlg(
    "restored name=solvent key=R.Solvent default=water\n"
    "filecount name=nEl dir=. file=$C.File match=\"^\\s*[A-Z][a-z]?\\s+[A-Z]\"\n"
    "onedit name=C.OT set=C.Max value=100 when=\"!C.OT && C.Max==30\"\n"
    "onedit name=C.OT set=C.Max value=30 when=\"C.OT && C.Max==100\"\n"
    "box label=B\n"
    "force name=C.Solv value=$solvent when=\"runtype==Shell\" silent=1\n"
    "combo name=C.Solv choices=\"water|ether|methanol\" default=water\n"
    "text name=C.File default=grammar_lib.tmp\n"
    "note label=\"  $nEl elements\\nfound\" show_if=\"nEl>=0\"\n"
    "check name=C.OT default=1\n"
    "int name=C.Max default=30\n"
    "int name=C.Diag default=1 enable_if=\"!C.OT\"\n");
  Description d;
  CHECK(d.parse(dlg));
  Params p = params("DFT", "Shell");
  p.restoreFile = rf;
  Recorder r;
  Model m(d, p);
  string err;
  CHECK(m.build(err));
  CHECK_EQ(err, "");
  m.attach(&r, &r);
  m.initialize();
  auto V = [&](const char *n) { return m.items()[m.find(n)].value; };
  CHECK_EQ(V("C.Solv"), "methanol");
  CHECK_EQ(V("C.Max"), "30");              // a restore is not an edit
  for (const string& l : r.lines) CHECK(l.compare(0, 2, "R.") != 0);
  size_t note = 0;
  while (m.items()[note].kind != "note") note++;
  CHECK_EQ(m.items()[note].label, "  2 elements\nfound");
  CHECK(m.items()[note].shown);
  m.userEdit(m.find("C.File"), "no-such-file");
  CHECK(!m.items()[note].shown);
  m.reset();
  CHECK(m.items()[note].shown);
  r.lines.clear();
  m.userEdit(m.find("C.OT"), "0");
  CHECK_EQ(V("C.Max"), "100");
  CHECK(r.lines.size() == 3);              // C.Diag enabled, C.OT, C.Max
  CHECK_EQ(r.lines.back(), "C.Max|100||1|1|integer_input");
  m.userEdit(m.find("C.OT"), "1");
  CHECK_EQ(V("C.Max"), "30");
  m.userEdit(m.find("C.Max"), "45");
  m.userEdit(m.find("C.OT"), "0");
  CHECK_EQ(V("C.Max"), "45");              // the user's own number stays
  m.reset();
  CHECK_EQ(V("C.Max"), "30");
  remove(rf.c_str());
  remove(lib.c_str());

  p.restoreFlag = "NO_GUIValues";
  Model m2(d, p);
  m2.build(err);
  m2.inventoryJson();
  CHECK_EQ(m2.items()[m2.find("C.Solv")].value, "water");
}

// filecount over a directory, and choices that depend on it (#411).
static void namesInADirectory()
{
  const string dir = "grammar_dir.tmp";
  const char *names[] = {"Si.pbe.UPF", "si_oncv.upf", "be_pbe_paw.upf",
                         "Al.upf", "README", "notes.upf.txt"};
#ifdef _WIN32
  mkdir(dir.c_str());
#else
  mkdir(dir.c_str(), 0755);
#endif
  for (const char *n : names) std::ofstream(dir + "/" + n) << "x";
  std::istringstream dlg(
    "filecount name=nFile dir=$P.Dir match=\"^[a-z]+(?:[._-].*)?\\.upf$\"\n"
    "filecount name=nEl dir=$P.Dir match=\"^([a-z]+)(?:[._-].*)?\\.upf$\"\n"
    "filecount name=nPaw dir=grammar_dir.tmp match=paw\n"
    "filecount name=nUs dir=grammar_dir.tmp match=rrkjus\n"
    "box label=B\n"
    "text name=P.Dir default=grammar_dir.tmp\n"
    "combo name=P.Type choices=Any choices_if=\"nUs>0 => Prefer US;"
    " nPaw>0 => Prefer PAW\" default=Any\n"
    "note label=\"$nFile files, $nEl elements\" show_if=\"nFile>0\"\n"
    "note label=none show_if=\"!(nFile>0)\"\n");
  Description d;
  CHECK(d.parse(dlg));
  Recorder r;
  Model m(d, params("DFT", "Energy"));
  string err;
  CHECK(m.build(err));
  CHECK_EQ(err, "");
  m.attach(&r, &r);
  m.initialize();
  const Item& type = m.items()[m.find("P.Type")];
  CHECK(type.choices.size() == 2);
  CHECK_EQ(type.choices.back(), "Prefer PAW");
  CHECK_EQ(m.items()[2].label, "4 files, 3 elements");
  CHECK(m.items()[2].shown && !m.items()[3].shown);
  std::ofstream(dir + "/C.upf") << "x";       // seen at the next edit
  m.userEdit(m.find("P.Dir"), " grammar_dir.tmp/ ");
  CHECK_EQ(m.items()[2].label, "5 files, 4 elements");
  m.userEdit(m.find("P.Dir"), "no-such-dir");
  CHECK(!m.items()[2].shown && m.items()[3].shown);
  CHECK(type.choices.size() == 2);   // fixed when built
  for (const char *n : names) remove((dir + "/" + n).c_str());
  remove((dir + "/C.upf").c_str());
  rmdir(dir.c_str());
}

static void sums()
{
  std::istringstream in("dialog title=\"T\"\nlist ON = b\nbox label=\"B\"\n"
      "float name=A default=100.0\ncombo name=C choices=\"a|b\" default=a\n"
      "float name=B default=30.0 enable_if=\"C in @ON\"\n"
      "status sum=\"A B\" total=100 text=\"it is $sum %\"\n");
  Description d;
  CHECK(d.parse(in));
  Recorder r;
  Model m(d, params());
  string err;
  CHECK(m.build(err));
  m.attach(&r, &r);
  m.initialize();
  r.statuses.clear();
  m.userEdit(m.find("C"), "b");
  CHECK_EQ(r.statuses.back(), "1:it is 130 %");
  m.userEdit(m.find("A"), "70");                          // it fits: the message goes
  CHECK_EQ(r.statuses.back(), "0:");
  m.userEdit(m.find("C"), "a");                           // B no longer applies
  CHECK_EQ(r.statuses.back(), "1:it is 70 %");
}

int main()
{
  expressions();
  sums();
  numbers();
  parser();
  include();
  build();
  live();
  floats();
  silentForce();
  calcpick();
  restore();
  lammpsCutoffs();
  inventory();
  sideFiles();
  planeWave();
  crossKeysCountsAndClicks();
  environmentDefault();
  namesInADirectory();
  if (failures) { fprintf(stderr, "%d failure(s)\n", failures); return 1; }
  printf("details_unit: ok\n");
  return 0;
}
