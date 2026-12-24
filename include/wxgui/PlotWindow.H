#ifndef PLOTWINDOW_H
#define PLOTWINDOW_H

/**
 * Marks a window that draws a plot or a diagram, so that layout code and
 * tests find the plots of any panel without knowing the panel (PlotRoom.H).
 */
class PlotWindow
{
  public:
    virtual ~PlotWindow() {}
};

#endif
