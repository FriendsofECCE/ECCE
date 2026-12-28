#ifndef GROMACSRUNCONTROL_H
#define GROMACSRUNCONTROL_H

#include <memory>
#include <string>

#include "wx/panel.h"
#include "../details/DetailsPanel.h"

class MDEdBase;

/**
 * The run control a GROMACS Optimize, Equilibrate or Dynamics task shows in
 * place of the Optimize/Dynamics/Files tabs (#1483): gromacsruntype.dlg, the
 * dialog GROMACS shares with LAMMPS and ECCE-MD, drawn in the page.  It is a
 * view of the task model: md.gmxtask --runcontrol-values fills it, and a
 * changed setting goes back through md.gmxtask --apply, which converts the
 * dialog's fs and bar into the model's ps and Pa.
 */
class GromacsRunControl : public wxPanel, public details::Transport, public details::View
{
  public:
    GromacsRunControl(MDEdBase *owner, wxWindow *parent, bool optimize);
    ~GromacsRunControl();

    /** Show the model's values again (after a load, Reset or the topology's settings). */
    void refresh();
    void setEditable(bool on);
    /** name=value of every setting shown, one per line. */
    std::string values() const;
    /** Set one setting as the user would; empty when done, else why not. */
    std::string set(const std::string& name, const std::string& value);
    /** Why the last change did not reach the model; empty when it did. */
    const std::string& problem() const { return p_problem; }

    void send(const std::string&) override;
    void itemUpdated(int i) override { if (p_panel) p_panel->itemUpdated(i); }
    void status(const std::string& text, details::Severity s) override;
    void resetEnabled(bool) override {}
    void layoutChanged() override { if (p_panel) p_panel->layoutChanged(); }
    void closeRequested() override {}

  private:
    bool run(const std::vector<std::string>& args, std::string& out);
    void apply();

    MDEdBase *p_owner;
    details::Description p_desc;
    std::unique_ptr<details::Model> p_model;
    details::DetailsPanel *p_panel = 0;
    std::string p_shown;     // values() as last filled from the model
    std::string p_problem;
    bool p_filling = true;
};

#endif
