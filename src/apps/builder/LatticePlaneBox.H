// The lattice-plane tool of the Periodic Builder panel (#992): type h k l
// (negative too), Add, up to four planes at a time, drawn in the cell.
#ifndef LATTICEPLANEBOX_H
#define LATTICEPLANEBOX_H

#include <functional>
#include <string>
#include <wx/wx.h>

class SGContainer;
class wxListBox;
class wxSpinCtrl;

class LatticePlaneBox : public wxPanel
{
public:
  /// `scene` gives the current structure's scene graph, `changed` is called
  /// after every change (the Builder then sets the see-through mode).
  LatticePlaneBox(wxWindow *parent, std::function<SGContainer*()> scene,
                  std::function<void()> changed);
  /// Refill the list from the scene graph (structure or cell changed).
  void sync();
  /// Add a plane; the reason in `why` when it cannot be (empty when it can).
  bool add(int h, int k, int l, bool family, std::string& why);
  void removeAll();
  bool remove(int index);
  /// The panel opened or closed: show or hide the planes, keep the list.
  void setShown(bool on);

private:
  void note(const wxString& text);
  void onAdd(wxCommandEvent&);
  std::function<SGContainer*()> p_scene;
  std::function<void()> p_changed;
  wxSpinCtrl *p_h, *p_k, *p_l;
  wxCheckBox *p_family;
  wxListBox *p_list;
  wxTextCtrl *p_note;
};

#endif
