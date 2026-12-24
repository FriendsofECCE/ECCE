// Add Server, Test on a folder over ssh, without a network: the question to
// create the folder and the folder created are those that were tested, also
// when the fields are changed meanwhile.
#include <atomic>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#include "wx/wx.h"
#include "wx/modalhook.h"
#include "wx/process.h"
#include "wx/sstream.h"
#include "wx/gbsizer.h"
#include "wx/filedlg.h"
#include "dsm/SftpEDSI.H"
#include "util/BackgroundWork.H"

struct FakeSftp
{
  enum Probe { PROBE_OK, PROBE_NO_LOGIN, PROBE_MISSING, PROBE_NOT_WRITABLE };
  static std::vector<std::string> asked;
  static Probe probe(const std::string& user, const std::string& host, const std::string& folder,
                     bool create, std::string& message)
  {
    asked.push_back((create ? "create " : "look ") + user + "@" + host + folder);
    message = "missing";
    return create ? PROBE_OK : PROBE_MISSING;
  }
};
std::vector<std::string> FakeSftp::asked;

#define SftpEDSI FakeSftp
#define private public
#include "../../src/wxgui/wxdialogs/AddServerDialog.C"
#undef private

static AddServerDialog *form = 0;

//  Answers Yes; a changed form while the question is up stands for a slow user.
struct AnswerYes : public wxModalDialogHook
{
  int questions = 0;
  bool edit = false;
  int Enter(wxDialog *) override
  {
    questions++;
    if (edit) form->p_folder->SetValue("/later");
    return wxID_YES;
  }
};

struct App : public wxApp
{
  bool OnInit() override { return true; }
  int OnRun() override
  {
    int bad = 0;
    const auto check = [&bad](bool ok, const char *what) {
      printf("%s %s\n", ok ? "ok  " : "FAIL", what);
      if (!ok) {
        printf("     status: %s, probed:", (const char*)form->p_status->GetLabel().utf8_str());
        for (const std::string& a : FakeSftp::asked) printf(" [%s]", a.c_str());
        printf("\n");
      }
      bad += !ok;
    };
    const auto finish = []() {
      for (int i = 0; i < 100 && form->p_sshTest; i++) { form->sshTested(); wxMilliSleep(20); }
    };
    AnswerYes yes;
    yes.Register();
    form = new AddServerDialog(NULL);
    form->p_type->SetSelection(0);
    form->p_name->SetValue("Test");
    const auto fill = [](const char *host, const char *folder) {
      form->p_user->SetValue("me");
      form->p_host->SetValue(host);
      form->p_folder->SetValue(folder);
    };
    wxCommandEvent press;
    std::vector<std::string>& asked = FakeSftp::asked;

    fill("a", "/old");
    form->OnTest(press);
    finish();
    check(yes.questions == 1 && asked == std::vector<std::string>({"look me@a/old", "create me@a/old"}),
          "a missing folder is created after Yes");

    asked.clear();
    form->OnTest(press);
    fill("b", "/new");
    finish();
    check(yes.questions == 1 && asked == std::vector<std::string>({"look me@a/old"}),
          "fields changed during the test: nothing is asked or created");

    asked.clear();
    fill("a", "/old");
    yes.edit = true;
    form->OnTest(press);
    finish();
    check(asked == std::vector<std::string>({"look me@a/old", "create me@a/old"}),
          "Yes creates the folder of the question");
    fflush(stdout);
    _Exit(bad ? 1 : 0);
  }
};
wxIMPLEMENT_APP(App);
