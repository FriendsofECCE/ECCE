// A details window must grow with its content: opens a .dlg file, makes one
// edit and checks where the last setting ends up.  Needs a display; run by
// tests/dialogs/grow_test.py.
//
//   details_grow_test frame|embedded <setting> <value> <last setting> \
//                     <file.dlg> <the 17 argv fields>
#include "DetailsPanel.h"

#include <wx/display.h>
#include <cstdio>
#include <cstdlib>

using namespace details;
using std::string;
using std::vector;

namespace {

struct NoTransport : public Transport {
  void send(const string&) override {}
};

int failed = 0;
void check(bool ok, const char *what)
{
  printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failed++;
}

void settle()
{
  for (int i = 0; i < 20; i++) { wxTheApp->Yield(true); wxMilliSleep(20); }
}

bool inside(const wxWindow *w, const wxWindow *view)
{
  wxRect r = w->GetScreenRect(), v(view->GetScreenPosition(), view->GetClientSize());
  return w->IsShownOnScreen() && r.height > 1 && v.Contains(r);
}

class GrowApp : public wxApp {
public:
  bool OnInit() override
  {
    CallAfter([this] { run(); fflush(stdout); _Exit(failed ? 1 : 0); });
    return true;
  }

private:
  void run()
  {
    vector<string> a;
    for (int i = 1; i < argc; i++) a.push_back(string(argv[i].ToUTF8()));
    Params par;
    long port;
    Description desc;
    string err;
    if (a.size() < 22 || !desc.load(a[4]) ||
        !makeParams(vector<string>(a.begin() + 5, a.end()), par, port)) {
      check(false, "arguments");
      return;
    }
    Model model(desc, par);
    NoTransport none;
    if (!model.build(err)) { check(false, err.c_str()); return; }
    bool embedded = a[0] == "embedded";
    wxFrame *f = DetailsPanel::newFrame();
    wxScrolledWindow *body = 0;
    DetailsPanel *p;
    if (embedded) {
      // As SetupArea holds it: a scrolled body that is not resized.
      body = new wxScrolledWindow(f);
      body->SetScrollRate(10, 10);
      body->SetSizer(new wxBoxSizer(wxVERTICAL));
      wxPanel *host = new wxPanel(body);
      p = new DetailsPanel(host, model, [] {}, [body] {
        body->SetVirtualSize(body->GetSizer()->CalcMin());
        body->Layout();
      });
      body->GetSizer()->Add(host, 1, wxEXPAND);
    } else p = new DetailsPanel(f, model);
    model.attach(&none, p);
    model.initialize();
    if (embedded) f->SetClientSize(body->GetSizer()->CalcMin());
    else p->fitFrame();
    f->Show();
    settle();

    int pick = model.find(a[1]);
    wxWindow *last = wxWindow::FindWindowByName(wxString::FromUTF8(a[3]), p);
    if (pick < 0 || !last) { check(false, "settings found"); return; }
    string old = model.items()[pick].value;
    auto choose = [&](const string& v) {
      model.userEdit(pick, v);
      p->itemUpdated(pick);
      settle();
    };
    wxSize before = f->GetClientSize();
    wxRect screen = wxDisplay(0u).GetClientArea();
    wxWindow *view = embedded ? static_cast<wxWindow*>(body) : p->GetParent();
    check(f->HasFlag(wxRESIZE_BORDER), "the window can be resized");
    choose(a[2]);
    wxSize grown = f->GetClientSize();
    if (embedded) {
      check(grown == before, "the host's window keeps its size");
      check(body->GetVirtualSize().y >= p->GetSizer()->CalcMin().y &&
            body->GetVirtualSize().y > body->GetClientSize().y,
            "the host can scroll to all of the content");
      body->Scroll(0, 10000);
      settle();
      wxRect r = last->GetScreenRect();
      check(r.GetBottom() <= p->GetScreenRect().GetBottom() && r.height > 1,
            "the last setting is not cut off");
      return;
    }
    check(grown.y > before.y, "the window grows");
    check(screen.Contains(f->GetScreenRect()), "the window is on the screen");
    if (p->GetSizer()->CalcMin().y > screen.height) {
      static_cast<wxScrolledWindow*>(view)->Scroll(0, 10000);
      settle();
      check(inside(last, view), "scrolled down, the last setting is inside");
      return;
    }
    check(inside(last, view), "the last setting is inside the window");
    choose(old);
    check(f->GetClientSize() == grown, "it does not shrink again");
    f->SetClientSize(grown.x + 40, grown.y + 60);
    settle();
    wxSize user = f->GetClientSize();
    choose(a[2]);
    check(f->GetClientSize() == user, "a larger window keeps the user's size");
  }
};

}  // namespace

wxIMPLEMENT_APP(GrowApp);
