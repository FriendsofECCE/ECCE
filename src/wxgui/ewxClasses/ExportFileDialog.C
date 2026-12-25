#include "wxgui/ExportFileDialog.H"

#include <cstdio>
#include <cstdlib>

#include <wx/filename.h>
#include <wx/stdpaths.h>

#include "util/Ecce.H"
#include "util/Preferences.H"
#include "util/PreferenceLabels.H"

static const char *const FOLDER_KEY = "EXPORT_DIR";

wxString ExportFileDialog::startFolder()
{
  Preferences prefs(PrefLabels::GLOBALPREFFILE);
  std::string last;
  if (prefs.getString(FOLDER_KEY, last)) {
    const wxString folder = wxString::FromUTF8(last.c_str());
    if (!folder.empty() && wxFileName::IsDirWritable(folder)) return folder;
  }
  const wxString documents = wxStandardPaths::Get().GetDocumentsDir();
  if (!documents.empty() && wxFileName::IsDirWritable(documents)) return documents;
  return wxString::FromUTF8(Ecce::realUserHome());
}

wxString ExportFileDialog::fileName(const std::string& calculation, const wxString& what,
                                    const wxString& wildcard)
{
  wxString name = wxString::FromUTF8(calculation.c_str());
  if (!name.empty()) name += "-";
  name += what;
  //  The characters Windows refuses, everywhere: the file may be handed on.
  wxString safe;
  for (wxUniChar c : name)
    safe += (c < 32 || wxString("/\\:*?\"<>|").Find(c) != wxNOT_FOUND) ? wxUniChar('_') : c;
  const wxString type = wildcard.AfterFirst('|').BeforeFirst('|').BeforeFirst(';');
  if (type.StartsWith("*.") && type != "*.*") safe += type.Mid(1);
  return safe;
}

ExportFileDialog::ExportFileDialog(wxWindow *parent, const wxString& title,
                                   const std::string& calculation, const wxString& what,
                                   const wxString& wildcard)
  : wxFileDialog(parent, title, startFolder(), fileName(calculation, what, wildcard),
                 wildcard, wxFD_SAVE | wxFD_OVERWRITE_PROMPT),
    p_proposed(fileName(calculation, what, wildcard))
{
}

int ExportFileDialog::ShowModal()
{
  int result;
  const char *answer = getenv("ECCE_EXPORT_DIALOG_ANSWER");
  if (answer && *answer) {
    fprintf(stderr, "EXPORT dialog folder=%s name=%s\n",
            (const char*)startFolder().utf8_str(), (const char*)p_proposed.utf8_str());
    if (std::string(answer) == "cancel") return wxID_CANCEL;
    p_answer = wxString::FromUTF8(answer);
    result = wxID_OK;
  } else {
    result = wxFileDialog::ShowModal();
  }
  if (result == wxID_OK) {
    Preferences prefs(PrefLabels::GLOBALPREFFILE);
    prefs.setString(FOLDER_KEY, std::string(GetDirectory().utf8_str()));
    prefs.saveFile();
  }
  return result;
}

wxString ExportFileDialog::GetPath() const
{
  return p_answer.empty() ? wxFileDialog::GetPath()
                          : p_answer + wxFileName::GetPathSeparator() + p_proposed;
}

wxString ExportFileDialog::GetDirectory() const
{
  return p_answer.empty() ? wxFileName(wxFileDialog::GetPath()).GetPath() : p_answer;
}
