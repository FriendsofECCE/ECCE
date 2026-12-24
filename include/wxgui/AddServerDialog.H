#ifndef ADDSERVERDIALOG_H
#define ADDSERVERDIALOG_H

#include <memory>
#include <string>
#include "wx/wx.h"
#include "util/ServerList.H"

class ewxChoice;
class ewxButton;
class ewxStaticText;
class ewxTextCtrl;
class wxProcessEvent;

// Add Server... / Edit...: an SSH folder (name, host, user, folder) or an
// ECCE server (name, HTTPS address, username, optional TLS certificate). OK stores the
// entry in the user's ServerList (replacing oldName when editing), so
// Preferences and the Organizer share one dialog. A selected certificate is
// pinned to that HTTPS origin for this user.
class AddServerDialog : public wxDialog
{
public:
  // oldEntry NULL adds; otherwise the entry named oldEntry->name is edited.
  AddServerDialog(wxWindow* parent, const ServerEntry* oldEntry = NULL);
  ~AddServerDialog();

  // The entry as stored; valid after ShowModal() returned wxID_OK.
  const ServerEntry& entry() const { return p_entry; }

  // Test hooks: fill the fields as typing does; press OK.
  void fillForTest(bool ssh, const std::string& name, const std::string& a,
                   const std::string& b, const std::string& c,
                   const std::string& username = "");
  void acceptForTest();
  void startupForTest(bool on) { p_startup->SetValue(on); }

private:
  void OnType(wxCommandEvent& event);
  void OnTest(wxCommandEvent& event);
  void OnTestDone(wxProcessEvent& event);
  void OnOk(wxCommandEvent& event);
  void OnChooseCertificate(wxCommandEvent& event);
  void testSsh();
  void showType();
  bool collect(ServerEntry& e) const;
  bool applyCertificate(const string& address, string& error) const;

  std::string p_old;
  ServerEntry p_entry;
  wxCheckBox* p_startup;
  ewxChoice* p_type;
  ewxTextCtrl* p_name;
  ewxTextCtrl* p_host;
  ewxTextCtrl* p_user;
  ewxTextCtrl* p_folder;
  ewxTextCtrl* p_port;
  ewxTextCtrl* p_address;
  ewxTextCtrl* p_eccUser;
  ewxTextCtrl* p_certificate;
  ewxButton* p_chooseCertificate;
  string p_certificatePath;
  wxWindow* p_certificateLabel;
  wxWindow* p_eccUserLabel;
  ewxButton* p_test;
  ewxStaticText* p_status;
  wxProcess* p_proc;
  //  The login's thread has only this; the dialog may close meanwhile.
  struct SshTest;
  std::shared_ptr<SshTest> p_sshTest;
  wxTimer p_sshTimer;
  void startSshTest(std::shared_ptr<SshTest> test, bool create);
  void sshTested();
  wxBoxSizer* p_top;
  wxWindow* p_sshRows[8];
  wxWindow* p_eccRows[4];
};

#endif
