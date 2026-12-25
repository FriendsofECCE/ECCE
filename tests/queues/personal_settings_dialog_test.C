// The window after Load Configuration...: what typing does in it, and that it
// fits a small screen.  Needs a display.  With FILE.png as argument it saves
// a picture.
#include <cstdio>
#include <string>

#include "wx/wx.h"
#include "wxgui/PersonalSettingsDialog.H"
#include "wxgui/WindowShot.H"

using PersonalSettings::Row;

static int failures = 0;

static void check(bool ok, const char* what)
{
  if (!ok) ++failures;
  printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
}

static Row machine(const char* name, const char* host, const char* pattern,
                   bool project)
{
  Row r;
  r.machine = name;
  r.host = host;
  r.pattern = pattern;
  r.asksProject = project;
  return r;
}

static bool shows(wxWindow* w, const wxString& words)
{
  if (w->GetLabel().Contains(words)) return true;
  for (wxWindow* child : w->GetChildren())
    if (shows(child, words)) return true;
  return false;
}

class App : public wxApp
{
public:
  bool OnInit() override { wxInitAllImageHandlers(); return true; }
  int OnRun() override
  {
    setvbuf(stdout, NULL, _IONBF, 0);
    const char* p = "/proj/PROJECT/USER/ecce";
    std::vector<Row> rows = {
      machine("cluster", "login.example.org", p, true),
      machine("cluster-gpu", "login.example.org", p, true),
      machine("workstation", "ws.example.org", "/scratch/USER", false) };
    PersonalSettingsDialog d(NULL, rows);
    d.Show();
    wxYield();
    check(shows(&d, "User name:") && shows(&d, "Project (account):") &&
          shows(&d, "Run directory:"), "the fields are named in words");
    check(shows(&d, "The file suggests /proj/PROJECT/USER/ecce"),
          "the pattern of the file is shown");
    check(shows(&d, "Register Machines") && shows(&d, "Later"),
          "it says that the answers can wait, and where they go");
    check(shows(&d, "The same answers for cluster-gpu, on the same host"),
          "one set of answers is offered for the host");

    check(d.typeForTest(0, "user", "anna"), "a user name can be typed");
    check(d.rows()[0].runDirectory.empty(), "no directory without the project");
    check(d.typeForTest(0, "project", "p7"), "a project can be typed");
    check(d.rows()[0].runDirectory == "/proj/p7/anna/ecce", "the pattern is filled in");
    check(d.rows()[1].username == "anna" && d.rows()[1].project == "p7" &&
          d.rows()[1].runDirectory == "/proj/p7/anna/ecce", "the other machine follows");
    check(!d.typeForTest(1, "user", "bo"), "and is greyed");
    check(d.rows()[2].username.empty(), "another host does not follow");
    check(!d.typeForTest(2, "project", "x"), "no project box where none is used");
    wxYield();
    if (argc > 1) check(ecceWindowShot(&d, argv[1]), "picture saved");

    check(d.typeForTest(0, "share", ""), "the tick can be taken away");
    check(d.typeForTest(1, "user", "bo") && d.rows()[1].username == "bo" &&
          d.rows()[0].username == "anna", "then each machine has its own");
    d.typeForTest(0, "dir", "/home/anna/x");
    d.typeForTest(0, "user", "eva");
    check(d.rows()[0].runDirectory == "/home/anna/x", "a typed directory stays");

    Row own = rows[1];
    own.username = "anna";
    own.runDirectory = "/work/anna";
    own.ownDirectory = true;
    PersonalSettingsDialog kept(NULL, { rows[0], own });
    check(kept.rows()[1].runDirectory == "/work/anna" && kept.rows()[1].username == "anna",
          "opening the window changes nothing that is stored");

    std::vector<Row> many;
    for (int i = 0; i < 12; ++i)
      many.push_back(machine(("m" + std::to_string(i)).c_str(),
                             ("h" + std::to_string(i)).c_str(), p, true));
    PersonalSettingsDialog tall(NULL, many);
    check(tall.GetSize().y <= 740 && tall.GetSize().x <= 1366,
          "twelve machines fit a small screen");
    printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
  }
};

wxIMPLEMENT_APP(App);
