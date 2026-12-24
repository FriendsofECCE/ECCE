#ifndef PLOTROOM_H
#define PLOTROOM_H

#include <vector>

class wxWindow;

/** Room for the plots of a property panel in the Builder's side column. */
namespace PlotRoom {

  /** Least height of a plot, in pixels; below about 200 it cannot be read. */
  const int LEAST = 220;

  /** The plots shown in <panel>, in the order of its windows. */
  std::vector<wxWindow*> plots(wxWindow *panel);

  /** Height of the part of <plot> that is seen without scrolling. */
  int seen(wxWindow *plot, wxWindow *panel);

}

#endif
