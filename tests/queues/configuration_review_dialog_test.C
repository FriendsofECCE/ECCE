// The window before Load Configuration... writes anything: what needs a tick
// of its own, and that it fits a small screen.  Needs a display.  With
// FILE.png as argument it saves a picture.
#include <cstdio>
#include <string>

#include "wx/wx.h"
#include "wx/collpane.h"
#include "wxgui/ConfigurationReviewDialog.H"
#include "wxgui/WindowShot.H"

using namespace JsonConfigurationProfile;
using ConfigurationReview::Item;

static int failures = 0;

static void check(bool ok, const char* what)
{
  if (!ok) ++failures;
  printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
}

class App : public wxApp
{
public:
  bool OnInit() override { wxInitAllImageHandlers(); return true; }
  int OnRun() override
  {
    setvbuf(stdout, NULL, _IONBF, 0);
    Profile p;
    DataServer s;
    s.name = "Course server";
    s.url = "https://ecce.example.edu:8443";
    s.tlsCertificatePem = "-----BEGIN CERTIFICATE-----\nnew\n";
    p.dataServers.push_back(s);
    s.name = "Lab server";
    s.url = "https://lab.example.edu/";
    s.tlsCertificatePem = "";
    p.dataServers.push_back(s);
    ComputeResource r;
    r.name = "cluster";
    r.host = "login.example.org";
    r.settings.push_back({ "setup", "module load slurm\nexport A=1" });
    Code c;
    c.name = "NWChem";
    c.program = "/opt/nwchem/bin/nwchem";
    c.modules = { "nwchem/7.2" };
    r.codes.push_back(c);
    p.computeResources.push_back(r);

    std::vector<DataServer> now(2);
    now[0].name = "Course server";
    now[0].url = "https://old.example.edu:8443";
    now[1].name = "Lab server";
    now[1].url = "https://lab.example.edu";
    std::vector<Item> servers = ConfigurationReview::servers(p, now, { "", "" });
    check(servers[0].changed && !servers[0].accepted, "another address needs a tick");
    check(!servers[1].changed && servers[1].accepted, "the same address needs none");
    check(ConfigurationReview::servers(p, { }, { "other", "" })[0].newCertificate,
          "another certificate is noticed for a new name too");
    check(!ConfigurationReview::servers(p, { }, { "-----BEGIN CERTIFICATE-----\r\nnew", "" })[0].changed,
          "the same certificate is not");
    check(!ConfigurationReview::servers(p, { }, { "", "other" })[1].changed,
          "a file without a certificate changes none");

    const std::string commands = ConfigurationReview::commands(p);
    for (const char* line : { "module load slurm", "export A=1", "nwchem/7.2",
                              "/opt/nwchem/bin/nwchem" })
      check(commands.find(line) != std::string::npos, line);

    Item same, moved;
    same.name = "cluster";
    same.address = "login.example.org";
    moved.name = "cluster-gpu";
    moved.address = "gpu.example.net";
    moved.frontend = "gate.example.net";
    moved.oldAddress = "gpu.example.org";
    moved.changed = true;
    moved.accepted = false;
    ConfigurationReviewDialog d(NULL, { same, moved }, servers, commands);
    check(d.machines()[0].accepted && !d.machines()[1].accepted &&
          !d.servers()[0].accepted, "nothing that moves is taken without its tick");
    check(d.tickForTest("cluster", true) == -1, "what is new or the same has no tick");
    d.tickForTest("cluster-gpu", true);
    check(d.machines()[1].accepted && !d.servers()[0].accepted, "one tick is for one address");

    Profile left = p;
    ConfigurationReview::drop(left, { }, servers);
    check(left.dataServers.size() == 1 && left.dataServers[0].name == "Lab server" &&
          left.computeResources.size() == 1, "what was not accepted is taken out");
    d.tickForTest("cluster-gpu", false);
    if (argc > 1) {
      if (argc > 2)   // the picture with the commands unfolded
        for (wxWindow* w : d.GetChildren())
          for (wxWindow* inner : w->GetChildren())
            if (wxCollapsiblePane* fold = wxDynamicCast(inner, wxCollapsiblePane)) {
              fold->Expand();
              wxCollapsiblePaneEvent ev(fold, fold->GetId(), false);
              fold->GetEventHandler()->ProcessEvent(ev);
            }
      d.Show();
      for (int i = 0; i < 20; ++i) { wxYield(); wxMilliSleep(20); }
      check(ecceWindowShot(&d, argv[1]), "picture saved");
    }

    std::vector<Item> many;
    for (int i = 0; i < 20; ++i) {
      moved.name = "m" + std::to_string(i);
      many.push_back(moved);
    }
    ConfigurationReviewDialog tall(NULL, many, servers, commands,
                                   wxString('a', 200) + "\n- b c");
    check(tall.GetSize().y <= 740 && tall.GetSize().x <= 1366,
          "twenty machines fit a small screen");
    printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
  }
};

wxIMPLEMENT_APP(App);
