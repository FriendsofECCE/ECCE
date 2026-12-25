#ifndef PERSONALSETTINGSDIALOG_H
#define PERSONALSETTINGSDIALOG_H

#include <string>
#include <vector>
#include "wx/wx.h"
#include "dsm/PersonalSettings.H"

class ewxStaticText;
class ewxTextCtrl;

// After Load Configuration...: user name, project and run directory of each
// machine in the file.  Everything may stay empty.
class PersonalSettingsDialog : public wxDialog
{
public:
  PersonalSettingsDialog(wxWindow* parent,
                         const std::vector<PersonalSettings::Row>& rows);

  const std::vector<PersonalSettings::Row>& rows() const { return p_rows; }

  // Types into a field ("user", "project", "dir") of a machine, or sets its
  // "share" tick ("1" or ""), as a person does.
  bool typeForTest(size_t row, const std::string& field,
                   const std::string& value);

private:
  struct Fields {
    ewxTextCtrl* user = nullptr;
    ewxTextCtrl* project = nullptr;
    ewxTextCtrl* directory = nullptr;
    wxCheckBox* share = nullptr;    // on the first machine of a host
  };

  void addMachine(wxWindow* page, wxSizer* column, size_t row);
  void typed(size_t row, bool directory);
  void refill();
  int leader(size_t row) const;     // the machine that answers for this one

  std::vector<PersonalSettings::Row> p_rows;
  std::vector<Fields> p_fields;
  bool p_filling = false;
};

#endif
