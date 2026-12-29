/**
 * @file
 *
 * The surface every x-y plot in the Builder is drawn on (#930).
 *
 * Same axes, ticks, fonts, palette and hover readout as SpectrumCanvas
 * (the vibrational spectrum) so all plots look alike; it replaces the old
 * ewxPlotCtrl in the property panels.  Defined inline, like
 * SpectrumCanvas.H, so a test can paint it onto a bitmap.
 *
 * Interaction: a click on a point selects it and calls the point handler
 * (the Geometry Trace shows that frame); dragging a rectangle zooms, the
 * wheel zooms about the pointer (Shift+wheel: y axis only), right/middle drag pans, double click on
 * empty plot or Home fits everything.
 */

#ifndef XYPLOTCANVAS_H_
#define XYPLOTCANVAS_H_

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <vector>

#include <wx/dcbuffer.h>
#include <wx/dcclient.h>
#include <wx/dcmemory.h>
#include <wx/panel.h>
#include <wx/settings.h>
#include <wx/timer.h>

#include "tdat/VibSpectrum.H"
#include "wxgui/PlotStyle.H"
#include "wxgui/PlotWindow.H"

class XYPlotCanvas : public wxPanel, public PlotWindow
{
  public:

    /** LEVELS draws each point as a short horizontal bar (MO energies). */
    enum Style { LINE, LINE_MARKERS, MARKERS, LEVELS };

    /** Called with the curve and the zero-based point that was clicked. */
    typedef std::function<void(int curve, int index)> PointHandler;

    XYPlotCanvas(wxWindow *parent)
      //  Full repaint on resize: see SpectrumCanvas.
      : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                wxWANTS_CHARS | wxFULL_REPAINT_ON_RESIZE),
        p_palette(PlotPalette::system()), p_showKey(false), p_showXAxis(true),
        p_selCurve(-1), p_selIndex(-1), p_hoverCurve(-1), p_hoverIndex(-1),
        p_zoomed(false), p_xPad(0), p_pressed(false), p_dragging(false),
        p_panning(false), p_band(false), p_wheelTimer(this)
    {
      SetBackgroundStyle(wxBG_STYLE_PAINT);
      SetMinSize(wxSize(240, 160));
      Bind(wxEVT_PAINT, &XYPlotCanvas::onPaint, this);
      Bind(wxEVT_LEFT_DOWN, &XYPlotCanvas::onLeftDown, this);
      Bind(wxEVT_LEFT_UP, &XYPlotCanvas::onLeftUp, this);
      Bind(wxEVT_LEFT_DCLICK, &XYPlotCanvas::onDoubleClick, this);
      Bind(wxEVT_RIGHT_DOWN, &XYPlotCanvas::onPanDown, this);
      Bind(wxEVT_MIDDLE_DOWN, &XYPlotCanvas::onPanDown, this);
      Bind(wxEVT_RIGHT_UP, &XYPlotCanvas::onPanUp, this);
      Bind(wxEVT_MIDDLE_UP, &XYPlotCanvas::onPanUp, this);
      Bind(wxEVT_MOTION, &XYPlotCanvas::onMotion, this);
      Bind(wxEVT_MOUSEWHEEL, &XYPlotCanvas::onWheel, this);
      Bind(wxEVT_TIMER, &XYPlotCanvas::onWheelFrame, this, p_wheelTimer.GetId());
      Bind(wxEVT_KEY_DOWN, &XYPlotCanvas::onKey, this);
      Bind(wxEVT_LEAVE_WINDOW, &XYPlotCanvas::onLeave, this);
      Bind(wxEVT_MOUSE_CAPTURE_LOST, &XYPlotCanvas::onCaptureLost, this);
    }

    // ---- data -----------------------------------------------------------

    /** Add a curve; `series` picks its palette colour (default: its index). */
    int addCurve(const double *x, const double *y, size_t n,
                 const wxString& name = wxString(), int series = -1,
                 Style style = LINE_MARKERS)
    {
      Curve c;
      c.x.assign(x, x + n);
      c.y.assign(y, y + n);
      c.name = name;
      c.series = series >= 0 ? series : (int)p_curves.size();
      c.style = style;
      c.marker = 0;
      c.thin = false;
      c.labels.assign(n, wxString());
      p_curves.push_back(c);
      p_zoomed = false;
      Refresh();
      return (int)p_curves.size() - 1;
    }

    int addCurve(const std::vector<double>& x, const std::vector<double>& y,
                 const wxString& name = wxString(), int series = -1,
                 Style style = LINE_MARKERS)
    {
      const size_t n = std::min(x.size(), y.size());
      return addCurve(n ? &x[0] : 0, n ? &y[0] : 0, n, name, series, style);
    }

    /** Drop every curve (and the selection); axis titles stay. */
    void clearCurves()
    {
      p_curves.clear();
      p_selCurve = p_selIndex = p_hoverCurve = p_hoverIndex = -1;
      p_refCurve = p_refIndex = -1;
      p_zoomed = false;
      p_whole = false;
      Refresh();
    }

    /** Error bars: the absolute low and high y of each point (NaN = none). */
    void setCurveErrorBars(int curve, const std::vector<double>& lo,
                           const std::vector<double>& hi)
    {
      if (!curveOk(curve)) return;
      p_curves[curve].errLo = lo;
      p_curves[curve].errHi = hi;
      Refresh();
    }

    /** 0 circle, 1 square, 2 cross, 3 large cross (drawn around another marker). */
    void setCurveMarker(int curve, int marker)
    {
      if (curveOk(curve)) p_curves[curve].marker = marker;
      Refresh();
    }

    /** Line style of a curve: dashed, and its width in pixels. */
    void setCurveStyle(int curve, bool dash, int width)
    {
      if (!curveOk(curve)) return;
      p_curves[curve].dash = dash;
      p_curves[curve].width = std::max(1, width);
      Refresh();
    }
    /** A 1 px line, for a curve that accompanies the main one. */
    void setCurveThin(int curve, bool thin)
    {
      if (curveOk(curve)) p_curves[curve].thin = thin;
      Refresh();
    }

    /** Draw a curve in this colour rather than its palette series. */
    void setCurveColour(int curve, const wxColour& colour)
    {
      if (curveOk(curve)) p_curves[curve].colour = colour;
      Refresh();
    }

    /** Text shown in the hover readout for one point. */
    void setPointLabel(int curve, int index, const wxString& label)
    {
      if (pointOk(curve, index)) p_curves[curve].labels[index] = label;
    }

    /** Names for the hover readout in place of "Point", "x" and "y"; an
     *  empty name keeps the default, a unit is appended to its value. */
    void setReadout(const wxString& point, const wxString& xName,
                    const wxString& xUnit, const wxString& yName = wxString(),
                    const wxString& yUnit = wxString())
    {
      p_roPoint = point; p_roX = xName; p_roXUnit = xUnit;
      p_roY = yName; p_roYUnit = yUnit;
    }

    void setXAxisLabel(const wxString& s) { p_xLabel = s; Refresh(); }
    void setYAxisLabel(const wxString& s) { p_yLabel = s; Refresh(); }
    /** Two plots side by side on one y axis: this one starts and ends where the
     *  other does, whose margins grow with its key and its rows of line labels. */
    void alignWith(XYPlotCanvas *other) { p_leader = other; if (other) other->p_follower = this; }
    // Aligned axes for a column of plots with different y scales.
    void setLockX(bool lock) { p_lockX = lock; fitAll(); }
    void setLeftMargin(int pixels) { p_leftMargin = pixels; Refresh(); }
    void setTitle(const wxString& s) { p_title = s; Refresh(); }
    wxString title() const { return p_title; }
    wxString xAxisLabel() const { return p_xLabel; }
    /** The hover readout's lines for a point, as drawn; for tests. */
    wxString readoutText(int curve, int index) const
    {
      wxString t;
      for (const wxString& l : readoutLines(curve, index)) t += (t.empty() ? "" : "; ") + l;
      return t;
    }
    wxString yAxisLabel() const { return p_yLabel; }
    wxString curveName(int curve) const
    {
      return curveOk(curve) ? p_curves[curve].name : wxString();
    }
    /** A dashed vertical line at x, labelled in its own row under the
     *  tick labels (an atom's position along a line profile). */
    void addVLine(double x, const wxString& label, const wxColour& colour = wxNullColour)
    {
      p_vlines.push_back(std::make_pair(x, label));
      p_vlineColours.push_back(colour);
      Refresh();
    }
    void clearVLines() { p_vlines.clear(); p_vlineColours.clear(); Refresh(); }
    /** Draw the lines as short ticks on the x axis in their own colour, named
     *  by the tooltip, instead of dashed lines with a row of labels. */
    void setVLineTicks(bool on) { p_vlineTicks = on; Refresh(); }
    /** A tinted band over x in [from, to] behind the curves (occupied levels). */
    void setShadeX(double from, double to, bool on = true) { p_shadeOn = on; p_shadeLo = from; p_shadeHi = to; Refresh(); }
    int vLineCount() const { return (int)p_vlines.size(); }
    /** The line labels the last paint drew as a row; none in tick mode, where
     *  the names live in the tooltip (tests). */
    const std::vector<wxString>& vLinesShown() const { return p_vlinesShown; }
    /** One line of text after the key's entries (what dots and lines mean). */
    void setKeyNote(const wxString& note) { p_keyNote = note; Refresh(); }
    wxString keyNote() const { return p_keyNote; }
    bool curveDashed(int curve) const { return curveOk(curve) && p_curves[curve].dash; }
    /** Cut the y axis at `top` (0: show everything), for tall peaks that
     *  would flatten the rest of the curve. */
    void setYLimit(double top) { p_yLimit = top; p_zoomed = false; p_whole = false; Refresh(); }
    /** Fix the y axis to [lo, hi] whatever the data (a chosen energy window);
     *  hi <= lo gives the data range back. */
    void setYRange(double lo, double hi)
    {
      p_yFixed = hi > lo; p_yFixLo = lo; p_yFixHi = hi;
      p_zoomed = false; p_whole = false; Refresh();
    }
    /** The line labels take the place of the numeric x ticks and the x grid
     *  (a path through the Brillouin zone has corners, not an x scale). */
    void setLinesAsXTicks(bool on) { p_linesAsTicks = on; Refresh(); }

    /** Axis transforms.  The data stay in real units; only where they are
     *  drawn changes, and the ticks stay in real units.  Points a scale
     *  cannot show (x <= 0 on log, y <= 0 on log) are left out. */
    enum XScale { X_LINEAR, X_SQRT, X_LOG };
    void setXScale(XScale s) { p_xScale = s; p_zoomed = false; Refresh(); }
    XScale xScale() const { return p_xScale; }
    void setYLog(bool on) { p_yLog = on; if (on) p_ySqrt = false; p_zoomed = false; Refresh(); }
    bool yLog() const { return p_yLog; }
    /** Square-root y: sign(y)*sqrt(|y|), so a curve below zero keeps its
     *  shape mirrored about the zero line; ticks stay in real values. */
    void setYSqrt(bool on) { p_ySqrt = on; if (on) p_yLog = false; p_zoomed = false; Refresh(); }
    bool ySqrt() const { return p_ySqrt; }
    /** The y tick values the last paint drew (real units; hooks and tests). */
    const std::vector<double>& yTickValues() const { return p_yTickVals; }
    /** Zooming keeps the bottom of a linear y axis where it is, so a curve
     *  that dips below zero keeps its baseline in view (Density Profile). */
    void setKeepYBottom(bool on) { p_keepYBottom = on; }

    /** Shown instead of the plot, for a quantity that is zero everywhere. */
    void setMessage(const wxString& m) { p_message = m; Refresh(); }
    wxString message() const { return p_message; }
    /** A darker horizontal line at y = 0 (the sign change of a wave function). */
    void setZeroLine(bool on) { p_zeroLine = on; Refresh(); }

    void setShowKey(bool show) { p_showKey = show; Refresh(); }
    /** The key shows each marker rather than a line, for curves told apart by shape. */
    void setKeyMarkers(bool on) { p_keyMarkers = on; Refresh(); }
    /** At most this many key rows (0 = as many as needed); the entries that
     *  do not fit are counted in "+N more" and named by the hover readout. */
    void setKeyMaxRows(int rows) { p_keyMaxRows = rows; Refresh(); }
    /** From the last paint, for tests: key rows drawn, plot height in pixels. */
    int keyRowsDrawn() const { return p_keyDrawn; }
    int plotHeight() const { return p_plot.height; }
    /** Curves end at the frame, for lines that run on outside the window. */
    void setClipToFrame(bool on) { p_clipToFrame = on; Refresh(); }
    void setShowXAxis(bool show) { p_showXAxis = show; Refresh(); }
    /** Room, in x units, kept clear on either side of the data. */
    void setXPadding(double pad) { p_xPad = pad; Refresh(); }
    /** Whole-number ticks on x, for a step or cycle count. */
    void setIntegerX(bool on) { p_intX = on; Refresh(); }

    const PlotPalette& palette() const { return p_palette; }
    void setPalette(const PlotPalette& p) { p_palette = p; Refresh(); }
    wxColour seriesColour(int i) const { return p_palette.series(i); }
    /** The colour a curve is drawn in. */
    wxColour curveColourOf(int c) const { return curveOk(c) ? colourOf(p_curves[c]) : wxColour(); }

    int curveCount() const { return (int)p_curves.size(); }
    bool pointX(int curve, int index, double *x) const
    {
      if (!curveOk(curve) || index < 0 || index >= (int)p_curves[curve].x.size()) return false;
      *x = p_curves[curve].x[index];
      return true;
    }
    int pointCount(int curve) const
    {
      return curveOk(curve) ? (int)p_curves[curve].x.size() : 0;
    }
    double xAt(int curve, int i) const { return p_curves[curve].x[i]; }
    double yAt(int curve, int i) const { return p_curves[curve].y[i]; }

    // ---- selection and clicks -------------------------------------------

    void setPointHandler(const PointHandler& h) { p_handler = h; }

    void setSelectedPoint(int curve, int index)
    {
      p_selCurve = curve;
      p_selIndex = index;
      Refresh();
    }
    /** A hollow diamond around a point, independent of the selection; its
     *  meaning is added to the hover readout there. */
    void setReferencePoint(int curve, int index, const wxString& meaning)
    {
      p_refCurve = curve;
      p_refIndex = index;
      p_refMeaning = meaning;
      Refresh();
    }
    int referenceIndex() const { return p_refIndex; }
    int selectedCurve() const { return p_selCurve; }
    int selectedIndex() const { return p_selIndex; }

    /**
     * Where a point is drawn at the current size; false if off screen.
     * Lays the plot out itself, so it works before the first paint.
     */
    bool pointPosition(int curve, int index, wxPoint *at)
    {
      const wxSize size = GetClientSize();
      if (size.x < 10 || size.y < 10) return false;
      wxBitmap bmp(size.x, size.y);
      wxMemoryDC dc(bmp);
      paintOnto(dc, size);
      if (!pointOk(curve, index) || !p_laidOut) return false;
      *at = wxPoint(xOf(p_curves[curve].x[index]), yOf(p_curves[curve].y[index]));
      return p_plot.Contains(*at);
    }

    /** The point nearest `p` within a few pixels, or false. */
    bool pointAt(const wxPoint& p, int *curve, int *index) const
    {
      double best = 10.0;
      bool found = false;
      for (size_t c = 0; c < p_curves.size(); c++) {
        const Curve& cv = p_curves[c];
        for (size_t i = 0; i < cv.x.size(); i++) {
          const int px = xOf(cv.x[i]), py = yOf(cv.y[i]);
          double dx = px - p.x;
          if (cv.style == LEVELS) dx = std::max(0.0, std::fabs(dx) - 6.0);
          const double d = std::sqrt(dx * dx + (double)(py - p.y) * (py - p.y));
          if (d < best) { best = d; *curve = (int)c; *index = (int)i; found = true; }
        }
      }
      return found;
    }

    /** What a click at `p` does. */
    bool clickAt(const wxPoint& p)
    {
      int c, i;
      if (!p_plot.Contains(p) || !pointAt(p, &c, &i)) return false;
      setSelectedPoint(c, i);
      if (p_handler) p_handler(c, i);
      return true;
    }

    void fitAll() { p_zoomed = false; p_whole = false; Refresh(); }

    /** Show only x in [lo, hi] (the y range then fits the points inside);
     *  hi <= lo shows everything again. */
    void setXWindow(double lo, double hi)
    {
      p_xwOn = hi > lo;
      p_xw0 = lo; p_xw1 = hi;
      p_zoomed = false;
      Refresh();
    }
    bool xWindow(double *lo, double *hi) const
    {
      if (lo) *lo = p_xw0;
      if (hi) *hi = p_xw1;
      return p_xwOn;
    }
    /** The x range the last paint drew. */
    void shownX(double *lo, double *hi) const { *lo = p_x0; *hi = p_x1; }

    /** Everything, also what a y limit cut off (the "Show all" reset). */
    void showWholePlot() { p_zoomed = false; p_whole = true; Refresh(); }

    /** Zoom about the centre of the view (factor < 1 zooms in), as the
     *  +/- keys do; for scripted checks.  The view is what the last paint
     *  drew. */
    void zoomBy(double factor)
    {
      zoomAbout(0.5 * (p_x0 + p_x1), 0.5 * (p_y0 + p_y1), factor);
    }

    /** The x and y range the last paint drew. */
    void viewRange(double *x0, double *x1, double *y0, double *y1) const
    {
      *x0 = p_x0; *x1 = p_x1; *y0 = p_y0; *y1 = p_y1;
    }

    // ---- painting ------------------------------------------------------

    void paintOnto(wxDC& dc, const wxSize& size)
    {
      p_laidOut = false;
      dc.SetBackground(wxBrush(p_palette.background));
      dc.Clear();
      dc.SetFont(*wxSMALL_FONT);
      dc.SetTextForeground(p_palette.text);

      double xlo, xhi, ylo, yhi;
      if (!p_message.empty() || !dataRange(&xlo, &xhi, &ylo, &yhi, !p_whole)) {
        dc.SetFont(*wxNORMAL_FONT);
        const wxString msg = p_message.empty() ? wxString("Nothing to plot.") : p_message;
        if (!p_message.empty()) {
          //  Wrapped at the width, centred.
          std::vector<wxString> lines;
          wxString cur;
          wxString word;
          const wxString text = msg + " ";
          for (size_t i = 0; i < text.length(); i++) {
            if (text[i] != ' ') { word += text[i]; continue; }
            if (!cur.empty() && dc.GetTextExtent(cur + " " + word).x > size.x - 24) {
              lines.push_back(cur);
              cur = word;
            } else {
              cur = cur.empty() ? word : cur + " " + word;
            }
            word.clear();
          }
          if (!cur.empty()) lines.push_back(cur);
          const int lh = dc.GetCharHeight() + 2;
          int y = (size.y - (int)lines.size() * lh) / 2;
          for (const wxString& l : lines) {
            dc.DrawText(l, (size.x - dc.GetTextExtent(l).x) / 2, y);
            y += lh;
          }
          return;
        }
        const wxSize e = dc.GetTextExtent(msg);
        dc.DrawText(msg, (size.x - e.x) / 2, (size.y - e.y) / 2);
        return;
      }
      if (p_zoomed) {
        xlo = p_vx0; xhi = p_vx1; ylo = p_vy0; yhi = p_vy1;
      }
      p_x0 = xlo; p_x1 = xhi; p_y0 = ylo; p_y1 = yhi;

      const int ch = dc.GetCharHeight();
      dc.SetFont(*wxNORMAL_FONT);
      const int th = dc.GetCharHeight();
      dc.SetFont(*wxSMALL_FONT);
      const bool haveTitle = !p_title.empty() && size.y >= 150;
      const bool haveKey = p_showKey && hasNames();
      const bool xTitle = p_showXAxis && !p_xLabel.empty() && size.y >= 140;
      const bool yTitle = !p_yLabel.empty();

      //  Y ticks first: the left margin depends on how wide they print.
      const int plotHGuess = std::max(40, size.y - 60);
      std::vector<double> yv, xv;
      std::vector<wxString> ys, xs;
      makeTicks(true, ylo, yhi, plotHGuess, std::max(3, plotHGuess / 45), yv, ys);
      int labelW = 0;
      for (size_t i = 0; i < ys.size(); i++)
        labelW = std::max(labelW, dc.GetTextExtent(ys[i]).x);
      const int left = p_leftMargin > 0 ? p_leftMargin : (yTitle ? th + 8 : 4) + 10 + labelW;
      const int right = 14;
      int top = 8;
      if (haveTitle) top += th + 4;
      int keyRows = 0;
      if (haveKey) {
        keyRows = paintKey(dc, left, 0, size.x - right, false);
        //  The plot keeps a usable height whatever the key wants.
        const int spare = size.y - top - (ch + 12 + (xTitle ? th + 12 : 0)) - 110;
        keyRows = std::max(0, std::min(keyRows, spare / (ch + 6)));
        top += keyRows * (ch + 6);
      }
      //  The axis title sits on the bottom edge of the canvas and the plot
      //  leaves room above it, so a font taller than GetCharHeight() says
      //  (GTK scaling, descenders) cannot push it out of view.
      const bool haveV = p_showXAxis && !p_vlines.empty() && !p_vlineTicks;
      //  As many rows of line labels as placing them left to right needs,
      //  the way they are drawn below: closely spaced lines (v_p, mean and
      //  rms of two gases) otherwise lose labels.
      int vRows = 1;
      if (haveV) {
        std::vector<std::pair<double, int>> at;
        for (size_t i = 0; i < p_vlines.size(); i++) {
          const double t = tx(p_vlines[i].first);
          if (std::isfinite(t))
            at.push_back(std::make_pair(t, dc.GetTextExtent(p_vlines[i].second).x));
        }
        std::sort(at.begin(), at.end());
        //  The plot ends up narrower than this (axis labels, nice-tick range),
        //  so labels are taken as closer than here; a spare row costs less than
        //  a dropped label.
        const double estW = 0.8 * std::max(40, size.x - left - right);
        std::vector<double> edge;
        for (const auto& a : at) {
          const double x = (a.first - xlo) / (xhi - xlo) * estW;
          size_t r = 0;
          while (r < edge.size() && x - a.second / 2.0 < edge[r] + 8) r++;
          if (r == edge.size()) {
            if ((int)edge.size() == kMaxVRows) continue;
            edge.push_back(-1e9);
          }
          edge[r] = x + a.second / 2.0;
        }
        vRows = std::max(1, (int)edge.size());
      }
      const int vRow = haveV ? (ch + 4) * vRows : 0;
      const bool vAsTicks = haveV && p_linesAsTicks;
      const int labelTop = vAsTicks ? 6 : ch + 8;   // below the frame
      int bottom = p_showXAxis
          ? (haveV ? labelTop + 4 : ch + 12) + vRow + (xTitle ? th + 12 : 0) : 8;
      if (p_leader) bottom = std::max(bottom, p_leader->p_bottom);
      if (p_leader) top = std::max(top, p_leader->p_top);
      if (bottom != p_bottom || top != p_top) {
        p_bottom = bottom;
        p_top = top;
        if (p_follower) p_follower->Refresh();
      }
      const int plotW = std::max(40, size.x - left - right);
      const int plotH = std::max(30, size.y - top - bottom);
      p_plot = wxRect(left, top, plotW, plotH);
      p_laidOut = true;
      p_keyDrawn = keyRows;

      makeTicks(true, ylo, yhi, plotH, std::max(3, plotH / 45), yv, ys);
      p_yTickVals = yv;
      makeTicks(false, xlo, xhi, plotW, std::max(3, plotW / 80), xv, xs);
      if (vAsTicks) { xv.clear(); xs.clear(); }

      //  Grid.
      dc.SetBrush(*wxTRANSPARENT_BRUSH);
      dc.SetPen(wxPen(p_palette.grid, 1));
      for (size_t i = 0; i < xv.size() && p_showXAxis; i++) {
        const int x = xOf(xv[i]);
        dc.DrawLine(x, p_plot.y, x, p_plot.GetBottom());
      }
      for (size_t i = 0; i < yv.size(); i++) {
        const int y = yOf(yv[i]);
        dc.DrawLine(p_plot.x, y, p_plot.GetRight(), y);
      }

      //  Band being dragged out.
      if (p_band) {
        const int a = xOfT(p_bandA.x), b = xOfT(p_bandB.x);
        const int c = yOfT(p_bandA.y), d = yOfT(p_bandB.y);
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.SetBrush(wxBrush(PlotPalette::mix(p_palette.text,
                                             p_palette.background, 0.85)));
        dc.DrawRectangle(std::min(a, b), std::min(c, d), std::abs(a - b) + 1,
                         std::abs(c - d) + 1);
      }

      const int over = p_clipToFrame ? 0 : 4;   // room for markers on the edge
      dc.SetClippingRegion(p_plot.x - over, p_plot.y - over, p_plot.width + 2 * over,
                           p_plot.height + 2 * over);
      if (p_shadeOn) {
        const int a = std::max(p_plot.x, std::min(xOf(p_shadeLo), xOf(p_shadeHi)));
        const int b = std::min(p_plot.GetRight(), std::max(xOf(p_shadeLo), xOf(p_shadeHi)));
        if (b > a) {
          dc.SetPen(*wxTRANSPARENT_PEN);
          dc.SetBrush(wxBrush(PlotPalette::mix(p_palette.text, p_palette.background, 0.92)));
          dc.DrawRectangle(a, p_plot.y, b - a, p_plot.height);
        }
      }
      if (p_zeroLine && !p_yLog && 0.0 > p_y0 && 0.0 < p_y1) {
        dc.SetPen(wxPen(p_palette.axis, 1));
        dc.DrawLine(p_plot.x, yOf(0.0), p_plot.GetRight(), yOf(0.0));
      }
      dc.SetPen(wxPen(p_palette.axis, 1, wxPENSTYLE_SHORT_DASH));
      if (p_vlineTicks) p_vlinesShown.clear();
      for (size_t i = 0; i < p_vlines.size(); i++) {
        const int x = xOf(p_vlines[i].first);
        if (x < p_plot.x || x > p_plot.GetRight()) continue;
        if (p_vlineTicks) {
          const wxColour c = p_vlineColours[i].IsOk() ? p_vlineColours[i] : p_palette.axis;
          dc.SetPen(wxPen(c, 3));
          dc.DrawLine(x, p_plot.GetBottom() - kTickLen, x, p_plot.GetBottom());
        } else {
          dc.DrawLine(x, p_plot.y, x, p_plot.GetBottom());
        }
      }
      for (size_t c = 0; c < p_curves.size(); c++) paintCurve(dc, (int)c);
      if (pointOk(p_refCurve, p_refIndex)) {
        const Curve& cv = p_curves[p_refCurve];
        const int x = xOf(cv.x[p_refIndex]), y = yOf(cv.y[p_refIndex]), r = 11;
        const wxPoint corner[] = {wxPoint(x, y - r), wxPoint(x + r, y),
                                  wxPoint(x, y + r), wxPoint(x - r, y)};
        dc.SetBrush(*wxTRANSPARENT_BRUSH);
        dc.SetPen(wxPen(p_palette.text, 2));
        dc.DrawPolygon(4, corner);
      }
      if (pointOk(p_selCurve, p_selIndex)) {
        const Curve& cv = p_curves[p_selCurve];
        const int x = xOf(cv.x[p_selIndex]), y = yOf(cv.y[p_selIndex]);
        dc.SetBrush(*wxTRANSPARENT_BRUSH);
        dc.SetPen(wxPen(p_palette.imaginary, 2));
        dc.DrawCircle(x, y, 7);
        dc.SetBrush(wxBrush(p_palette.imaginary));
        dc.DrawCircle(x, y, 3);
      }
      dc.DestroyClippingRegion();

      //  Frame, ticks and labels.
      dc.SetBrush(*wxTRANSPARENT_BRUSH);
      dc.SetPen(wxPen(p_palette.axis, 1));
      dc.DrawRectangle(p_plot);
      dc.SetTextForeground(p_palette.text);
      for (size_t i = 0; i < yv.size(); i++) {
        const int y = yOf(yv[i]);
        dc.DrawLine(p_plot.x - 4, y, p_plot.x, y);
        const wxString t = ys[i];
        const wxSize e = dc.GetTextExtent(t);
        dc.DrawText(t, p_plot.x - 7 - e.x, y - e.y / 2);
      }
      if (p_showXAxis) {
        for (size_t i = 0; i < xv.size(); i++) {
          const int x = xOf(xv[i]);
          dc.DrawLine(x, p_plot.GetBottom(), x, p_plot.GetBottom() + 4);
          const wxString t = xs[i];
          const wxSize e = dc.GetTextExtent(t);
          dc.DrawText(t, x - e.x / 2, p_plot.GetBottom() + 6);
        }
      }

      //  Line labels: their own row, a label that would touch its
      //  neighbour is left out.
      if (haveV) {
        //  Left to right whatever the order they were added in.
        std::vector<size_t> order;
        for (size_t i = 0; i < p_vlines.size(); i++) order.push_back(i);
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
          return p_vlines[a].first < p_vlines[b].first; });
        int edge[kMaxVRows];
        std::fill(edge, edge + kMaxVRows, -1000000);
        p_vlinesShown.clear();
        for (size_t k = 0; k < order.size(); k++) {
          const wxString& name = p_vlines[order[k]].second;
          const int x = xOf(p_vlines[order[k]].first);
          if (x < p_plot.x || x > p_plot.GetRight()) continue;
          const wxSize e = dc.GetTextExtent(name);
          int row = -1;
          for (int r = 0; r < vRows && row < 0; r++)
            if (x - e.x / 2 >= edge[r] + 4) row = r;
          if (row < 0) continue;
          dc.DrawText(name, x - e.x / 2, p_plot.GetBottom() + labelTop + row * (ch + 4));
          edge[row] = x + e.x / 2;
          p_vlinesShown.push_back(name);
        }
      }

      dc.SetFont(*wxNORMAL_FONT);
      if (xTitle) {
        const wxSize e = dc.GetTextExtent(p_xLabel);
        dc.DrawText(p_xLabel, p_plot.x + (p_plot.width - e.x) / 2,
                    std::min(p_plot.GetBottom() + (haveV ? labelTop + 2 : ch + 10) + vRow, size.y - e.y - 4));
      }
      if (yTitle) drawVerticalText(dc, p_yLabel, 6, p_plot.y + p_plot.height / 2,
                                   p_plot.height);
      if (haveTitle) {
        wxString t = p_title;
        wxSize e = dc.GetTextExtent(t);
        if (e.x <= size.x - 8)
          dc.DrawText(t, (size.x - e.x) / 2, 6);
      }
      dc.SetFont(*wxSMALL_FONT);
      if (haveKey && keyRows > 0) paintKey(dc, p_plot.x, top - keyRows * (ch + 6) + 2,
                            size.x - right, true, keyRows);
      if (p_hoverCurve >= 0) paintReadout(dc, size);
    }

  private:

    std::vector< std::pair<double, wxString> > p_vlines;
    std::vector<wxString> p_vlinesShown;   // labels the last paint drew
    wxString p_keyNote;
    std::vector<wxColour> p_vlineColours;
    bool p_vlineTicks = false;
    static const int kTickLen = 10;
    static const int kMaxVRows = 6;
    bool p_zeroLine = false;
    bool p_shadeOn = false;
    double p_shadeLo = 0, p_shadeHi = 0;
    double p_yLimit = 0.0;
    bool p_yFixed = false;
    double p_yFixLo = 0.0, p_yFixHi = 0.0;
    bool p_linesAsTicks = false;
    bool p_whole = false;
    XScale p_xScale = X_LINEAR;
    bool p_yLog = false;
    bool p_ySqrt = false;
    mutable std::vector<double> p_yTickVals;
    bool p_keepYBottom = false;
    wxString p_message;

    struct Curve
    {
      std::vector<double> x, y;
      std::vector<wxString> labels;
      wxString name;
      int series, marker;
      bool thin;             // a 1 px line, drawn under the others' weight
      bool dash = false;
      int  width = 2;        // line width when not thin
      Style style;
      wxColour colour;       // invalid: the palette's series colour
      std::vector<double> errLo, errHi;   // optional error bars (absolute y)
    };

    wxColour colourOf(const Curve& cv) const
    {
      return cv.colour.IsOk() ? cv.colour : p_palette.series(cv.series);
    }

    bool p_keyMarkers = false;
    bool curveOk(int c) const { return c >= 0 && c < (int)p_curves.size(); }
    bool pointOk(int c, int i) const
    {
      return curveOk(c) && i >= 0 && i < (int)p_curves[c].x.size();
    }
    bool hasNames() const
    {
      for (size_t i = 0; i < p_curves.size(); i++)
        if (!p_curves[i].name.empty()) return true;
      return false;
    }

    //  Data -> drawn coordinate; NaN where the scale cannot show the value.
    double tx(double x) const
    {
      if (p_xScale == X_SQRT) return x >= 0 ? std::sqrt(x) : NAN;
      if (p_xScale == X_LOG) return x > 0 ? std::log10(x) : NAN;
      return x;
    }
    double ty(double y) const
    {
      if (p_ySqrt) return y < 0 ? -std::sqrt(-y) : std::sqrt(y);
      return p_yLog ? (y > 0 ? std::log10(y) : NAN) : y;
    }
    double tyInv(double t) const { return p_ySqrt ? (t < 0 ? -t * t : t * t) : t; }
    double txInv(double t) const
    {
      if (p_xScale == X_SQRT) return t * t;
      if (p_xScale == X_LOG) return std::pow(10.0, t);
      return t;
    }

    static wxString powerOfTen(int e, int mantissa)
    {
      static const wchar_t *sup = L"\u2070\u00B9\u00B2\u00B3\u2074\u2075\u2076\u2077\u2078\u2079";
      wxString t = mantissa == 1 ? wxString("10")
                                 : wxString::Format("%d", mantissa) + wxString(L"\u00D710");
      if (e < 0) t += L"\u207B";
      const wxString d = wxString::Format("%d", std::abs(e));
      for (size_t i = 0; i < d.length(); i++) t += wxString(sup[d[i] - '0']);
      return t;
    }

    //  Ticks in real units for the axis as drawn: the usual ones when linear;
    //  1-2-5 values on a square-root or log x (the roundest kept when they
    //  would crowd); powers of ten on a log y.
    void makeTicks(bool isY, double tlo, double thi, int pixels, int target,
                   std::vector<double>& vals, std::vector<wxString>& text) const
    {
      vals.clear();
      text.clear();
      const bool linear = isY ? !p_yLog && !p_ySqrt : p_xScale == X_LINEAR;
      if (linear) {
        double lo = tlo, hi = thi;
        SpectrumTicks t = niceTicks(lo, hi, target);
        if (!isY && p_intX) t = integerTicks(lo, hi, t.step);
        for (size_t i = 0; i < t.values.size(); i++) {
          vals.push_back(t.values[i]);
          text.push_back(tickText(t, t.values[i]));
        }
        return;
      }
      const double span = thi - tlo;
      if (!(span > 0)) return;
      if (isY && p_ySqrt) {
        //  1-2-5 values of either sign and zero, the roundest kept when they crowd.
        struct YCand { double v; int rank; };
        std::vector<YCand> yc;
        const double lo = tyInv(tlo), hi = tyInv(thi);
        if (lo <= 0.0 && hi >= 0.0) { YCand c = { 0.0, 0 }; yc.push_back(c); }
        for (int e = -12; e <= 6; e++)
          for (int k = 0; k < 3; k++) {
            const int mant[3] = { 1, 5, 2 };
            for (int sgn = -1; sgn <= 1; sgn += 2) {
              const double v = sgn * mant[k] * std::pow(10.0, e);
              if (v < lo - 1e-9 * std::fabs(lo) || v > hi + 1e-9 * std::fabs(hi)) continue;
              YCand c = { v, k };
              yc.push_back(c);
            }
          }
        std::stable_sort(yc.begin(), yc.end(),
                         [](const YCand& a, const YCand& b) { return a.rank < b.rank; });
        const double gap = 24.0;
        for (const YCand& c : yc) {
          const double t = ty(c.v);
          bool free = true;
          for (size_t i = 0; i < vals.size() && free; i++)
            if (std::fabs(ty(vals[i]) - t) / span * pixels < gap) free = false;
          if (free) vals.push_back(c.v);
        }
        std::sort(vals.begin(), vals.end());
        for (double v : vals) text.push_back(wxString::Format("%g", v));
        return;
      }
      if (isY) {
        const int e0 = (int)std::ceil(tlo - 1e-9), e1 = (int)std::floor(thi + 1e-9);
        const int stepE = std::max(1, (int)std::ceil((e1 - e0 + 1) / (double)std::max(2, target)));
        for (int e = e0; e <= e1; e += stepE) {
          vals.push_back(std::pow(10.0, e));
          text.push_back(powerOfTen(e, 1));
        }
        if (vals.size() < 3 && stepE == 1)
          for (int e = e0 - 1; e <= e1; e++)
            for (int m = 2; m <= 5; m += 3) {
              const double v = m * std::pow(10.0, e);
              const double t = std::log10(v);
              if (t > tlo && t < thi) { vals.push_back(v); text.push_back(powerOfTen(e, m)); }
            }
        return;
      }
      struct Cand { double v; int rank; };
      std::vector<Cand> cands;
      const double lo = txInv(std::max(tlo, p_xScale == X_SQRT ? 0.0 : tlo)),
                   hi = txInv(thi);
      if (p_xScale == X_SQRT && tlo <= 0.0) { Cand c = { 0.0, 0 }; cands.push_back(c); }
      for (int e = -6; e <= 6; e++) {
        const int mant[3] = { 1, 5, 2 };
        for (int k = 0; k < 3; k++) {
          const double v = mant[k] * std::pow(10.0, e);
          if (v < lo * (1 - 1e-9) || v > hi * (1 + 1e-9)) continue;
          Cand c = { v, k };
          cands.push_back(c);
        }
      }
      std::stable_sort(cands.begin(), cands.end(),
                       [](const Cand& a, const Cand& b) { return a.rank < b.rank; });
      const double gap = 46.0;
      for (const Cand& c : cands) {
        const double t = tx(c.v);
        if (!std::isfinite(t)) continue;
        bool free = true;
        for (size_t i = 0; i < vals.size() && free; i++)
          if (std::fabs(tx(vals[i]) - t) / span * pixels < gap) free = false;
        if (free) vals.push_back(c.v);
      }
      std::sort(vals.begin(), vals.end());
      for (double v : vals) text.push_back(wxString::Format("%g", v));
    }

    //  Ticks on whole numbers only, at least one apart.
    static SpectrumTicks integerTicks(double lo, double hi, double step)
    {
      SpectrumTicks t;
      t.step = std::max(1.0, std::floor(step + 0.5));
      t.decimals = 0;
      //  Steps and cycles count from 1.
      double v = std::ceil(lo / t.step - 1e-9) * t.step;
      while (v < 1.0 - 1e-9) v += t.step;
      for (; v <= hi + 1e-9; v += t.step) t.values.push_back(v);
      return t;
    }

    static wxString tickText(const SpectrumTicks& t, double v)
    {
      if (t.decimals > 6 || std::fabs(v) >= 1e7)
        return wxString::Format("%.3g", v);
      return wxString::Format("%.*f", t.decimals, v);
    }

    //  The range the data fills, with a margin so end points are not on
    //  the frame.
    //  In drawn coordinates (see tx/ty).  `clipped` applies the y limit.
    bool dataRange(double *xlo, double *xhi, double *ylo, double *yhi,
                   bool clipped = true) const
    {
      bool any = false;
      double x0 = 0, x1 = 0, y0 = 0, y1 = 0;
      for (size_t c = 0; c < p_curves.size(); c++)
        for (size_t i = 0; i < p_curves[c].x.size(); i++) {
          const double x = tx(p_curves[c].x[i]), y = ty(p_curves[c].y[i]);
          if (!std::isfinite(x) || !std::isfinite(y)) continue;
          if (p_xwOn && (x < tx(p_xw0) || x > tx(p_xw1))) continue;
          if (!any) { x0 = x1 = x; y0 = y1 = y; any = true; continue; }
          x0 = std::min(x0, x); x1 = std::max(x1, x);
          y0 = std::min(y0, y); y1 = std::max(y1, y);
          const Curve& cv = p_curves[c];
          for (const std::vector<double>* e : {&cv.errLo, &cv.errHi})
            if (i < e->size() && std::isfinite(ty((*e)[i]))) {
              y0 = std::min(y0, ty((*e)[i])); y1 = std::max(y1, ty((*e)[i]));
            }
        }
      if (!any) return false;
      double dx = x1 - x0, dy = y1 - y0;
      if (dx <= 0) dx = std::max(1.0, std::fabs(x0) * 0.1);
      if (dy <= 0) dy = std::max(1e-6, std::fabs(y0) * 0.1);
      const double px = std::max(0.04 * dx, p_xPad);
      *xlo = x0 - px;  *xhi = x1 + px;
      if (p_xwOn) { *xlo = tx(p_xw0); *xhi = tx(p_xw1); }
      *ylo = y0 - 0.06 * dy; *yhi = y1 + 0.06 * dy;
      //  Far-below values of a log axis would squeeze the interesting part.
      if (p_yLog && *ylo < *yhi - 10.0) *ylo = *yhi - 10.0;
      const double lim = p_ySqrt ? ty(p_yLimit) : p_yLimit;
      if (clipped && !p_yLog && p_yLimit > 0 && lim < *yhi && lim > y0) {
        *yhi = lim;
        *ylo = y0 - 0.06 * (lim - y0);
      }
      if (x1 == x0) { *xlo = x0 - dx / 2; *xhi = x0 + dx / 2; }
      if (p_yFixed && !p_yLog) { *ylo = ty(p_yFixLo); *yhi = ty(p_yFixHi); }
      return true;
    }

    //  The zoomed-out view is the data range; no view leaves it, so the
    //  plot can never be zoomed or dragged away from what is drawn.
    void clampView()
    {
      double lo, hi, ylo, yhi;
      if (!dataRange(&lo, &hi, &ylo, &yhi, false)) return;
      if (p_lockX) { p_vx0 = lo; p_vx1 = hi; }
      else clampAxis(&p_vx0, &p_vx1, lo, hi);
      clampAxis(&p_vy0, &p_vy1, ylo, yhi);
    }

    static void clampAxis(double *a, double *b, double lo, double hi)
    {
      double w = *b - *a;
      if (!(w < hi - lo)) { *a = lo; *b = hi; return; }
      //  A sliver of the full range is as far in as the maths stays sound.
      w = std::max(w, 1e-9 * (hi - lo));
      if (*a < lo) *a = lo;
      if (*a + w > hi) *a = hi - w;
      *b = *a + w;
    }

    //  Pixel of a drawn coordinate; far off screen where there is none.
    int xOfT(double t) const
    {
      const double f = (t - p_x0) / (p_x1 - p_x0);
      if (!std::isfinite(f) || std::fabs(f) > 1e4) return -100000;
      return p_plot.x + (int)std::floor(f * (p_plot.width - 1) + 0.5);
    }
    int yOfT(double t) const
    {
      const double f = (t - p_y0) / (p_y1 - p_y0);
      if (!std::isfinite(f) || std::fabs(f) > 1e4) return -100000;
      return p_plot.GetBottom() - (int)std::floor(f * (p_plot.height - 1) + 0.5);
    }
    int xOf(double x) const { return xOfT(tx(x)); }
    int yOf(double y) const { return yOfT(ty(y)); }
    double xFrom(int px) const     // drawn coordinates, as the view is
    {
      return p_x0 + (px - p_plot.x) / (double)std::max(1, p_plot.width - 1) *
             (p_x1 - p_x0);
    }
    double yFrom(int py) const
    {
      return p_y0 + (p_plot.GetBottom() - py) /
             (double)std::max(1, p_plot.height - 1) * (p_y1 - p_y0);
    }

    static void drawVerticalText(wxDC& dc, const wxString& text, int cx,
                                 int cy, int maxLength)
    {
      //  Too long for the plot: shorten in steps, keeping the quantity's
      //  symbol with its unit before falling back to the unit alone.
      //  "r²ψ², radial distribution (Å⁻¹)" -> "r²ψ² (Å⁻¹)";
      //  "density ρ (Å⁻³)" -> "ρ (Å⁻³)".
      std::vector<wxString> tries(1, text);
      const int open = text.Find('(');
      if (open != wxNOT_FOUND) {
        const wxString name = text.Left(open).Trim(), unit = text.Mid(open);
        const int comma = name.Find(',');
        if (comma != wxNOT_FOUND) tries.push_back(name.Left(comma) + " " + unit);
        const int space = name.Find(' ', true);
        if (space != wxNOT_FOUND) tries.push_back(name.Mid(space + 1) + " " + unit);
        tries.push_back(text.Mid(open + 1, text.Length() - open - 2));
      }
      for (const wxString& t : tries) {
        const wxSize e = dc.GetTextExtent(t);
        if (e.x > maxLength) continue;
        dc.DrawRotatedText(t, cx, cy + e.x / 2, 90);
        return;
      }
    }

    void paintCurve(wxDC& dc, int c)
    {
      const Curve& cv = p_curves[c];
      const wxColour col = colourOf(cv);
      std::vector<wxPoint> pts;
      std::vector<size_t> breaks;      // pts index where a new run starts
      bool gap = true;
      for (size_t i = 0; i < cv.x.size(); i++) {
        if (std::isfinite(cv.x[i]) && std::isfinite(cv.y[i]) &&
            std::isfinite(tx(cv.x[i])) && std::isfinite(ty(cv.y[i]))) {
          if (gap) breaks.push_back(pts.size());
          gap = false;
          pts.push_back(wxPoint(xOf(cv.x[i]), yOf(cv.y[i])));
        } else {
          gap = true;
        }
      }
      if (pts.empty()) return;
      if ((cv.style == LINE || cv.style == LINE_MARKERS) && pts.size() > 1) {
        dc.SetPen(wxPen(col, cv.thin ? 1 : cv.width, cv.dash ? wxPENSTYLE_SHORT_DASH : wxPENSTYLE_SOLID));
        for (size_t b = 0; b < breaks.size(); b++) {
          const size_t end = b + 1 < breaks.size() ? breaks[b+1] : pts.size();
          if (end - breaks[b] > 1) dc.DrawLines((int)(end - breaks[b]), &pts[breaks[b]]);
        }
      }
      if (cv.style == LEVELS) {
        dc.SetPen(wxPen(col, 2));
        for (size_t i = 0; i < pts.size(); i++)
          dc.DrawLine(pts[i].x - 7, pts[i].y, pts[i].x + 8, pts[i].y);
      } else if (cv.style != LINE || pts.size() == 1) {
        dc.SetPen(wxPen(col, 1));
        dc.SetBrush(wxBrush(col));
        for (size_t i = 0; i < pts.size(); i++) drawMarker(dc, cv.marker, pts[i]);
      }
      //  Error bars: a vertical line with caps (points with a gap are skipped).
      dc.SetPen(wxPen(col, 1));
      for (size_t i = 0; i < cv.x.size() && i < cv.errLo.size() && i < cv.errHi.size(); i++) {
        if (!std::isfinite(cv.x[i]) || !std::isfinite(cv.errLo[i]) ||
            !std::isfinite(cv.errHi[i])) continue;
        const int px = xOf(cv.x[i]), a = yOf(cv.errLo[i]), b = yOf(cv.errHi[i]);
        dc.DrawLine(px, a, px, b);
        dc.DrawLine(px - 4, a, px + 5, a);
        dc.DrawLine(px - 4, b, px + 5, b);
      }
    }

    static void drawMarker(wxDC& dc, int kind, const wxPoint& p)
    {
      if (kind == 1) dc.DrawRectangle(p.x - 3, p.y - 3, 7, 7);
      else if (kind == 2) {
        dc.DrawLine(p.x - 3, p.y - 3, p.x + 4, p.y + 4);
        dc.DrawLine(p.x - 3, p.y + 3, p.x + 4, p.y - 4);
      } else if (kind == 3) {
        const wxPen pen = dc.GetPen();
        dc.SetPen(wxPen(pen.GetColour(), 2));
        dc.DrawLine(p.x - 7, p.y - 7, p.x + 8, p.y + 8);
        dc.DrawLine(p.x - 7, p.y + 7, p.x + 8, p.y - 8);
        dc.SetPen(pen);
      } else dc.DrawCircle(p, 3);
    }

    //  Entries that do not fit before maxX go on the next row, so a narrow
    //  panel shows the whole key; with a row limit the rest is "+N more".
    //  Returns the number of rows.
    int paintKey(wxDC& dc, int x0, int y, int maxX, bool draw = true, int cap = 0)
    {
      const int rowH = dc.GetCharHeight() + 6;
      struct Place { size_t curve; int x, row; };
      std::vector<Place> placed;
      const int maxRows = p_keyMaxRows > 0 ? (cap > 0 ? std::min(cap, p_keyMaxRows) : p_keyMaxRows) : cap;
      int x = x0, rows = 1, hidden = 0;
      for (size_t i = 0; i < p_curves.size(); i++) {
        const Curve& cv = p_curves[i];
        if (cv.name.empty()) continue;
        const int w = 19 + dc.GetTextExtent(cv.name).x;
        int row = rows - 1, at = x;
        if (x > x0 && x + w > maxX) { at = x0; row++; }
        if (maxRows > 0 && row >= maxRows) { hidden++; continue; }
        if (row >= rows) { rows = row + 1; }
        placed.push_back({ i, at, row });
        x = at + w + 16;
      }
      //  The note comes last, after the entries, and goes on the next row if it does not fit.
      int noteAt = -1, noteRow = 0;
      if (!p_keyNote.empty() && hidden == 0) {
        const int w = dc.GetTextExtent(p_keyNote).x;
        noteRow = rows - 1;
        noteAt = x;
        if (x > x0 && x + w > maxX) { noteAt = x0; noteRow++; }
        if (maxRows > 0 && noteRow >= maxRows) noteAt = -1;
        else { rows = noteRow + 1; x = noteAt + w + 16; }
      }
      wxString more;
      if (hidden > 0) {
        more = wxString::Format("+%d more (hover)", hidden);
        const int mw = dc.GetTextExtent(more).x;
        //  Make room on the last row for the note.
        while (!placed.empty()) {
          const Place& l = placed.back();
          const int end = l.x + 19 + dc.GetTextExtent(p_curves[l.curve].name).x + 16;
          if (placed.size() == 1 || end + mw <= maxX) {
            x = end;
            rows = l.row + 1;
            break;
          }
          placed.pop_back();
          hidden++;
          more = wxString::Format("+%d more (hover)", hidden);
        }
      }
      if (draw) {
        for (size_t k = 0; k < placed.size(); k++) {
          const Curve& cv = p_curves[placed[k].curve];
          const int yy = y + placed[k].row * rowH, xx = placed[k].x;
          const wxColour col = colourOf(cv);
          dc.SetPen(wxPen(col, cv.thin ? 1 : cv.width, cv.dash ? wxPENSTYLE_SHORT_DASH : wxPENSTYLE_SOLID));
          const int mid = yy + dc.GetCharHeight() / 2;
          // The large cross stands for something by its shape, so the key shows it.
          dc.SetBrush(wxBrush(col));
          if (cv.style == MARKERS && (p_keyMarkers || cv.marker == 3)) drawMarker(dc, cv.marker, wxPoint(xx + 7, mid));
          else dc.DrawLine(xx, mid, xx + 14, mid);
          dc.SetTextForeground(p_palette.text);
          dc.DrawText(cv.name, xx + 19, yy);
        }
        if (noteAt >= 0) {
          dc.SetTextForeground(p_palette.text);
          dc.DrawText(p_keyNote, noteAt, y + noteRow * rowH);
        }
        if (!more.empty()) {
          dc.SetTextForeground(p_palette.text);
          dc.DrawText(more, x, y + (rows - 1) * rowH);
        }
      }
      return rows;
    }

    std::vector<wxString> readoutLines(int curve, int index) const
    {
      std::vector<wxString> lines;
      if (!pointOk(curve, index)) return lines;
      const Curve& cv = p_curves[curve];
      if (!cv.name.empty()) lines.push_back(cv.name);
      if (!cv.labels[index].empty()) lines.push_back(cv.labels[index]);
      lines.push_back(wxString::Format("%s %d",
          p_roPoint.empty() ? wxString("Point") : p_roPoint, index + 1));
      lines.push_back(readoutLine(p_roX.empty() ? wxString("x") : p_roX,
                                  cv.x[index], p_roXUnit));
      lines.push_back(readoutLine(p_roY.empty() ? wxString("y") : p_roY,
                                  cv.y[index], p_roYUnit));
      if (curve == p_refCurve && index == p_refIndex) lines.push_back(p_refMeaning);
      return lines;
    }

    static wxString readoutLine(const wxString& name, double v,
                                const wxString& unit)
    {
      wxString t = wxString::Format("%s  %.6g", name, v);
      if (!unit.empty()) t += " " + unit;
      return t;
    }

    void paintReadout(wxDC& dc, const wxSize& size)
    {
      if (!pointOk(p_hoverCurve, p_hoverIndex)) return;
      const std::vector<wxString> lines = readoutLines(p_hoverCurve, p_hoverIndex);
      dc.SetFont(*wxSMALL_FONT);
      const int ch = dc.GetCharHeight();
      int w = 0;
      for (size_t i = 0; i < lines.size(); i++)
        w = std::max(w, dc.GetTextExtent(lines[i]).x);
      const int bw = w + 12, bh = (int)lines.size() * (ch + 1) + 8;
      int x = p_hoverAt.x + 14, y = p_hoverAt.y + 14;
      if (x + bw > size.x - 2) x = p_hoverAt.x - bw - 10;
      if (y + bh > size.y - 2) y = p_hoverAt.y - bh - 10;
      x = std::max(2, x);
      y = std::max(2, y);
      dc.SetPen(wxPen(p_palette.axis, 1));
      dc.SetBrush(wxBrush(p_palette.box));
      dc.DrawRectangle(x, y, bw, bh);
      dc.SetTextForeground(p_palette.text);
      for (size_t i = 0; i < lines.size(); i++)
        dc.DrawText(lines[i], x + 6, y + 4 + (int)i * (ch + 1));
    }

    // ---- mouse ----------------------------------------------------------

    void onPaint(wxPaintEvent&)
    {
      wxAutoBufferedPaintDC dc(this);
      paintOnto(dc, GetClientSize());
    }

    void startView()
    {
      if (p_zoomed) return;
      p_vx0 = p_x0; p_vx1 = p_x1; p_vy0 = p_y0; p_vy1 = p_y1;
      p_zoomed = true;
    }

    //  The y a zoom keeps in place: the bottom where a panel asks for it, else
    //  zero intensity whenever it is in view, so a spectrum keeps its baseline
    //  (Andy, repeatedly); otherwise the pointer.
    double yAnchor(double pointer) const
    {
      if (p_yLog) return pointer;
      if (p_keepYBottom) return p_vy0;
      return p_vy0 <= 0 && 0 <= p_vy1 ? 0.0 : pointer;
    }

    void zoomAbout(double cx, double cy, double factor, bool alsoX = true)
    {
      startView();
      cy = yAnchor(cy);
      if (alsoX) {
        p_vx0 = cx + (p_vx0 - cx) * factor;  p_vx1 = cx + (p_vx1 - cx) * factor;
      }
      p_vy0 = cy + (p_vy0 - cy) * factor;  p_vy1 = cy + (p_vy1 - cy) * factor;
      clampView();
      Refresh();
    }

    void onLeftDown(wxMouseEvent& e)
    {
      SetFocus();
      if (!p_laidOut || !p_plot.Contains(e.GetPosition())) return;
      p_pressed = true;
      p_dragging = false;
      p_pressAt = e.GetPosition();
      if (!HasCapture()) CaptureMouse();
    }

    void onMotion(wxMouseEvent& e)
    {
      const wxPoint p = e.GetPosition();
      if (!p_laidOut) return;
      if (p_panning) {
        startView();
        const double dx = xFrom(p_lastPan.x) - xFrom(p.x);
        const double dy = yFrom(p_lastPan.y) - yFrom(p.y);
        p_vx0 += dx; p_vx1 += dx; p_vy0 += dy; p_vy1 += dy;
        clampView();
        p_lastPan = p;
        Refresh();
        return;
      }
      if (p_pressed && e.LeftIsDown()) {
        if (!p_dragging && (std::abs(p.x - p_pressAt.x) > 4 ||
                            std::abs(p.y - p_pressAt.y) > 4))
          p_dragging = true;
        if (p_dragging) {
          p_band = true;
          p_bandA = wxRealPoint(xFrom(p_pressAt.x), yFrom(p_pressAt.y));
          p_bandB = wxRealPoint(xFrom(p.x), yFrom(p.y));
          Refresh();
        }
        return;
      }
      int c = -1, i = -1;
      const bool hit = p_plot.Contains(p) && pointAt(p, &c, &i);
      if (!hit) { c = -1; i = -1; }
      if (hit || p_hoverCurve >= 0) {
        p_hoverCurve = c;
        p_hoverIndex = i;
        p_hoverAt = p;
        Refresh();
      }
      SetCursor(hit ? wxCursor(wxCURSOR_HAND) : wxNullCursor);
      if (p_vlineTicks) {
        wxString tip;
        if (p.y >= p_plot.GetBottom() - kTickLen - 3 && p.y <= p_plot.GetBottom() + 3)
          for (size_t k = 0; k < p_vlines.size(); k++)
            if (std::abs(xOf(p_vlines[k].first) - p.x) <= 3) { tip = p_vlines[k].second; break; }
        if (tip != GetToolTipText()) { if (tip.empty()) UnsetToolTip(); else SetToolTip(tip); }
      }
    }

    void onLeftUp(wxMouseEvent& e)
    {
      if (!p_pressed) return;
      p_pressed = false;
      if (HasCapture()) ReleaseMouse();
      const wxPoint p = e.GetPosition();
      if (p_dragging) {
        p_dragging = false;
        p_band = false;
        if (std::abs(p.x - p_pressAt.x) >= 6 && std::abs(p.y - p_pressAt.y) >= 6) {
          const double xa = xFrom(p_pressAt.x), xb = xFrom(p.x);
          const double ya = yFrom(p_pressAt.y), yb = yFrom(p.y);
          p_vx0 = std::min(xa, xb); p_vx1 = std::max(xa, xb);
          p_vy0 = std::min(ya, yb); p_vy1 = std::max(ya, yb);
          p_zoomed = true;
          clampView();
        }
        Refresh();
        return;
      }
      clickAt(p);
    }

    void onDoubleClick(wxMouseEvent& e)
    {
      int c, i;
      if (p_laidOut && p_plot.Contains(e.GetPosition()) &&
          !pointAt(e.GetPosition(), &c, &i))
        fitAll();
    }

    void onPanDown(wxMouseEvent& e)
    {
      if (!p_laidOut || !p_plot.Contains(e.GetPosition())) return;
      SetFocus();
      p_panning = true;
      p_lastPan = e.GetPosition();
      if (!HasCapture()) CaptureMouse();
    }

    void onPanUp(wxMouseEvent&)
    {
      p_panning = false;
      if (HasCapture()) ReleaseMouse();
    }

    void onCaptureLost(wxMouseCaptureLostEvent&)
    {
      p_panning = p_pressed = p_dragging = p_band = false;
      Refresh();
    }

    void onWheel(wxMouseEvent& e)
    {
      if (!p_laidOut || e.GetWheelAxis() == wxMOUSE_WHEEL_HORIZONTAL ||
          e.GetWheelRotation() == 0) return;
      const int delta = e.GetWheelDelta() > 0 ? e.GetWheelDelta() : 120;
      const double notches = e.GetWheelRotation() / (double)delta;
      if (!p_wheelTimer.IsRunning()) {
        p_wheelAnchor = wxRealPoint(xFrom(e.GetX()), yFrom(e.GetY()));
        p_wheelTimer.StartOnce(16);
      }
      p_wheelY += notches;
      if (!e.ShiftDown()) p_wheelX += notches;
    }

    void onWheelFrame(wxTimerEvent&)
    {
      const double sx = std::pow(0.8, p_wheelX), sy = std::pow(0.8, p_wheelY);
      p_wheelX = p_wheelY = 0;
      startView();
      const double cx = p_wheelAnchor.x;
      const double cy = yAnchor(p_wheelAnchor.y);
      // Apply both axes together so Shift changes do not cause extra paints.
      p_vx0 = cx + (p_vx0 - cx) * sx; p_vx1 = cx + (p_vx1 - cx) * sx;
      p_vy0 = cy + (p_vy0 - cy) * sy; p_vy1 = cy + (p_vy1 - cy) * sy;
      clampView();
      Refresh();
    }

    void onKey(wxKeyEvent& e)
    {
      const double cx = 0.5 * (p_x0 + p_x1), cy = 0.5 * (p_y0 + p_y1);
      switch (e.GetKeyCode()) {
        case WXK_HOME: fitAll(); return;
        case '+': case '=': case WXK_NUMPAD_ADD: zoomAbout(cx, cy, 0.8); return;
        case '-': case WXK_NUMPAD_SUBTRACT: zoomAbout(cx, cy, 1.25); return;
        default: e.Skip();
      }
    }

    void onLeave(wxMouseEvent&)
    {
      if (p_hoverCurve >= 0 && !p_pressed) {
        p_hoverCurve = p_hoverIndex = -1;
        Refresh();
      }
    }

    PlotPalette p_palette;
    std::vector<Curve> p_curves;
    wxString p_title, p_xLabel, p_yLabel;
    XYPlotCanvas *p_leader = 0, *p_follower = 0;   // siblings of one panel
    int p_bottom = 0, p_top = 0;
    wxString p_roPoint, p_roX, p_roXUnit, p_roY, p_roYUnit;
    bool p_showKey, p_showXAxis, p_clipToFrame = false;
    int p_keyMaxRows = 0, p_keyDrawn = 0;
    int p_leftMargin = 0;
    bool p_lockX = false;
    PointHandler p_handler;
    int p_selCurve, p_selIndex, p_hoverCurve, p_hoverIndex;
    int p_refCurve = -1, p_refIndex = -1;
    wxString p_refMeaning;
    wxPoint p_hoverAt;

    //  View: the full data range unless zoomed.  p_x0.. are what the last
    //  paint used, which the mouse maths reads.
    bool   p_zoomed;
    double p_xPad;
    bool   p_xwOn = false;
    double p_xw0 = 0, p_xw1 = 0;
    bool   p_intX = false;
    double p_vx0 = 0, p_vx1 = 1, p_vy0 = 0, p_vy1 = 1;
    double p_x0 = 0, p_x1 = 1, p_y0 = 0, p_y1 = 1;
    wxRect p_plot;
    bool   p_laidOut = false;

    bool p_pressed, p_dragging, p_panning, p_band;
    wxPoint p_pressAt, p_lastPan;
    wxRealPoint p_bandA, p_bandB;
    wxTimer p_wheelTimer;
    double p_wheelX = 0, p_wheelY = 0;
    wxRealPoint p_wheelAnchor;
};

#endif
