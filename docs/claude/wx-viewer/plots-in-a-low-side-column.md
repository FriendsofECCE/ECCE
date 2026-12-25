---
type: rule
title: "A panel with a plot scrolls in a low side column; its canvas must carry PlotWindow"
area: wx-viewer
paths: ["src/apps/builder/PropertyPanel.C", "src/apps/builder/PlotRoom.C", "include/wxgui/PlotWindow.H", "src/apps/builder/BuilderPanels.C", "tests/apps/plot_panels_test.py"]
issues: [1225]
---
A Builder on a 1366 x 768 screen has about 480 px for the Properties list
and the open panel together, and a sizer squeezes a plot to nothing before it
clips a row of buttons. `PropertyPanel` is therefore a scrolled window, and
its `Layout()` turns scrolling on when it finds a shown `PlotWindow`:

- the first plot gets at least `PlotRoom::LEAST` px, the others `LOW`;
- if the first plot does not fit where it belongs, its sizer item is moved to
  the front of the vertical sizer (`PlotRoom::Order`) and the controls are
  scrolled to. It goes back when the pane is high enough. So a panel must not
  address its sizer's items by index after it was laid out;
- `Builder::sizeIndexPane()` first lowers the Properties list to 5 rows.

A new plot canvas only has to derive from `PlotWindow`. Keep what the plot
needs to about 85 px above it (one or two rows) and fold the rest with
`OptionsFold`; then nothing moves. A panel must not put its content in a
scrolled window of its own.

A window between the panel and its plot may have a height set
(`SetMinSize(wxSize(240, 160))`): that number, not the content, is then what
the panel's sizer sees, and the plot is squeezed below its floor inside it.
`PlotRoom::raiseFloors()` drops such a height. When a text beside the plot grows
later, call the panel's `Layout()`, not the `Layout()` of the window around the
plot: that one shares out the old height and the plot pays.

`wxScrolled` lays its content out at the virtual size, which without a scroll
rate is the content's best size: panels without a plot are laid out at the
client size by the same `Layout()`, or tables no longer shrink with the pane.
