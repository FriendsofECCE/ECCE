#ifndef BASISPLOTWINDOW_H_
#define BASISPLOTWINDOW_H_

#include <functional>
#include <string>
#include <vector>

#include <wx/dialog.h>

#include "dsm/BasisRadial.H"

class wxCheckBox;
class wxChoice;
class wxComboBox;
class wxStaticText;
class XYPlotCanvas;

/**
 * The radial functions of one element in a basis set, and a second set beside
 * or over it.  Everything it shows comes from the `load` function, so it needs
 * no calculation and no code.
 */
class BasisPlotWindow : public wxDialog
{
public:
  typedef std::function<std::vector<basisradial::Shell>(const std::string& set,
                                                        const std::string& element)> Loader;

  BasisPlotWindow(wxWindow *parent, const std::vector<std::string>& sets, Loader load);

  void setElements(const std::vector<std::string>& elements);
  /** An empty `second` shows the one set. */
  void show(const std::string& element, const std::string& first, const std::string& second);
  /** "s", "p", ... or "" for all shells. */
  /// False, and all shells, if none of the plotted sets has that one.
  bool setShells(const std::string& letter);
  void setOverlaid(bool on);
  void setSquared(bool on);
  /** Read the sets again: the calculation's own may have changed. */
  void reload();
  /** The text under the plots, one line. */
  std::string text() const { return p_words; }
  bool hasShells() const { return !p_shells[0].empty(); }

private:
  Loader p_load;
  std::vector<basisradial::Shell> p_shells[2];
  wxComboBox *p_element, *p_set[2];
  wxChoice *p_kind, *p_function, *p_unit;
  wxCheckBox *p_primitives, *p_together;
  XYPlotCanvas *p_plot[2];
  wxStaticText *p_text;
  std::string p_words;

  std::string setName(int which) const;
  void draw();
  void wrap();
};

#endif
