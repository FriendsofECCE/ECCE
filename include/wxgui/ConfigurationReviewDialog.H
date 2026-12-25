// What a configuration file brings, before anything of it is written.
#ifndef CONFIGURATIONREVIEWDIALOG_H
#define CONFIGURATIONREVIEWDIALOG_H

#include <string>
#include <vector>

#include "wx/dialog.h"

#include "tdat/ConfigurationReview.H"

class wxCheckBox;
class wxScrolledWindow;
class wxSizer;

class ConfigurationReviewDialog : public wxDialog
{
public:
  // ShowModal() gives wxID_YES for Merge, wxID_NO for Replace.
  ConfigurationReviewDialog(wxWindow* parent,
      const std::vector<ConfigurationReview::Item>& machines,
      const std::vector<ConfigurationReview::Item>& servers,
      const std::string& commands,
      const wxString& leftOut = wxEmptyString);

  // As given, with the user's ticks in `accepted`.
  std::vector<ConfigurationReview::Item> machines() const;
  std::vector<ConfigurationReview::Item> servers() const;

  // For the test: the tick of an item, or -1 when it has none.
  int tickForTest(const std::string& name, bool on);

private:
  typedef std::vector<ConfigurationReview::Item> Items;
  void addList(wxScrolledWindow* page, wxSizer* column, const wxString& title,
               const Items& items, std::vector<wxCheckBox*>& ticks, bool server);
  static Items answered(Items items, const std::vector<wxCheckBox*>& ticks);

  Items p_machines, p_servers;
  std::vector<wxCheckBox*> p_machineTicks, p_serverTicks;
};

#endif
