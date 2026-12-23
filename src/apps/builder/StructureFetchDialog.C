#include "StructureFetchDialog.H"

#include <cstdlib>
#include <cctype>

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/ffile.h>
#include <wx/filefn.h>
#include <wx/filename.h>
#include <wx/listctrl.h>
#include <wx/process.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/utils.h>

#include "util/Ecce.H"
#include "util/MiniJson.H"

namespace {

wxString utf8(const std::string& s) { return wxString::FromUTF8(s.c_str()); }

// The kinds of search, in the order of the choice; the PDB has the first two.
enum { BY_TEXT, BY_FORMULA, BY_ELEMENTS, BY_ONLY_ELEMENTS };

// What a process wrote; the pipe of an ended process gives no more than that.
std::string rest(wxInputStream *in)
{
  std::string text;
  while (in && in->CanRead()) {
    char buf[4096];
    in->Read(buf, sizeof buf);
    const size_t n = in->LastRead();
    if (!n) break;
    text.append(buf, n);
  }
  while (!text.empty() && isspace((unsigned char)text.back())) text.pop_back();
  return text;
}

}

StructureFetchDialog::StructureFetchDialog(
    wxWindow *parent, std::function<void(const std::string&)> onOpen)
  : wxDialog(parent, wxID_ANY, _("Add Structure from a Database"),
             wxDefaultPosition, wxDefaultSize,
             wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
    p_onOpen(onOpen)
{
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  wxFlexGridSizer *grid = new wxFlexGridSizer(2, 6, 8);
  grid->AddGrowableCol(1);

  p_source = new wxChoice(this, wxID_ANY);
  p_source->Append(_("Protein Data Bank (proteins, DNA, RNA)"));
  p_source->Append(_("Crystallography Open Database (crystals)"));
  p_source->SetSelection(0);
  grid->Add(new wxStaticText(this, wxID_ANY, _("Database:")), 0, wxALIGN_CENTER_VERTICAL);
  grid->Add(p_source, 1, wxEXPAND);

  p_kind = new wxChoice(this, wxID_ANY);
  grid->Add(new wxStaticText(this, wxID_ANY, _("Search by:")), 0, wxALIGN_CENTER_VERTICAL);
  grid->Add(p_kind, 1, wxEXPAND);

  p_text = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                          wxTE_PROCESS_ENTER);
  p_search = new wxButton(this, wxID_FIND, _("Search"));
  wxBoxSizer *line = new wxBoxSizer(wxHORIZONTAL);
  line->Add(p_text, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);
  line->Add(p_search, 0);
  grid->Add(new wxStaticText(this, wxID_ANY, _("Search for:")), 0, wxALIGN_CENTER_VERTICAL);
  grid->Add(line, 1, wxEXPAND);
  top->Add(grid, 0, wxEXPAND | wxALL, 10);

  p_list = new wxListCtrl(this, wxID_ANY, wxDefaultPosition, FromDIP(wxSize(720, 230)),
                          wxLC_REPORT | wxLC_SINGLE_SEL);
  // The list's own best size is the sum of its columns; it scrolls instead.
  p_list->SetMinSize(FromDIP(wxSize(400, 120)));
  top->Add(p_list, 1, wxEXPAND | wxLEFT | wxRIGHT, 10);

  p_note = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, FromDIP(wxSize(-1, 90)),
                          wxTE_MULTILINE | wxTE_READONLY);
  top->Add(p_note, 0, wxEXPAND | wxALL, 10);

  wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
  p_part = new wxChoice(this, wxID_ANY);
  row->Add(new wxStaticText(this, wxID_ANY, _("Take:")), 0,
           wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);
  row->Add(p_part, 0, wxALIGN_CENTER_VERTICAL);
  row->AddStretchSpacer();
  p_open = new wxButton(this, wxID_OPEN, _("Open"));
  row->Add(p_open, 0, wxRIGHT, 8);
  row->Add(new wxButton(this, wxID_CLOSE, _("Close")), 0);
  top->Add(row, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10);

  SetSizerAndFit(top);
  SetEscapeId(wxID_CLOSE);

  p_source->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { sourceChanged(); });
  p_text->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) { if (!p_process) search(); });
  p_search->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    if (p_process) stop(); else search();
  });
  p_open->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { fetch(); });
  p_list->Bind(wxEVT_LIST_ITEM_SELECTED, [this](wxListEvent&) { selectionChanged(); });
  p_list->Bind(wxEVT_LIST_ITEM_DESELECTED, [this](wxListEvent&) { enable(); });
  p_list->Bind(wxEVT_LIST_ITEM_ACTIVATED, [this](wxListEvent&) { fetch(); });
  Bind(wxEVT_END_PROCESS, &StructureFetchDialog::finished, this);
  // Hidden, not destroyed: the next structure is often in the same list.
  Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { Close(); }, wxID_CLOSE);
  Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent& ev) {
    if (p_process) stop();
    if (ev.CanVeto()) { ev.Veto(); Hide(); } else ev.Skip();
  });

  sourceChanged();
  say("Search sends the words you type to the chosen database, and nothing else about "
      "you. A search needs a network connection.");
}

StructureFetchDialog::~StructureFetchDialog()
{
  if (p_process) stop();
}

bool StructureFetchDialog::pdb() const { return p_source->GetSelection() == 0; }

int StructureFetchDialog::selected() const
{
  const long i = p_list->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
  return i >= 0 && i < (long)p_rows.size() ? (int)i : -1;
}

void StructureFetchDialog::say(const std::string& text)
{
  p_note->ChangeValue(utf8(text));
}

void StructureFetchDialog::enable()
{
  p_search->SetLabel(p_process ? _("Stop") : _("Search"));
  const bool one = !p_process && selected() >= 0;
  p_open->Enable(one);
  p_part->Enable(one && p_rowsArePdb);
}

void StructureFetchDialog::sourceChanged()
{
  const int kind = p_kind->GetSelection();
  p_kind->Clear();
  p_kind->Append(_("Name, words or identifier"));
  p_kind->Append(pdb() ? _("Formula of a ligand (C8H10N4O2)") : _("Formula (C10H10Fe)"));
  if (!pdb()) {
    p_kind->Append(_("Elements it contains (Na, Cl)"));
    p_kind->Append(_("Elements it contains, and no others (Na, Cl)"));
  }
  p_kind->SetSelection(kind >= 0 && kind < (int)p_kind->GetCount() ? kind : BY_TEXT);
  enable();
}

void StructureFetchDialog::selectionChanged()
{
  const int i = selected();
  if (i < 0) return;
  p_part->Clear();
  p_part->Append(p_rowsArePdb ? _("Asymmetric unit") : _("Whole entry"));
  for (int n = 1; n <= p_rows[i].assemblies; n++)
    p_part->Append(wxString::Format(_("Biological assembly %d"), n));
  p_part->SetSelection(0);
  if (!p_process) say(p_rows[i].note);
  enable();
  Layout();
}

void StructureFetchDialog::search()
{
  // A leading "-" would be read as an option.
  const std::string text(p_text->GetValue().Trim().Trim(false).utf8_str());
  if (text.empty() || text[0] == '-') {
    say("Type what to search for: a name, an identifier, a formula or elements.");
    return;
  }
  std::vector<std::string> args = { "search", pdb() ? "pdb" : "cod" };
  switch (p_kind->GetSelection()) {
    case BY_FORMULA: args.push_back("--formula"); break;
    case BY_ONLY_ELEMENTS: args.push_back("--only");  // fall through
    case BY_ELEMENTS: args.push_back("--elements"); break;
    default: break;
  }
  args.push_back(text);
  // A file, not the pipe: a long list would fill the pipe and stop the program.
  p_answer = std::string(wxFileName::CreateTempFileName("ecce-fetch").utf8_str());
  args.insert(args.end(), { "--json", "--limit", "50", "--out", p_answer });
  p_rowsArePdb = pdb();
  p_rows.clear();
  p_list->DeleteAllItems();
  p_fetching = false;
  say("Searching...");
  run(args);
}

void StructureFetchDialog::fetch()
{
  const int i = selected();
  if (i < 0 || p_process) return;
  const char *home = Ecce::realUserHome();
  const std::string folder = std::string(home ? home : ".") + "/.ECCE/structures";
  std::vector<std::string> args = { "get", p_rowsArePdb ? "pdb" : "cod", p_rows[i].id,
                                    "--json", "--dir", folder };
  if (p_part->GetSelection() > 0) {
    args.push_back("--assembly");
    args.push_back(std::to_string(p_part->GetSelection()));
  }
  p_fetching = true;
  say("Downloading " + p_rows[i].id + "...");
  run(args);
}

void StructureFetchDialog::run(std::vector<std::string> args)
{
  const std::string home = Ecce::ecceHome();
  std::vector<std::string> all;
#ifdef _WIN32
  const std::string own = home + "/python/python.exe";
  all.push_back(wxFileExists(utf8(own)) ? own : std::string("python.exe"));
#else
  all.push_back("python3");
#endif
  all.push_back(home + "/bin/ecce-fetch-structure");
  all.insert(all.end(), args.begin(), args.end());

  // As a list, so that no shell reads what the user typed.
  std::vector<wxString> text;
  for (const std::string& a : all) text.push_back(utf8(a));
  std::vector<const wchar_t*> argv;
  std::vector<std::wstring> wide;
  for (const wxString& t : text) wide.push_back(t.ToStdWstring());
  for (const std::wstring& t : wide) argv.push_back(t.c_str());
  argv.push_back(nullptr);

  p_process = new wxProcess(this);
  p_process->Redirect();
  p_pid = wxExecute(argv.data(), wxEXEC_ASYNC | wxEXEC_HIDE_CONSOLE, p_process);
  if (p_pid <= 0) {
    delete p_process;
    p_process = nullptr;
    say("The program ecce-fetch-structure could not be started. Is python3 installed?");
  } else {
    p_process->CloseOutput();
  }
  enable();
}

void StructureFetchDialog::stop()
{
  // Detached, it deletes itself when the program has ended.
  p_process->Detach();
  p_process = nullptr;
  wxProcess::Kill((int)p_pid, wxSIGKILL);
  if (!p_answer.empty()) wxRemoveFile(utf8(p_answer));
  p_answer.clear();
  if (!IsBeingDeleted()) {
    say("Stopped.");
    enable();
  }
}

void StructureFetchDialog::finished(wxProcessEvent& event)
{
  if (!p_process || event.GetPid() != p_pid) return;
  const std::string out = rest(p_process->GetInputStream());
  const std::string err = rest(p_process->GetErrorStream());
  delete p_process;
  p_process = nullptr;

  std::string list;
  if (!p_answer.empty()) {
    wxString text;
    wxFFile in(utf8(p_answer), "rb");
    if (in.IsOpened() && in.ReadAll(&text, wxConvUTF8)) list = text.utf8_str();
    in.Close();
    wxRemoveFile(utf8(p_answer));
    p_answer.clear();
  }
  enable();
  if (event.GetExitCode() != 0) {
    say(err.empty() ? "The search could not be done." : err);
    return;
  }
  if (!p_fetching) { showResults(list); return; }

  MiniJson made;
  std::string why;
  if (!MiniJson::parse(out, made, why) || !made.get("file").isString()) {
    say("The downloaded file could not be found.");
    return;
  }
  const std::string file = made.get("file").str();
  say("Opened " + made.get("id").str() + ". The file is kept as " + file +
      "\nCite: " + made.get("citation").str() + "\n" + made.get("licence").str());
  // The readers ask about chains and disorder in windows of their own.
  Hide();
  p_onOpen(file);
}

void StructureFetchDialog::showResults(const std::string& json)
{
  MiniJson answer;
  std::string why;
  if (!MiniJson::parse(json, answer, why)) {
    say("The list of results could not be read.");
    return;
  }
  p_list->ClearAll();
  p_list->AppendColumn(_("Entry"), wxLIST_FORMAT_LEFT, FromDIP(80));
  p_list->AppendColumn(_("Title"), wxLIST_FORMAT_LEFT, FromDIP(350));
  p_list->AppendColumn(p_rowsArePdb ? _("Method") : _("Formula"), wxLIST_FORMAT_LEFT, FromDIP(150));
  p_list->AppendColumn(p_rowsArePdb ? _("Resolution") : _("Space group"),
                       wxLIST_FORMAT_LEFT, FromDIP(90));
  p_list->AppendColumn(_("Year"), wxLIST_FORMAT_LEFT, FromDIP(50));

  for (const MiniJson& r : answer.get("results").items()) {
    Row row;
    row.id = r.get("id").str();
    row.assemblies = atoi(r.get("assemblies").str().c_str());
    row.note = r.get("title").str() + "\n" + r.get("citation").str();
    if (!r.get("coordinates").boolean())
      row.note = "This entry has no atomic coordinates.\n" + row.note;
    std::string last = r.get("space_group").str();
    if (p_rowsArePdb) {
      last = r.get("resolution").isNull() ? "" : r.get("resolution").str() + " Å";
    }
    const long i = p_list->InsertItem(p_list->GetItemCount(), utf8(row.id));
    p_list->SetItem(i, 1, utf8(r.get("title").str()));
    p_list->SetItem(i, 2, utf8(r.get(p_rowsArePdb ? "method" : "formula").str()));
    p_list->SetItem(i, 3, utf8(last));
    const std::string year = r.get("year").str();
    p_list->SetItem(i, 4, utf8(year == "0" ? "" : year));
    p_rows.push_back(row);
  }
  const int total = atoi(answer.get("total").str().c_str());
  const std::string shown = std::to_string(p_rows.size());
  say(total == (int)p_rows.size()
        ? shown + (total == 1 ? " entry." : " entries.") + " Select one and choose Open."
        : "The first " + shown + (total > 0 ? " of " + std::to_string(total) + " entries."
                                            : " entries; there are more.") +
          " Add words to the search to find fewer.");
  enable();
}

std::string StructureFetchDialog::state() const
{
  const int i = selected();
  std::string note(p_note->GetValue().utf8_str());
  for (char& c : note) if (c == '\n') c = ' ';
  return "busy=" + std::to_string(p_process ? 1 : 0) +
         " rows=" + std::to_string(p_rows.size()) +
         " selected=" + (i < 0 ? "-" : p_rows[i].id) +
         " assemblies=" + std::to_string(i < 0 ? 0 : p_rows[i].assemblies) +
         " note=[" + note + "]";
}

bool StructureFetchDialog::scriptCommand(const std::vector<std::string>& w)
{
  if (w.size() < 2) return false;
  std::string words;
  for (size_t i = 2; i < w.size(); i++) words += (i > 2 ? " " : "") + w[i];
  if (w[1] == "source") {
    p_source->SetSelection(words == "cod" ? 1 : 0);
    sourceChanged();
  } else if (w[1] == "by") {
    p_kind->SetSelection(words == "formula" ? BY_FORMULA :
                         pdb() ? BY_TEXT :
                         words == "elements" ? BY_ELEMENTS :
                         words == "only" ? BY_ONLY_ELEMENTS : BY_TEXT);
  } else if (w[1] == "search") {
    p_text->ChangeValue(utf8(words));
    if (!p_process) search();
  } else if (w[1] == "select") {
    for (size_t i = 0; i < p_rows.size(); i++)
      if (p_rows[i].id == words)
        p_list->SetItemState((long)i, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
  } else if (w[1] == "assembly") {
    const int n = atoi(words.c_str());
    if (n >= 0 && n < (int)p_part->GetCount()) p_part->SetSelection(n);
  } else if (w[1] == "get") {
    fetch();
  } else if (w[1] == "stop") {
    if (p_process) stop();
  } else if (w[1] == "close") {
    Close();
  } else {
    return w[1] == "state";
  }
  return true;
}
