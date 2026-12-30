#ifndef BONDORDERPANEL_H
#define BONDORDERPANEL_H

#include <memory>
#include <string>
#include "VizPropertyPanel.H"

class ewxGrid;
class wxCheckBox;
class wxStaticText;
struct BondOrderScene;

/**
 * The bond orders of a calculation as a table, and on the bonds in the
 * viewer when the box is ticked (#576).
 */
class BondOrderPanel : public VizPropertyPanel
{
  DECLARE_DYNAMIC_CLASS(BondOrderPanel)
public:
  BondOrderPanel() = default;
  bool Create(IPropCalculation *calculation, wxWindow *parent,
              wxWindowID id=wxID_ANY, const wxPoint& pos=wxDefaultPosition,
              const wxSize& size=wxDefaultSize, long style=wxTAB_TRAVERSAL,
              const wxString& name="BondOrderPanel") override;
  //  Opening the panel draws nothing: the numbers come with the box only,
  //  and closing the panel takes them away.
  bool drawsInViewer() const override { return false; }
  void refresh() override;
  int openingHeight() const override { return 380; }
  //  What the last redraw wrote, for the test script.
  std::string drawnText() const;

protected:
  void initialize() override { refresh(); }
  void receiveFocus() override;
  void loseFocus() override;

private:
  void fillTable();
  void fitColumns();
  void draw();
  ewxGrid *p_grid = nullptr;
  wxCheckBox *p_show = nullptr;
  wxStaticText *p_note = nullptr;
  std::shared_ptr<BondOrderScene> p_scene;
};
#endif
