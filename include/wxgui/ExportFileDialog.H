#ifndef EXPORTFILEDIALOG_H
#define EXPORTFILEDIALOG_H

#include <string>
#include <wx/filedlg.h>

/// "Save as" for every export of the Viewer and the Builder.  It opens in the
/// folder used for the last export, the first time in the user's documents
/// (or home), and proposes "<calculation>-<what>.<first type of the
/// wildcard>".  With an empty folder wx would take the working folder, which
/// is the program's own.
class ExportFileDialog : public wxFileDialog
{
  public:
    /// calculation: its name in the project, empty when there is none.
    ExportFileDialog(wxWindow *parent, const wxString& title,
                     const std::string& calculation, const wxString& what,
                     const wxString& wildcard);

    /// Remembers the folder on OK.  Test hook: with ECCE_EXPORT_DIALOG_ANSWER
    /// (a folder, or "cancel") nothing is shown and folder and name are logged.
    int ShowModal() override;
    wxString GetPath() const override;
    wxString GetDirectory() const override;

    static wxString startFolder();
    static wxString fileName(const std::string& calculation, const wxString& what,
                             const wxString& wildcard);

  private:
    wxString p_answer;
    wxString p_proposed;
};

#endif
