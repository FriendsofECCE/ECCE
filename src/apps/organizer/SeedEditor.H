#ifndef SEEDEDITOR_HH
#define SEEDEDITOR_HH
// Tools > Seed Editor (#953): tick what a course shows, save it as a local
// Z seed and read its id; Open shows what any seed does.  util/Seed.H.

#include <map>
#include <string>
#include <wx/dialog.h>

#include "util/Seed.H"

class wxCheckBox;
class wxStaticText;
class wxTextCtrl;

class SeedEditor : public wxDialog
{
  public:
    explicit SeedEditor(wxWindow* parent);
    // "name TEXT", "about TEXT", "tick KEY on|off", "items TEXT", "save",
    // "open ID", "state": the state after the command.
    std::string test(const std::string& line);

  private:
    Seed::Entry entry() const;
    void load(const Seed::Entry& e);
    void updatePreview();
    bool save(std::string& error);
    bool open(const std::string& id, std::string& error);
    void OnChange(wxCommandEvent& event);
    void OnSave(wxCommandEvent& event);
    void OnOpen(wxCommandEvent& event);

    wxTextCtrl* p_name;
    wxTextCtrl* p_about;
    wxTextCtrl* p_items;
    wxTextCtrl* p_preview;
    wxStaticText* p_id;
    std::map<std::string, wxCheckBox*> p_ticks;   // by group key
    std::string p_savedId;
};

#endif
