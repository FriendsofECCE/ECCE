// How wide a Details dialog wants to be: opens a .dlg file in each context
// given and prints the width of its content, one line per context.  Needs a
// display; run by tests/dialogs/width_test.py.
//
//   details_width_test <restore file> <file.dlg> <category> <theory> <runtype> ...
#include "DetailsPanel.h"

#include <cstdio>
#include <cstdlib>
#include <memory>

using namespace details;
using std::string;
using std::vector;

namespace {

struct NoTransport : public Transport {
  void send(const string&) override {}
};

class WidthApp : public wxApp {
public:
  bool OnInit() override
  {
    CallAfter([this] { int rc = run(); fflush(stdout); _Exit(rc); });
    return true;
  }

private:
  int run()
  {
    vector<string> a;
    for (int i = 1; i < argc; i++) a.push_back(string(argv[i].ToUTF8()));
    Description desc;
    if (a.size() < 5 || (a.size() - 2) % 3 || !desc.load(a[1])) {
      printf("FAIL arguments or %s: %s\n", a.size() > 1 ? a[1].c_str() : "",
             desc.error.c_str());
      return 2;
    }
    NoTransport none;
    int rc = 0;
    for (size_t c = 2; c + 2 < a.size(); c += 3) {
      Params par;
      long port;
      vector<string> fields = {a[0], "0", "GUIValues", "Writable", "DebugOff",
                               a[c], a[c + 1], a[c + 2], "width", "0", "C1",
                               "10", "1", "1", "5", "2", "3"};
      if (!makeParams(fields, par, port)) { printf("FAIL params\n"); return 2; }
      std::unique_ptr<Model> model(new Model(desc, par));
      string err;
      if (!model->build(err)) {
        printf("FAIL %s/%s/%s: %s\n", a[c].c_str(), a[c + 1].c_str(),
               a[c + 2].c_str(), err.c_str());
        rc = 1;
        continue;
      }
      wxFrame *f = DetailsPanel::newFrame();
      DetailsPanel *p = new DetailsPanel(f, *model);
      model->attach(&none, p);
      model->initialize();
      p->fitFrame();
      printf("%d %s/%s/%s\n", p->GetSizer()->GetMinSize().x, a[c].c_str(),
             a[c + 1].c_str(), a[c + 2].c_str());
      delete f;   // never shown; the model goes with it
    }
    return rc;
  }
};

}  // namespace

wxIMPLEMENT_APP(WidthApp);
