#ifndef PLOTROOM_H
#define PLOTROOM_H

#include <vector>

#include <wx/weakref.h>
#include <wx/window.h>

class wxSizerItem;

/** Room for the plots of a property panel in the Builder's side column. */
namespace PlotRoom {

  /** Least height of a panel's first plot, in pixels; below about 200 it cannot be read. */
  const int LEAST = 240;
  /** Least height of the plots after it. */
  const int LOW = 150;

  /** The plots shown in <panel>, in the order of its windows. */
  std::vector<wxWindow*> plots(wxWindow *panel);

  /** Height of the part of <plot> that is seen without scrolling. */
  int seen(wxWindow *plot, wxWindow *panel);

  /** Gives the plots at least LEAST (the first) and LOW, also where a window
   *  between them and <panel> has a smaller height set. */
  void raiseFloors(const std::vector<wxWindow*>& plots, wxWindow *panel);

  /**
   * The order of a panel's content.  In a pane too low to show the first
   * plot where it belongs, the plot comes first and the rest is scrolled to.
   */
  class Order
  {
    public:
      /**
       * Lays <panel> out for a pane of <client>; the panel scrolls, or a
       * scrolled window in it that holds the plot.  Returns the pane height
       * at which the plot is seen in its own place.
       */
      int arrange(wxWindow *panel, wxWindow *plot, const wxSize& client);
      /** The content in its own order again. */
      void restore();

    private:
      wxWeakRef<wxWindow> p_host;
      wxSizerItem *p_item = nullptr;   // the one moved to the front, from p_from
      std::size_t p_from = 0;
  };

}

#endif
