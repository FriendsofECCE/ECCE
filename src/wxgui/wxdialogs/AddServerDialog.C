#include "wx/wxprec.h"
#include "wx/wx.h"
#include "wx/process.h"
#include "wx/sstream.h"
#include "wx/gbsizer.h"
#include "wx/filedlg.h"

#include <fstream>
#include <sstream>
#include <atomic>
#include "comm/RCommand.H"
#include "util/BackgroundWork.H"
#include "util/Ecce.H"
#include "util/EcceURL.H"
#include "dsm/SftpEDSI.H"
#include "dsm/CTLSSocket.H"
#include "wxgui/ewxButton.H"
#include "wxgui/ewxChoice.H"
#include "wxgui/ewxExecute.H"
#include "wxgui/ewxStaticText.H"
#include "wxgui/ewxTextCtrl.H"
#include "wxgui/AddServerDialog.H"

namespace {
const int PAD = 5;
}


AddServerDialog::AddServerDialog(wxWindow* parent, const ServerEntry* old)
  : wxDialog(parent, wxID_ANY, old ? _("Edit Server") : _("Add Server"),
             wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE),
    p_proc(NULL)
{
  if (old) p_old = old->name;
  wxBoxSizer* top = new wxBoxSizer(wxVERTICAL);
  p_top = top;
  wxFlexGridSizer* grid = new wxFlexGridSizer(2, PAD, PAD);
  grid->AddGrowableCol(1);

  grid->Add(new ewxStaticText(this, wxID_ANY, _("Type:")), 0, wxALIGN_CENTER_VERTICAL);
  p_type = new ewxChoice(this, wxID_ANY);
  p_type->Append(_("SSH folder (SFTP)"));
  p_type->Append(_("ECCE server (https)"));
  grid->Add(p_type, 1, wxGROW);

  p_name = new ewxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(300, -1));
  p_host = new ewxTextCtrl(this, wxID_ANY);
  p_user = new ewxTextCtrl(this, wxID_ANY);
  p_folder = new ewxTextCtrl(this, wxID_ANY);
  p_port = new ewxTextCtrl(this, wxID_ANY, "22");
  p_address = new ewxTextCtrl(this, wxID_ANY);
  p_eccUser = new ewxTextCtrl(this, wxID_ANY);
  p_certificate = new ewxTextCtrl(this, wxID_ANY, wxEmptyString,
      wxDefaultPosition, wxDefaultSize, wxTE_READONLY);
  p_chooseCertificate = new ewxButton(this, wxID_ANY, _("Choose..."));
  p_host->SetHint(_("hpc.example.edu"));
  p_folder->SetHint(_("/home/me/ecce"));
  p_address->SetHint(_("https://ecce.example.edu:port"));
  p_eccUser->SetHint(_("Account name on this data server"));
  p_eccUser->SetToolTip(_("Saved with the server configuration; ECCE asks for the password when you connect."));
  p_certificate->SetHint(_("Optional; uses the system certificate store when blank"));
  p_address->SetToolTip(_("A port other than 443 goes in the address: https://host:8443"));
  p_port->SetToolTip(_("The port the SSH server listens on; 22 unless the site says otherwise."));

  grid->Add(new ewxStaticText(this, wxID_ANY, _("Name:")), 0, wxALIGN_CENTER_VERTICAL);
  grid->Add(p_name, 1, wxGROW);
  int n = 0, m = 0;
  struct { wxString t; ewxTextCtrl* f; } ssh[] = {
    { _("Host:"), p_host }, { _("Port:"), p_port }, { _("User:"), p_user },
    { _("Folder:"), p_folder } };
  for (int i = 0; i < 4; i++) {
    wxWindow* l = new ewxStaticText(this, wxID_ANY, ssh[i].t);
    grid->Add(l, 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(ssh[i].f, 1, wxGROW);
    p_sshRows[n++] = l;
    p_sshRows[n++] = ssh[i].f;
  }
  wxWindow* al = new ewxStaticText(this, wxID_ANY, _("Address:"));
  grid->Add(al, 0, wxALIGN_CENTER_VERTICAL);
  grid->Add(p_address, 1, wxGROW);
  p_eccRows[m++] = al;
  p_eccRows[m++] = p_address;
  p_eccUserLabel = new ewxStaticText(this, wxID_ANY, _("Username:"));
  grid->Add(p_eccUserLabel, 0, wxALIGN_CENTER_VERTICAL);
  grid->Add(p_eccUser, 1, wxGROW);
  p_eccRows[m++] = p_eccUserLabel;
  p_eccRows[m++] = p_eccUser;
  p_certificateLabel = new ewxStaticText(this, wxID_ANY, _("TLS certificate:"));
  wxBoxSizer* certRow = new wxBoxSizer(wxHORIZONTAL);
  certRow->Add(p_certificate, 1, wxGROW|wxRIGHT, PAD);
  certRow->Add(p_chooseCertificate, 0, wxALIGN_CENTER_VERTICAL);
  grid->Add(p_certificateLabel, 0, wxALIGN_CENTER_VERTICAL);
  grid->Add(certRow, 1, wxGROW);
  p_certificate->SetToolTip(_("Optional PEM certificate used to verify this HTTPS server."));
  p_chooseCertificate->SetToolTip(_("Choose a PEM certificate for this server."));
  top->Add(grid, 0, wxGROW|wxALL, PAD*2);

  p_startup = new wxCheckBox(this, wxID_ANY, _("Connect at start"));
  p_startup->SetValue(old ? old->connectAtStart : false);
  top->Add(p_startup, 0, wxLEFT|wxRIGHT|wxBOTTOM, PAD*2);

  p_test = new ewxButton(this, wxID_ANY, _("Test connection"));
  p_status = new ewxStaticText(this, wxID_ANY, wxEmptyString);
  wxBoxSizer* testRow = new wxBoxSizer(wxHORIZONTAL);
  testRow->Add(p_test, 0, wxALIGN_CENTER_VERTICAL|wxRIGHT, PAD);
  testRow->Add(p_status, 1, wxALIGN_CENTER_VERTICAL);
  top->Add(testRow, 0, wxGROW|wxLEFT|wxRIGHT|wxBOTTOM, PAD*2);

  wxStdDialogButtonSizer* buttons = new wxStdDialogButtonSizer();
  wxButton* ok = new ewxButton(this, wxID_OK, old ? _("Save") : _("Add"));
  buttons->AddButton(ok);
  buttons->AddButton(new ewxButton(this, wxID_CANCEL, _("Cancel")));
  buttons->Realize();
  ok->SetDefault();
  top->Add(buttons, 0, wxGROW|wxALL, PAD*2);
  SetSizer(top);

  int sel = 0;
  if (old) {
    sel = old->type == "ecce" ? 1 : 0;
    p_name->SetValue(wxString::FromUTF8(old->name.c_str()));
    if (sel == 1) {
      p_address->SetValue(wxString::FromUTF8(old->address.c_str()));
      p_eccUser->SetValue(wxString::FromUTF8(old->username.c_str()));
      EcceURL url(old->address);
      if (url.getProtocol() == "https") {
        ipc::CTLSClientSocket::port_type port = url.getPort() > 0
            ? (ipc::CTLSClientSocket::port_type)url.getPort()
            : (ipc::CTLSClientSocket::port_type)443;
        p_certificatePath = ipc::CTLSClientSocket::pinnedCertPath(url.getHost(), port);
        p_certificate->SetValue(wxString::FromUTF8(p_certificatePath.c_str()));
      }
    } else {
      std::string u, h, f;
      if (ServerList::parseSsh(old->address, u, h, f)) {
        p_user->SetValue(wxString::FromUTF8(u.c_str()));
        std::string bare;
        int port;
        if (!ServerList::splitHostPort(h, bare, port)) { bare = h; port = 22; }
        p_host->SetValue(wxString::FromUTF8(bare.c_str()));
        p_port->SetValue(wxString::Format("%d", port));
        p_folder->SetValue(wxString::FromUTF8(f.c_str()));
      }
    }
  }
  p_type->SetSelection(sel);
  showType();

  p_type->Bind(wxEVT_CHOICE, &AddServerDialog::OnType, this);
  p_chooseCertificate->Bind(wxEVT_BUTTON,
                            &AddServerDialog::OnChooseCertificate, this);
  p_test->Bind(wxEVT_BUTTON, &AddServerDialog::OnTest, this);
  Bind(wxEVT_END_PROCESS, &AddServerDialog::OnTestDone, this);
  p_sshTimer.Bind(wxEVT_TIMER, [this](wxTimerEvent&) { sshTested(); });
  ok->Bind(wxEVT_BUTTON, &AddServerDialog::OnOk, this);
}


AddServerDialog::~AddServerDialog()
{
}


void AddServerDialog::showType()
{
  bool ssh = p_type->GetSelection() == 0;
  for (int i = 0; i < 8; i++) p_sshRows[i]->Show(ssh);
  for (int i = 0; i < 4; i++) p_eccRows[i]->Show(!ssh);
  p_certificateLabel->Show(!ssh);
  p_certificate->Show(!ssh);
  p_chooseCertificate->Show(!ssh);
  p_test->Enable(true);
  p_test->SetToolTip(ssh ? _("Log in and check that the folder exists and can be written.")
                         : _("Check that the server answers and its certificate."));
  p_status->SetLabel(wxEmptyString);
  Layout();
  Fit();
}


void AddServerDialog::OnType(wxCommandEvent&)
{
  showType();
}


bool AddServerDialog::collect(ServerEntry& e) const
{
  e.connectAtStart = p_startup->GetValue();
  e.name = p_name->GetValue().Trim().Trim(false).ToStdString();
  if (p_type->GetSelection() == 0) {
    e.type = "ssh";
    wxString f = p_folder->GetValue().Trim().Trim(false);
    std::string host = p_host->GetValue().Trim().Trim(false).ToStdString();
    const std::string pt = p_port->GetValue().Trim().Trim(false).ToStdString();
    // A port that is not a number stays in the address, so check() names it.
    long port = 22;
    if (pt.empty() || (wxString(pt).ToLong(&port) && port >= 1 && port <= 65535))
      host = ServerList::hostPort(host, (int)port);
    else
      host += ":" + pt;
    e.address = ServerList::sshAddress(
        p_user->GetValue().Trim().Trim(false).ToStdString(), host, f.ToStdString());
  } else {
    e.type = "ecce";
    e.address = p_address->GetValue().Trim().Trim(false).ToStdString();
    e.username = p_eccUser->GetValue().Trim().Trim(false).ToStdString();
  }
  return true;
}


struct AddServerDialog::SshTest
{
  std::string address, user, host, folder, message;
  SftpEDSI::Probe probe = SftpEDSI::PROBE_NO_LOGIN;
  std::atomic<bool> done{false};    // set last
};


// The login runs on a thread so the dialog stays alive while a password or
// code is asked for; the answer is one sentence in the status line.
void AddServerDialog::testSsh()
{
  ServerEntry e;
  collect(e);
  std::string bad = ServerList::check(e), u, h, f;
  if (!bad.empty() || !ServerList::parseSsh(e.address, u, h, f)) {
    p_status->SetLabel(wxString::FromUTF8((bad.empty() ? "Fill in the host, user and folder first." : bad).c_str()));
    Layout();
    Fit();
    return;
  }
  auto test = std::make_shared<SshTest>();
  test->address = e.address;
  test->user = u;
  test->host = h;
  test->folder = f;
  startSshTest(test, false);
}


void AddServerDialog::startSshTest(std::shared_ptr<SshTest> test, bool create)
{
  p_test->Disable();
  p_status->SetLabel(_("Testing..."));
  test->done = false;
  p_sshTest = test;
  p_sshTimer.Start(100);
  //  The stored passwords are the window's thread's (#780).
  const std::function<void()> login = RCommand::offThread({"ssh"}, {test->host}, test->user,
      [t = test.get(), create]() {
        t->probe = SftpEDSI::probe(t->user, t->host, t->folder, create, t->message);
      });
  BackgroundWork::start([test, login]() {
    try { login(); }
    catch (...) {
      test->probe = SftpEDSI::PROBE_NO_LOGIN;
      test->message = "The folder could not be tested.";
    }
    test->done = true;
  });
}


void AddServerDialog::sshTested()
{
  if (!p_sshTest || !p_sshTest->done) return;
  const std::shared_ptr<SshTest> t = p_sshTest;
  p_sshTest.reset();
  p_sshTimer.Stop();
  RCommand::applyDeferredPassCache();
  p_test->Enable();
  ServerEntry now;
  collect(now);
  if (now.address != t->address) {     // the answer is not about what the form shows
    p_status->SetLabel(_("The address was changed during the test. Press Test again."));
  } else if (t->probe == SftpEDSI::PROBE_OK) {
    p_status->SetLabel(_("Connected: the folder exists and can be written."));
  } else {
    p_status->SetLabel(wxString::FromUTF8(t->message.c_str()));
    if (t->probe == SftpEDSI::PROBE_MISSING) {
      wxMessageDialog ask(this, wxString::FromUTF8(("Create the folder " + t->folder + " on " + t->host + "?").c_str()),
                          _("Create folder"), wxYES_NO | wxICON_QUESTION);
      if (ask.ShowModal() == wxID_YES) { startSshTest(t, true); return; }
    }
  }
  Layout();
  Fit();
}


void AddServerDialog::OnTest(wxCommandEvent&)
{
  if (p_type->GetSelection() == 0) { testSsh(); return; }
  if (p_proc) return;
  std::string a = p_address->GetValue().Trim().Trim(false).ToStdString();
  if (a.empty()) {
    p_status->SetLabel(_("Type the address of the server first."));
    return;
  }
  std::string certError;
  if (!applyCertificate(a, certError)) {
    p_status->SetLabel(wxString::FromUTF8(certError.c_str()));
    return;
  }
  const std::string home = Ecce::ecceHome();
  //  A program on every system (#1155), so no interpreter goes before it.
  const std::vector<std::string> argv =
      {home + "/bin/ecce-first-start", "--test-server", a};
  p_proc = new wxProcess(this);
  p_proc->Redirect();
  if (ewxExecute(argv, wxEXEC_ASYNC|wxEXEC_HIDE_CONSOLE, p_proc) == 0) {
    delete p_proc;
    p_proc = NULL;
    p_status->SetLabel(_("The connection test could not be started."));
    return;
  }
  p_test->Disable();
  p_status->SetLabel(_("Testing..."));
}


void AddServerDialog::OnTestDone(wxProcessEvent&)
{
  if (!p_proc) return;
  wxString out;
  wxInputStream* in = p_proc->GetInputStream();
  if (in) {
    wxStringOutputStream sos(&out);
    in->Read(sos);
  }
  delete p_proc;
  p_proc = NULL;
  p_test->Enable();
  p_status->SetLabel(out.Trim().IsEmpty() ? wxString(_("No answer.")) : out.Trim());
  Layout();
  Fit();
}


void AddServerDialog::OnOk(wxCommandEvent&)
{
  ServerEntry e;
  collect(e);
  std::string err = ServerList::check(e);
  if (!err.empty()) {
    p_status->SetLabel(wxString::FromUTF8(err.c_str()));
    Layout();
    Fit();
    return;
  }
  if (!applyCertificate(e.address, err)) {
    p_status->SetLabel(wxString::FromUTF8(err.c_str()));
    Layout();
    Fit();
    return;
  }
  err = ServerList::replace(p_old, e);
  if (!err.empty()) {
    p_status->SetLabel(wxString::FromUTF8(err.c_str()));
    Layout();
    Fit();
    return;
  }
  p_entry = e;
  EndModal(wxID_OK);
}


void AddServerDialog::OnChooseCertificate(wxCommandEvent&)
{
  wxFileDialog dlg(this, _("Select TLS certificate"), wxEmptyString,
      wxEmptyString, _("PEM certificates (*.pem)|*.pem|All files (*.*)|*.*"),
      wxFD_OPEN|wxFD_FILE_MUST_EXIST);
  if (dlg.ShowModal() != wxID_OK) return;
  p_certificatePath = dlg.GetPath().ToStdString();
  p_certificate->SetValue(dlg.GetPath());
  p_status->SetLabel(wxEmptyString);
}


bool AddServerDialog::applyCertificate(const string& address,
                                      string& error) const
{
  if (p_certificatePath.empty()) return true;
  EcceURL url(address);
  if (url.getProtocol() != "https") {
    error = "A TLS certificate can only be assigned to an HTTPS data server.";
    return false;
  }
  std::ifstream file(p_certificatePath.c_str(), std::ios::binary);
  std::ostringstream contents;
  if (file) contents << file.rdbuf();
  if (!file || contents.str().empty()) {
    error = "The certificate file could not be read or is empty.";
    return false;
  }
  ipc::CTLSClientSocket::port_type port = url.getPort() > 0
      ? (ipc::CTLSClientSocket::port_type)url.getPort()
      : (ipc::CTLSClientSocket::port_type)443;
  return ipc::CTLSClientSocket::storePinnedCertificate(
      url.getHost(), port, contents.str(), error);
}


void AddServerDialog::fillForTest(bool ssh, const std::string& name,
                                  const std::string& a, const std::string& b,
                                  const std::string& c,
                                  const std::string& username)
{
  p_type->SetSelection(ssh ? 0 : 1);
  showType();
  p_name->SetValue(wxString::FromUTF8(name.c_str()));
  if (ssh) {
    p_host->SetValue(wxString::FromUTF8(a.c_str()));
    p_user->SetValue(wxString::FromUTF8(b.c_str()));
    p_folder->SetValue(wxString::FromUTF8(c.c_str()));
  } else {
    p_address->SetValue(wxString::FromUTF8(a.c_str()));
    p_eccUser->SetValue(wxString::FromUTF8(username.c_str()));
  }
}


void AddServerDialog::acceptForTest()
{
  wxCommandEvent ev(wxEVT_BUTTON, wxID_OK);
  OnOk(ev);
}
