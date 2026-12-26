// The scatter plot the result windows share (#1373 part 2): points with axes,
// ticks, non-overlapping labels, a hover readout and a pick.
//
// It began inside the QSAR window (#996) and came out when the docking
// comparison needed the same picture. One implementation, so a fix to the
// axes or the labels reaches both and the two cannot drift apart; the bodies
// stay in the header, where they already were, rather than being rewritten
// into a .C in the same move that gives them a second caller.
#ifndef SCATTERPLOT_H
#define SCATTERPLOT_H

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <wx/colour.h>
#include <wx/dcbuffer.h>
#include <wx/font.h>
#include <wx/graphics.h>
#include <wx/panel.h>
#include <wx/settings.h>

namespace plot {
  //  The ink of every result picture, so the windows look like one program.
  extern const wxColour BLUE, RED, ORANGE, INK, GRIDC;
  /// The GUI font, scaled.
  wxFont font(double size = 1.0, bool bold = false);
  /// A tick step of 1, 2 or 5 times a power of ten, about `want` of them.
  double niceStep(double range, int want);
  /// A tick's text with the decimals its step needs.
  std::string tickText(double v, double step);
  inline wxString U(const std::string& s) { return wxString::FromUTF8(s.c_str()); }
}

using std::string;
using std::vector;

class ScatterPlot : public wxPanel
{
public:
  ScatterPlot(wxWindow *parent) : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxSize(440, 420))
  {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    Bind(wxEVT_PAINT, &ScatterPlot::OnPaint, this);
    Bind(wxEVT_MOTION, &ScatterPlot::OnMove, this);
    Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent&) { p_hover = -1; UnsetToolTip(); Refresh(); });
    Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& e) { click(e.GetPosition()); });
  }

  /// Called with the point's name when one is clicked.
  std::function<void(const string&)> onPick;
  /// What one point is, for the legend: molecules here, ligands in a docking
  /// series. A legend that says "molecules" over a table of ligands reads as
  /// a different picture than the one it is.
  string whatPoints = "molecules";
  /// Tick labels of the last paint, for the test hook.
  string xLabels, yLabels;

  /// flags: 0 normal, 1 outside the model limits, 2 kept out of the fit (test set).
  void set(const string& title, const string& xl, const string& yl, const vector<string>& names,
           const vector<double>& x, const vector<double>& y, const vector<int>& flag,
           bool parity, const vector<string>& tips)
  {
    p_title = title; p_xl = xl; p_yl = yl; p_names = names; p_x = x; p_y = y; p_flag = flag;
    p_parity = parity; p_hover = p_sel = -1; p_tips = tips;
    UnsetToolTip();
    Refresh();
  }

  size_t count() const { return p_x.size(); }
  const string& tip(size_t i) const { return p_tips[i]; }
  wxPoint position(size_t i) const
  {
    const Frame f = frame(nullptr);
    return wxPoint((int)std::lround(X(f, p_x[i])), (int)std::lround(Y(f, p_y[i])));
  }
  /// The point within 10 px of `pos`, or -1.
  int hit(wxPoint pos) const
  {
    int best = -1;
    if (p_x.empty() || p_x.size() != p_y.size() || p_tips.size() != p_x.size()) return best;
    const Frame f = frame(nullptr);
    double bd = 100;
    for (size_t i = 0; i < p_x.size(); i++) {
      const double dx = X(f, p_x[i]) - pos.x, dy = Y(f, p_y[i]) - pos.y;
      if (dx * dx + dy * dy < bd) { bd = dx * dx + dy * dy; best = (int)i; }
    }
    return best;
  }
  /// Show the details of the point under `pos` as its tooltip; returns them.
  string hover(wxPoint pos)
  {
    const int i = hit(pos);
    if (i != p_hover) { p_hover = i; Refresh(); }
    if (i < 0) { UnsetToolTip(); return ""; }
    SetToolTip(plot::U(p_tips[i]));
    return p_tips[i];
  }
  int click(wxPoint pos)
  {
    p_sel = hit(pos);
    if (p_sel >= 0 && onPick) onPick(p_names[p_sel]);
    Refresh();
    return p_sel;
  }

private:
  struct Frame { double x0, x1, y0, y1; int l, t, w, h; };

  Frame frame(wxGraphicsContext *gc) const
  {
    Frame f{};
    double x0 = *std::min_element(p_x.begin(), p_x.end()), x1 = *std::max_element(p_x.begin(), p_x.end());
    double y0 = *std::min_element(p_y.begin(), p_y.end()), y1 = *std::max_element(p_y.begin(), p_y.end());
    if (p_parity) { x0 = y0 = std::min(x0, y0); x1 = y1 = std::max(x1, y1); }
    if (x1 - x0 < 1e-12) { x0 -= 1; x1 += 1; }
    if (y1 - y0 < 1e-12) { y0 -= 1; y1 += 1; }
    const double px = 0.06 * (x1 - x0), py = 0.06 * (y1 - y0);
    f.x0 = x0 - px; f.x1 = x1 + px; f.y0 = y0 - py; f.y1 = y1 + py;
    // Ends on tick values, so the axis labels bracket the data and y = x spans the range.
    auto enclose = [](double& lo, double& hi) {
      const double step = plot::niceStep(hi - lo, 6);
      lo = std::floor(lo / step) * step; hi = std::ceil(hi / step) * step;
    };
    enclose(f.x0, f.x1); enclose(f.y0, f.y1);
    if (p_parity) { f.x0 = f.y0 = std::min(f.x0, f.y0); f.x1 = f.y1 = std::max(f.x1, f.y1); }
    const wxSize s = GetClientSize();
    f.l = 58; f.t = 34; f.w = std::max(20, s.x - f.l - 16); f.h = std::max(20, s.y - f.t - 70);
    (void)gc;
    return f;
  }
  double X(const Frame& f, double v) const { return f.l + (v - f.x0) / (f.x1 - f.x0) * f.w; }
  double Y(const Frame& f, double v) const { return f.t + f.h - (v - f.y0) / (f.y1 - f.y0) * f.h; }

  void text(wxGraphicsContext *gc, const string& s, double x, double y, const wxColour& c,
            double size = 1.0, bool bold = false, double angle = 0) const
  {
    gc->SetFont(plot::font(size, bold), c);
    if (angle == 0) gc->DrawText(plot::U(s), x, y); else gc->DrawText(plot::U(s), x, y, angle);
  }
  wxSize extent(wxGraphicsContext *gc, const string& s, double size = 1.0) const
  {
    gc->SetFont(plot::font(size), plot::INK);
    double w, h;
    gc->GetTextExtent(plot::U(s), &w, &h);
    return wxSize((int)std::ceil(w), (int)std::ceil(h));
  }

  void OnPaint(wxPaintEvent&)
  {
    wxAutoBufferedPaintDC dc(this);
    dc.SetBackground(*wxWHITE_BRUSH);
    dc.Clear();
    std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
    if (!gc) return;
    gc->SetAntialiasMode(wxANTIALIAS_DEFAULT);
    text(gc.get(), p_title, 8, 6, plot::INK, 1.1, true);
    if (p_x.empty() || p_x.size() != p_y.size()) return;
    const Frame f = frame(gc.get());
    // Grid and ticks.
    xLabels.clear(); yLabels.clear();
    gc->SetPen(wxPen(plot::GRIDC));
    const double sx = plot::niceStep(f.x1 - f.x0, 6), sy = plot::niceStep(f.y1 - f.y0, 6);
    for (double v = std::ceil(f.x0 / sx) * sx; v <= f.x1; v += sx) {
      gc->StrokeLine(X(f, v), f.t, X(f, v), f.t + f.h);
      const string t = plot::tickText(v, sx);
      xLabels += t + " ";
      text(gc.get(), t, X(f, v) - extent(gc.get(), t).x / 2.0, f.t + f.h + 4, plot::INK, 0.9);
    }
    for (double v = std::ceil(f.y0 / sy) * sy; v <= f.y1; v += sy) {
      gc->StrokeLine(f.l, Y(f, v), f.l + f.w, Y(f, v));
      const string t = plot::tickText(v, sy);
      yLabels += t + " ";
      text(gc.get(), t, f.l - 6 - extent(gc.get(), t, 0.9).x, Y(f, v) - 8, plot::INK, 0.9);
    }
    gc->SetPen(wxPen(wxColour(120, 120, 120)));
    gc->SetBrush(*wxTRANSPARENT_BRUSH);
    gc->DrawRectangle(f.l, f.t, f.w, f.h);
    if (p_parity) {
      gc->SetPen(wxPen(wxColour(150, 150, 150), 1, wxPENSTYLE_SHORT_DASH));
      gc->StrokeLine(X(f, f.x0), Y(f, f.x0), X(f, f.x1), Y(f, f.x1));
    } else {
      gc->SetPen(wxPen(wxColour(170, 170, 170)));
      if (f.x0 < 0 && f.x1 > 0) gc->StrokeLine(X(f, 0), f.t, X(f, 0), f.t + f.h);
      if (f.y0 < 0 && f.y1 > 0) gc->StrokeLine(f.l, Y(f, 0), f.l + f.w, Y(f, 0));
    }
    text(gc.get(), p_xl, f.l + f.w / 2.0 - extent(gc.get(), p_xl).x / 2.0, f.t + f.h + 24, plot::INK);
    text(gc.get(), p_yl, 8, f.t + f.h / 2.0 + extent(gc.get(), p_yl).x / 2.0, plot::INK, 1.0, false,
         M_PI / 2);
    // Points; the labels go in only where they do not overlap one already placed.
    vector<wxRect> placed;
    for (size_t i = 0; i < p_x.size(); i++) {
      const double px = X(f, p_x[i]), py = Y(f, p_y[i]);
      const int fl = p_flag[i];
      gc->SetPen(wxPen(fl == 1 ? plot::ORANGE : fl == 2 ? plot::RED : plot::BLUE, fl == 1 ? 2 : 1));
      gc->SetBrush(fl == 1 ? *wxTRANSPARENT_BRUSH : wxBrush(fl == 2 ? plot::RED : plot::BLUE));
      if (fl == 1) gc->DrawRectangle(px - 4, py - 4, 8, 8);
      else gc->DrawEllipse(px - 3.5, py - 3.5, 7, 7);
      placed.push_back(wxRect((int)px - 4, (int)py - 4, 8, 8));
      if ((int)i == p_sel) {
        gc->SetPen(wxPen(*wxBLACK, 2));
        gc->SetBrush(*wxTRANSPARENT_BRUSH);
        gc->DrawEllipse(px - 8, py - 8, 16, 16);
      }
    }
    for (size_t i = 0; i < p_x.size(); i++) {
      const wxSize e = extent(gc.get(), p_names[i], 0.85);
      const double px = X(f, p_x[i]), py = Y(f, p_y[i]);
      const wxPoint cand[] = {{(int)px + 6, (int)py - e.y / 2}, {(int)px - 6 - e.x, (int)py - e.y / 2},
                              {(int)px - e.x / 2, (int)py - 6 - e.y}, {(int)px - e.x / 2, (int)py + 6}};
      for (const wxPoint& c : cand) {
        wxRect r(c.x, c.y, e.x, e.y);
        if (r.x < f.l || r.GetRight() > f.l + f.w || r.y < f.t || r.GetBottom() > f.t + f.h) continue;
        bool hit = false;
        for (const wxRect& q : placed) if (q.Intersects(r)) { hit = true; break; }
        if (hit) continue;
        placed.push_back(r);
        text(gc.get(), p_names[i], c.x, c.y, plot::INK, 0.85);
        break;
      }
    }
    // Legend.
    int lx = f.l, ly = f.t + f.h + 44;
    auto key = [&](int fl, const string& what) {
      gc->SetPen(wxPen(fl == 1 ? plot::ORANGE : fl == 2 ? plot::RED : plot::BLUE, fl == 1 ? 2 : 1));
      gc->SetBrush(fl == 1 ? *wxTRANSPARENT_BRUSH : wxBrush(fl == 2 ? plot::RED : plot::BLUE));
      if (fl == 1) gc->DrawRectangle(lx, ly + 4, 8, 8); else gc->DrawEllipse(lx, ly + 4, 8, 8);
      text(gc.get(), what, lx + 13, ly, plot::INK, 0.9);
      lx += 13 + extent(gc.get(), what, 0.9).x + 14;
    };
    bool any1 = false, any2 = false;
    for (int fl : p_flag) { any1 |= fl == 1; any2 |= fl == 2; }
    key(0, p_parity ? "fitted " + whatPoints : whatPoints);
    if (any2) key(2, "test set (not in the fit)");
    if (any1) key(1, "outside the model limits (95 %, T\xC2\xB2 or DModX)");
    // Hover readout.
    if (p_hover >= 0 && (size_t)p_hover < p_x.size()) {
      char b[160];
      snprintf(b, sizeof b, "%s: %.4g, %.4g", p_names[p_hover].c_str(), p_x[p_hover], p_y[p_hover]);
      const wxSize e = extent(gc.get(), b);
      double bx = std::min<double>(X(f, p_x[p_hover]) + 10, f.l + f.w - e.x - 8);
      double by = std::max<double>(f.t + 2, Y(f, p_y[p_hover]) - e.y - 10);
      gc->SetPen(wxPen(wxColour(90, 90, 90)));
      gc->SetBrush(wxBrush(wxColour(255, 255, 225)));
      gc->DrawRectangle(bx - 3, by - 2, e.x + 6, e.y + 4);
      text(gc.get(), b, bx, by, plot::INK);
    }
  }

  void OnMove(wxMouseEvent& e)
  {
    hover(e.GetPosition());
  }

  string p_title, p_xl, p_yl;
  vector<string> p_names;
  vector<double> p_x, p_y;
  vector<int> p_flag;
  bool p_parity = false;
  vector<string> p_tips;
  int p_hover = -1, p_sel = -1;
};


#endif
