// File > Add Structure > From a Database... (#959): search the PDB or the COD
// and take one structure. The requests are made by ecce-fetch-structure.
#ifndef STRUCTUREFETCHDIALOG_H
#define STRUCTUREFETCHDIALOG_H

#include <functional>
#include <string>
#include <vector>
#include <wx/dialog.h>

class wxButton;
class wxChoice;
class wxListCtrl;
class wxProcess;
class wxProcessEvent;
class wxTextCtrl;

class StructureFetchDialog : public wxDialog
{
  public:
    /// Modeless; onOpen gets the path of each downloaded file.
    StructureFetchDialog(wxWindow *parent,
                         std::function<void(const std::string&)> onOpen);
    ~StructureFetchDialog();

    /// One command of the Builder script "fetchdlg"; false if unknown.
    bool scriptCommand(const std::vector<std::string>& w);
    /// "busy=0 rows=2 selected=1CRN assemblies=1 note=[...]" for the script.
    std::string state() const;

  private:
    struct Row { std::string id, note; int assemblies; };

    void sourceChanged();
    void selectionChanged();
    void search();
    void fetch();
    void stop();
    void run(std::vector<std::string> args);
    void finished(wxProcessEvent& event);
    void showResults(const std::string& json);
    void say(const std::string& text);
    void enable();
    bool pdb() const;
    int selected() const;

    std::function<void(const std::string&)> p_onOpen;
    wxChoice   *p_source, *p_kind, *p_part;
    wxTextCtrl *p_text, *p_note;
    wxButton   *p_search, *p_open;
    wxListCtrl *p_list;
    std::vector<Row> p_rows;
    bool        p_rowsArePdb = false;
    wxProcess  *p_process = nullptr;
    long        p_pid = 0;
    bool        p_fetching = false;
    std::string p_answer;       ///< file the running search writes
};

#endif
