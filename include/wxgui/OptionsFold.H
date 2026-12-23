#ifndef OPTIONSFOLD_H
#define OPTIONSFOLD_H

#include <functional>
#include <string>

#include <wx/scrolwin.h>

class wxButton;

/**
 * The "Options" fold of a property panel: a button with an arrow and the
 * less-used controls it shows or hides.  Closed by default; the state is
 * kept in wxbuilder.ini under the given key.
 *
 *   auto *fold = new OptionsFold(panel, "/ScanPanel/OptionsOpen", "tooltip");
 *   row->Add(fold->button());
 *   ... controls with fold as parent, fold->SetSizer(...) ...
 *   panel->GetSizer()->Add(fold, 0, wxEXPAND);
 *   fold->start(plot);
 *
 * The controls exist while folded, so they keep their values and scripts
 * reach them.  The open fold takes at most half of the room it shares with
 * the plot and scrolls beyond that, so a low pane keeps its plot.
 */
class OptionsFold : public wxScrolledWindow
{
   public:
      /** <buttonStyle>: that of the buttons beside it; wxBU_EXACTFIT ones
          are lower than standard ones. */
      OptionsFold(wxWindow *panel, const char *key, const wxString& tip,
                  long buttonStyle = 0);

      wxButton *button() const { return p_button; }

      /** After the panel's sizer is filled: restores the saved state. */
      void start(wxWindow *plot);

      bool isOpen() const { return p_open; }
      /** Opens or closes as the button does, and remembers it. */
      void setOpen(bool open);

      /** Called with the width the controls may use, before they are measured. */
      void onWidth(const std::function<void(int)>& fn) { p_onWidth = fn; }

      /** Measures again; needed when controls inside are shown or hidden. */
      void refit();

      /** At the client width, whatever width the wrapped rows ask for. */
      virtual bool Layout() override;

      /** The fold in <root>, or 0. For scripts and tests. */
      static OptionsFold *find(wxWindow *root);
      /** "open=0|1 Label=value; ..." of every control inside. */
      wxString state() const;
      /** Lays the panel out at w x h; the controls shown and the ones cut off. */
      wxString layoutReport(int w, int h);

   private:
      void fit(int w, int h);
      int contentHeight(int width);

      wxWindow *p_panel;
      wxWindow *p_plot = nullptr;
      wxButton *p_button;
      wxString p_key;
      bool p_open = false;
      int p_content = 0;       // height of the controls at the fitted width
      std::function<void(int)> p_onWidth;
};

#endif
