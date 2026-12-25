#ifndef GROMACSPREPAREPACK_H
#define GROMACSPREPAREPACK_H

#include <memory>

#include "wxgui/GromacsPreparePanel.H"
#include "../details/DetailsPanel.h"

/** The dialog of the pack's source as it stands in the page. */
struct GromacsPreparePanel::PackPage : public details::Transport, public details::View
{
  details::Description desc;
  std::unique_ptr<details::Model> model;
  details::DetailsPanel *panel = 0;
  wxPanel *host = 0;
  GromacsPreparePanel *owner = 0;
  bool filling = true;

  ~PackPage() { if (host != 0) host->Destroy(); }   // before its model
  string values() const;

  void send(const std::string&) override { if (!filling) owner->packEdited(); }
  void itemUpdated(int i) override { panel->itemUpdated(i); }
  void status(const std::string& text, details::Severity s) override;
  void resetEnabled(bool) override {}
  void layoutChanged() override { panel->layoutChanged(); }
  void closeRequested() override {}
};

#endif
