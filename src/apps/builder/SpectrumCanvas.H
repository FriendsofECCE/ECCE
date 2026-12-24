/**
 * @file
 *
 * The surface an IR / Raman spectrum is drawn on (#214).
 *
 * Draws a VibSpectrum and nothing else: what the sticks are, what the
 * broadening does and which wavenumbers are on screen are decided in
 * tdat/VibSpectrum.H.  Defined entirely inline, like MoDiagramCanvas.H,
 * so tools/spectrum/render can paint the real canvas onto a bitmap and
 * the layout can be looked at without a desktop session.
 */

#ifndef SPECTRUMCANVAS_H_
#define SPECTRUMCANVAS_H_

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <wx/dcbuffer.h>
#include <wx/dcclient.h>
#include <wx/dcmemory.h>
#include <wx/control.h>
#include <wx/image.h>
#include <wx/panel.h>
#include <wx/settings.h>
#include <wx/timer.h>

#include "tdat/VibSpectrum.H"
#include "wxgui/PlotStyle.H"
#include "wxgui/PlotWindow.H"

/** Told when a stick is clicked. */
class SpectrumClickTarget
{
  public:
    virtual ~SpectrumClickTarget() {}
    /** `mode` is the zero-based row of the frequency table. */
    virtual void modeClicked(int mode) = 0;
};

class SpectrumCanvas;

/**
 * What several views of one spectrum share: the model, the zoom, the
 * selected mode.  A canvas made with shareWith() draws and edits the same
 * one, so the docked panel and the pop-out window cannot disagree.
 */
/** What the analysis says about one mode (VibAnalysis), for the readout and
    the strip: the short label and the contributions, largest first. */
struct SpectrumModeNote
{
  std::string label;
  std::string irrep, activity;
  std::vector< std::pair<std::string, double> > parts;   // name, percent
};

struct SpectrumShared
{
  VibSpectrum  spec;
  SpectrumAxis axis;
  bool         showSticks;
  int          selected;
  std::vector<double> highlight;        // per mode, percent in the picked part (#486)
  std::string  highlightLabel;
  std::vector<SpectrumModeNote> notes;   // per mode (table row)
  int          version;                  // bumped when the data is replaced
  std::vector<SpectrumCanvas*> views;
  SpectrumShared() : showSticks(true), selected(-1), version(0) {}
};

class SpectrumCanvas : public wxPanel, public PlotWindow
{
  public:

    SpectrumCanvas(wxWindow *parent)
      //  The layout depends on the size, so a resize must repaint all of
      //  it: wxMSW otherwise invalidates only the newly exposed strip, and
      //  the rest keeps the old layout while hit-testing uses the new one.
      : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                wxWANTS_CHARS | wxFULL_REPAINT_ON_RESIZE),
        p_owner(0), p_palette(SpectrumPalette::system()),
        p_s(new SpectrumShared), p_kindShown(VIB_IR), p_compactBelow(320),
        p_hoverKind(VIB_IR),
        p_hoverMode(-1), p_hoverAt(0, 0), p_pressed(false),
        p_dragging(false), p_panning(false), p_band(false),
        p_bandLo(0), p_bandHi(0), p_cacheValid(false), p_strip(false), p_wheelTimer(this)
    {
      p_s->views.push_back(this);
      SetBackgroundStyle(wxBG_STYLE_PAINT);
      SetMinSize(wxSize(240, 220));
      Bind(wxEVT_PAINT, &SpectrumCanvas::onPaint, this);
      Bind(wxEVT_LEFT_DOWN, &SpectrumCanvas::onLeftDown, this);
      Bind(wxEVT_LEFT_UP, &SpectrumCanvas::onLeftUp, this);
      Bind(wxEVT_LEFT_DCLICK, &SpectrumCanvas::onDoubleClick, this);
      Bind(wxEVT_RIGHT_DOWN, &SpectrumCanvas::onPanDown, this);
      Bind(wxEVT_MIDDLE_DOWN, &SpectrumCanvas::onPanDown, this);
      Bind(wxEVT_RIGHT_UP, &SpectrumCanvas::onPanUp, this);
      Bind(wxEVT_MIDDLE_UP, &SpectrumCanvas::onPanUp, this);
      Bind(wxEVT_MOTION, &SpectrumCanvas::onMotion, this);
      Bind(wxEVT_MOUSEWHEEL, &SpectrumCanvas::onWheel, this);
      Bind(wxEVT_TIMER, &SpectrumCanvas::onWheelFrame, this, p_wheelTimer.GetId());
      Bind(wxEVT_KEY_DOWN, &SpectrumCanvas::onKey, this);
      Bind(wxEVT_LEAVE_WINDOW, &SpectrumCanvas::onLeave, this);
      Bind(wxEVT_MOUSE_CAPTURE_LOST, &SpectrumCanvas::onCaptureLost, this);
    }

    ~SpectrumCanvas()
    {
      std::vector<SpectrumCanvas*>& v = p_s->views;
      v.erase(std::remove(v.begin(), v.end(), this), v.end());
    }

    /** Draw and edit the same model, zoom and selection as `other`. */
    void shareWith(SpectrumCanvas& other)
    {
      std::vector<SpectrumCanvas*>& v = p_s->views;
      v.erase(std::remove(v.begin(), v.end(), this), v.end());
      p_s = other.p_s;
      p_s->views.push_back(this);
      p_cacheValid = false;
      Refresh();
    }

    /** Every view of the shared state repaints. */
    virtual void Refresh(bool erase = true, const wxRect *rect = NULL)
    {
      wxPanel::Refresh(erase, rect);
      for (size_t i = 0; i < p_s->views.size(); i++)
        if (p_s->views[i] != this) p_s->views[i]->wxPanel::Refresh(erase);
    }

    /**
     * Below this canvas height one pane is drawn, with a toggle when there
     * are two, and no envelope axis.  0 means always the full view.
     */
    void setCompactBelow(int height) { p_compactBelow = height; Refresh(); }
    /** Which pane the compact layout shows. */
    void setCompactPane(VibKind kind) { p_kindShown = kind; Refresh(); }
    VibKind compactPane() const { return p_kindShown; }

    void setClickHandler(SpectrumClickTarget *owner) { p_owner = owner; }

    void setPalette(const SpectrumPalette& palette)
    {
      p_palette = palette;
      Refresh();
    }

    /** Replace the data.  Keeps the current FWHM and scale. */
    void setSpectrum(const VibSpectrum& spectrum)
    {
      const double fwhm = p_s->spec.fwhm(), scale = p_s->spec.scale();
      const LineShape shape = p_s->spec.lineShape();
      p_s->spec = spectrum;
      p_s->spec.setFwhm(fwhm);
      p_s->spec.setScale(scale);
      p_s->spec.setLineShape(shape);
      p_s->selected = -1;
      p_s->version++;
      p_hoverMode = -1;
      fitRange();
    }
    const VibSpectrum& spectrum() const { return p_s->spec; }

    void setFwhm(double fwhm)
    {
      p_s->spec.setFwhm(fwhm);
      if (!p_s->axis.zoomed()) fitRange();
      p_cacheValid = false;
      Refresh();
    }
    void setScale(double scale)
    {
      p_s->spec.setScale(scale);
      fitRange();
    }
    void setLineShape(LineShape shape)
    {
      p_s->spec.setLineShape(shape);
      p_cacheValid = false;
      Refresh();
    }

    /** Whether sticks are drawn under the broadened curve. */
    void setShowSticks(bool show) { p_s->showSticks = show; Refresh(); }
    bool showSticks() const { return p_s->showSticks; }

    /** High wavenumbers on the left (the default) or on the right. */
    void setReversed(bool reversed)
    {
      p_s->axis.setReversed(reversed);
      Refresh();
    }
    bool reversed() const { return p_s->axis.reversed(); }

    SpectrumAxis& axis() { return p_s->axis; }
    /** Show [a, b] on the axis (the two Range fields of the panel). */
    void zoomRange(double a, double b)
    { p_s->axis.zoomTo(a, b); p_cacheValid = false; Refresh(); }
    void resetZoom() { p_s->axis.reset(); p_cacheValid = false; Refresh(); }

    /** The mode (table row) drawn highlighted, or -1. */
    void setSelected(int mode) { p_s->selected = mode; Refresh(); }
    int  selected() const { return p_s->selected; }

    const std::vector<double>& highlight() const { return p_s->highlight; }

    /** The analysis of each mode, by table row: the hover shows the label. */
    void setModeNotes(const std::vector<SpectrumModeNote>& notes)
    {
      p_s->notes = notes;
      Refresh();
    }
    /** Draw the selected mode's frequency, label and contributions in a
        strip under the plot (the larger window; the dock has no room). */
    void setStrip(bool on) { p_strip = on; Refresh(); }
    //  The hover box's text for a mode; empty if the mode has no stick.
    std::vector<wxString> readoutLines(VibKind kind, int mode,
                                       bool *imaginary = 0) const
    {
      std::vector<wxString> lines;
      const std::vector<VibStick> s = p_s->spec.sticks(kind);
      const VibStick *at = 0;
      for (size_t i = 0; i < s.size(); i++)
        if (s[i].mode == mode) at = &s[i];
      if (imaginary) *imaginary = at != 0 && at->imaginary;
      if (at == 0) return lines;
      //  Number and position on one line (the irrep is in the strip), then
      //  what the mode is, then the intensities.
      lines.push_back(utf8(p_s->spec.itemWord().c_str()) +
                      wxString::Format(" %d ", at->mode + 1) +
                      wxString::FromUTF8("\xE2\x80\x94 ") +
                      utf8(p_s->spec.positionText(*at).c_str()) +
                      (at->imaginary ? wxString(" (imaginary)") : wxString()));
      if (mode < (int)p_s->notes.size() && !p_s->notes[mode].label.empty())
        lines.push_back(utf8(p_s->notes[mode].label.c_str()));
      for (int k = 0; k < VIB_KINDS; k++) {
        const std::vector<VibStick> ks = p_s->spec.sticks((VibKind)k);
        for (size_t i = 0; i < ks.size(); i++)
          if (ks[i].mode == mode)
            lines.push_back(utf8(p_s->spec.intensityName((VibKind)k).c_str()) +
                            ((p_s->spec.electronic() || p_s->spec.nmr())
                               ? wxString::Format("%.4f", ks[i].intensity) +
                                 (k == VIB_CD ? " " + utf8(p_s->spec.unitLabel(VIB_CD).c_str())
                                              : wxString())
                               : wxString::Format("%.2f ", ks[i].intensity) +
                                 utf8(p_s->spec.unitLabel((VibKind)k).c_str())));
      }
      return lines;
    }

    /** The strip's text lines as last painted, for test hooks. */
    const std::vector<wxString>& stripText() const { return p_stripText; }

    /** Colour the sticks of the modes that lie in a part of the molecule
        (percent per mode, 0-based; below 10 stays plain); `label` names
        the part in the key.  Empty `percent` clears. */
    void setHighlight(const std::vector<double>& percent, const std::string& label)
    {
      p_s->highlight = percent;
      p_s->highlightLabel = percent.empty() ? std::string() : label;
      p_cacheValid = false;
      for (size_t i = 0; i < p_s->views.size(); i++) p_s->views[i]->Refresh();
      Refresh();
    }

    //  For the offscreen render: state that otherwise comes from the mouse.
    void setHover(VibKind kind, int mode, const wxPoint& at)
    {
      p_hoverKind = kind; p_hoverMode = mode; p_hoverAt = at;
    }
    void setBand(double lo, double hi)
    {
      p_band = true; p_bandLo = lo; p_bandHi = hi;
    }

    /** Where a stick was drawn at the last paint; for tests and render. */
    bool stickPosition(VibKind kind, int mode, wxPoint *top) const
    {
      for (size_t i = 0; i < p_hits.size(); i++)
        if (p_hits[i].kind == kind && p_hits[i].mode == mode) {
          *top = wxPoint(p_hits[i].x, p_hits[i].top);
          return true;
        }
      return false;
    }

    void paintOnto(wxDC& dc, const wxSize& size)
    {
      p_hits.clear();
      p_panes.clear();
      dc.SetBackground(wxBrush(p_palette.background));
      dc.Clear();
      dc.SetFont(*wxSMALL_FONT);
      dc.SetTextForeground(p_palette.text);

      std::vector<VibKind> kinds;
      for (int k = 0; k < VIB_KINDS; k++)
        if (p_s->spec.has((VibKind)k)) kinds.push_back((VibKind)k);
      const bool any = !kinds.empty() && !p_s->spec.sticks(kinds[0]).empty();
      if (!any) {
        const wxString msg = wxString::FromUTF8(
            p_s->spec.emptyMessage().c_str());
        dc.SetFont(*wxNORMAL_FONT);
        wxSize e = dc.GetTextExtent(msg);
        dc.DrawText(msg, (size.x - e.x) / 2, (size.y - e.y) / 2);
        return;
      }

      //  A short canvas (the docked panel) shows one pane, chosen with a
      //  toggle, and no envelope axis; the pop-out window shows it all.
      const bool compact = p_compactBelow > 0 && size.y < p_compactBelow;
      //  Stacked IR over Raman is the default; with a second curve or an
      //  experimental spectrum loaded one kind is shown, chosen by the toggle.
      const bool several = p_s->spec.hasExperimental() ||
                           p_s->spec.hasCompare(VIB_IR) ||
                           p_s->spec.hasCompare(VIB_RAMAN) ||
                           p_s->spec.hasCompare(VIB_CD);
      const bool oneKind = compact || several;
      const bool toggle = oneKind && kinds.size() > 1;
      for (wxRect& r : p_toggle) r = wxRect();
      if (toggle) {
        if (!p_s->spec.has(p_kindShown)) p_kindShown = kinds[0];
        kinds.assign(1, p_kindShown);
      }

      const bool envelope = p_s->spec.fwhm() > 0;
      const int ch = dc.GetCharHeight();
      const int gap = ch + 6;

      //  Y scales first: the margins depend on how wide the labels are.
      std::vector<PaneScale> scales;
      for (size_t k = 0; k < kinds.size(); k++)
        scales.push_back(scaleFor(kinds[k], envelope, compact));

      //  The difference B - A (#707) gets a pane of its own under the
      //  plot, same x axis, its own signed y axis.
      const bool diffOn = !compact && !p_s->spec.electronic() && envelope &&
                          p_s->spec.hasCompare(kinds[0]) && p_s->spec.difference();
      double diffTop = 0;
      std::vector<double> diffTicks;
      if (diffOn) {
        for (int i = 0; i <= 600; i++)
          diffTop = std::max(diffTop, std::fabs(p_s->spec.differenceEnvelope(
              kinds[0], p_s->axis.fromFraction(i / 600.0))));
        const SpectrumYAxis ya = niceYAxis(diffTop, 2);
        diffTop = ya.top;
        diffTicks = ya.ticks.values;
        p_diffDecimals = ya.ticks.decimals;
      }
      int leftLabel = 0, rightLabel = 0;
      if (diffOn)
        for (size_t i = 0; i < diffTicks.size(); i++)
          leftLabel = std::max(leftLabel, dc.GetTextExtent(wxString::Format(
              "-%.*f", p_diffDecimals, diffTicks[i])).x);
      for (size_t k = 0; k < scales.size(); k++) {
        leftLabel = std::max(leftLabel, labelWidth(dc, scales[k].left));
        if (scales[k].hasRight)
          rightLabel = std::max(rightLabel, labelWidth(dc, scales[k].right));
      }
      //  The rotated titles are drawn in the larger font.
      dc.SetFont(*wxNORMAL_FONT);
      const int th = dc.GetCharHeight();
      dc.SetFont(*wxSMALL_FONT);
      const int left = th + 16 + leftLabel;
      const int right = scales[0].hasRight ? th + 16 + rightLabel : 14;
      const int top = compact ? 4 : 10;
      const bool imaginary = hasImaginary() && !compact;
      const bool xTitle = !compact || size.y >= 140;
      //  The strip is under everything else, so what it needs is taken off
      //  the plot, never laid over it.
      const int stripH = stripHeight(dc, size.x - left - right);
      const int bottom = (compact
          ? ch + 12 + (xTitle ? ch + 6 : 0)
          : 2 * ch + 20 + (imaginary ? ch + 4 : 0)) +
          (stripH > 0 ? stripH + 10 : 0);

      const int plotW = std::max(40, size.x - left - right);
      const int plotH = size.y - top - bottom;
      const int n = (int)kinds.size();
      const int diffH = diffOn ? std::max(70, plotH / 4) : 0;
      const int mainH = plotH - (diffOn ? diffH + gap : 0);
      const int paneH = std::max(30, (mainH - gap * (n - 1)) / n);

      p_plotLeft = left;
      p_plotWidth = plotW;
      p_keyAvoid = toggle ? toggleWidth(dc) + 6 : 0;
      p_keyRect = wxRect();

      const SpectrumTicks xt = niceTicks(p_s->axis.lo(), p_s->axis.hi(),
                                         std::max(3, plotW / (compact ? 110 : 70)));

      for (int k = 0; k < n; k++) {
        const wxRect pane(left, top + k * (paneH + gap), plotW, paneH);
        p_panes.push_back(pane);
        paintPane(dc, pane, kinds[k], scales[k], xt, k == n - 1 && !diffOn);
      }
      wxRect diffPane;
      if (diffOn) {
        diffPane = wxRect(left, top + plotH - diffH, plotW, diffH);
        paintDiffPane(dc, diffPane, kinds[0], xt, diffTop, diffTicks);
      }

      //  X axis title under the bottom pane.
      const wxRect last = diffOn ? diffPane : p_panes.back();
      const wxString xtitle = wxString::FromUTF8(p_s->spec.xTitle().c_str());
      dc.SetFont(*wxNORMAL_FONT);
      dc.SetTextForeground(p_palette.text);
      wxSize te = dc.GetTextExtent(xtitle);
      if (xTitle)
        dc.DrawText(xtitle, last.x + (last.width - te.x) / 2,
                    last.GetBottom() + ch + (compact ? 6 : 10));
      if (toggle) paintToggle(dc, last);
      if (imaginary) {
        dc.SetFont(*wxSMALL_FONT);
        dc.SetTextForeground(p_palette.imaginary);
        dc.DrawText(wxString::FromUTF8("Imaginary frequencies are drawn at "
                                       "their negative wavenumber."),
                    last.x, last.GetBottom() + 2 * ch + 14);
        dc.SetTextForeground(p_palette.text);
      }

      p_stripText.clear();
      if (stripH > 0)
        paintStrip(dc, wxRect(left, size.y - stripH - 4, plotW, stripH));
      if (p_hoverMode >= 0) paintReadout(dc, size);
    }

    /** What a click at this point does: tell the owner which mode. */
    /** Share of the canvas pixels on screen that differ from a fresh paint
        at the current size: how far what the user sees is from what
        hit-testing uses.  For test hooks; needs the window visible. */
    double screenMismatch()
    {
      Update();
      const wxSize sz = GetClientSize();
      if (sz.x <= 0 || sz.y <= 0) return 1.0;
      wxBitmap screen(sz.x, sz.y, 24), fresh(sz.x, sz.y, 24);
      {
        wxClientDC cdc(this);
        wxMemoryDC m(screen);
        m.Blit(0, 0, sz.x, sz.y, &cdc, 0, 0);
      }
      {
        wxMemoryDC m(fresh);
        paintOnto(m, sz);
      }
      const wxImage a = screen.ConvertToImage(), b = fresh.ConvertToImage();
      const unsigned char *pa = a.GetData(), *pb = b.GetData();
      long differ = 0;
      const long n = (long)sz.x * sz.y;
      for (long i = 0; i < n; i++)
        if (pa[3*i] != pb[3*i] || pa[3*i+1] != pb[3*i+1] ||
            pa[3*i+2] != pb[3*i+2]) differ++;
      return differ / (double)n;
    }

    bool clickAt(const wxPoint& p)
    {
      const Hit *h = hitAt(p);
      if (h == 0 || p_owner == 0) return false;
      p_owner->modeClicked(h->mode);
      return true;
    }

  private:

    //  One y axis: its top, ticks and title.
    struct Axis
    {
      SpectrumYAxis y;
      wxString      title;
    };
    struct PaneScale
    {
      Axis left, right;
      bool hasRight;      // envelope on its own axis, sticks on the left
      bool sticksOnLeft;  // false: the left axis is the envelope's
    };
    struct Hit { VibKind kind; int mode; int x, top, base; };

    static wxString utf8(const char *s) { return wxString::FromUTF8(s); }

    static int labelWidth(wxDC& dc, const Axis& a)
    {
      int w = 0;
      for (size_t i = 0; i < a.y.ticks.values.size(); i++)
        w = std::max(w, dc.GetTextExtent(
            wxString::Format("%.*f", a.y.ticks.decimals,
                             a.y.ticks.values[i])).x);
      return w;
    }

    bool hasImaginary() const
    {
      for (int k = 0; k < VIB_KINDS; k++) {
        const std::vector<VibStick> s = p_s->spec.sticks((VibKind)k);
        for (size_t i = 0; i < s.size(); i++)
          if (s[i].imaginary && s[i].wavenumber >= p_s->axis.lo() &&
              s[i].wavenumber <= p_s->axis.hi()) return true;
      }
      return false;
    }

    void fitRange()
    {
      double lo, hi;
      p_s->spec.defaultRange(&lo, &hi);
      p_s->axis.setMinSpan(p_s->spec.xUnit() == X_EV ? 0.5
                           : p_s->spec.xUnit() == X_NM ? 10.0
                           : p_s->spec.nmr() ? 0.001 : SpectrumAxis::minSpan());
      p_s->axis.setFull(lo, hi);
      p_cacheValid = false;
      p_band = false;
      Refresh();
    }

    //  The y scales follow the visible window, so a band zoomed into is
    //  never a flat line next to a tall one that is off screen.  The
    //  envelope search is the expensive part; it is redone only when the
    //  window or the line changes.
    PaneScale scaleFor(VibKind kind, bool envelope, bool compact)
    {
      const double key[7] = { p_s->axis.lo(), p_s->axis.hi(), p_s->spec.fwhm(),
                              p_s->spec.scale(), (double)p_s->spec.lineShape(),
                              (double)p_s->showSticks, (double)p_s->version };
      if (!p_cacheValid || !std::equal(key, key + 7, p_cacheKey)) {
        std::copy(key, key + 7, p_cacheKey);
        for (int k = 0; k < VIB_KINDS; k++) {
          p_maxStick[k] = p_s->spec.maxStick((VibKind)k, p_s->axis.lo(), p_s->axis.hi());
          p_maxEnv[k] = p_s->spec.maxEnvelope((VibKind)k, p_s->axis.lo(), p_s->axis.hi());
        }
        p_cacheValid = true;
      }
      PaneScale s;
      s.hasRight = envelope && p_s->showSticks && !compact;
      s.sticksOnLeft = !envelope || p_s->showSticks;
      Axis sticks, env;
      sticks.y = niceYAxis(p_maxStick[kind], compact ? 3 : 4);
      sticks.title = utf8(p_s->spec.axisLabel(kind).c_str());
      env.y = niceYAxis(p_maxEnv[kind], compact ? 3 : 4);
      env.title = utf8(p_s->spec.envelopeTitle(kind).c_str());
      if (signedKind(kind)) { mirrorTicks(sticks); mirrorTicks(env); }
      if (s.sticksOnLeft) { s.left = sticks; s.right = env; }
      else { s.left = env; s.right = sticks; }
      return s;
    }

    //  A signed axis runs from -top to top.
    static void mirrorTicks(Axis& a)
    {
      const std::vector<double> up = a.y.ticks.values;
      std::vector<double>& all = a.y.ticks.values;
      all.clear();
      for (size_t i = up.size(); i-- > 1; ) all.push_back(-up[i]);
      all.insert(all.end(), up.begin(), up.end());
    }

    wxColour kindColour(VibKind kind) const
    {
      return kind == VIB_IR ? p_palette.ir
           : kind == VIB_CD ? p_palette.series(3) : p_palette.raman;
    }

    static void drawVerticalText(wxDC& dc, const wxString& text, int cx,
                                 int cy, int maxLength, bool leftSide)
    {
      wxString t = text;
      wxSize e = dc.GetTextExtent(t);
      //  A title longer than the pane would run off its ends; the unit
      //  is the part worth keeping.
      int open = t.Find('(');
      if (e.x > maxLength && open != wxNOT_FOUND) {
        t = t.Mid(open + 1, t.Length() - open - 2);
        e = dc.GetTextExtent(t);
      }
      (void)leftSide;
      if (e.x > maxLength) return;       // no room: better none than overlap
      dc.DrawRotatedText(t, cx, cy + e.x / 2, 90);
    }

    void paintPane(wxDC& dc, const wxRect& pane, VibKind kind,
                   const PaneScale& sc, const SpectrumTicks& xt, bool bottom)
    {
      const int ch = dc.GetCharHeight();
      const wxColour series = kindColour(kind);
      const bool sgn = signedKind(kind);
      auto yAt = [&](double v, double top) { return yOf(pane, v, top, sgn); };
      const int zero = yAt(0, 1);        // where sticks and the fill start
      const bool envelope = p_s->spec.fwhm() > 0;
      const int base = pane.GetBottom();
      const double lo = p_s->axis.lo(), hi = p_s->axis.hi();

      //  Grid and frame.
      dc.SetBrush(*wxTRANSPARENT_BRUSH);
      dc.SetPen(wxPen(p_palette.grid, 1));
      for (size_t i = 0; i < xt.values.size(); i++) {
        const int x = xOf(pane, xt.values[i]);
        dc.DrawLine(x, pane.y, x, base);
      }
      for (size_t i = 1; i < sc.left.y.ticks.values.size(); i++) {
        const int y = yAt(sc.left.y.ticks.values[i], sc.left.y.top);
        dc.DrawLine(pane.x, y, pane.GetRight(), y);
      }

      //  Envelope: filled, then its outline on top of the sticks.
      std::vector<wxPoint> curve;
      const Axis& envAxis = sc.sticksOnLeft ? sc.right : sc.left;
      if (envelope) {
        for (int px = 0; px < pane.width; px++) {
          const double wn = p_s->axis.fromFraction(
              (px + 0.5) / (double)pane.width);
          const double v = p_s->spec.envelope(kind, wn);
          curve.push_back(wxPoint(pane.x + px,
                                  yAt(v, envAxis.y.top)));
        }
        std::vector<wxPoint> poly = curve;
        poly.push_back(wxPoint(pane.GetRight(), zero));
        poly.push_back(wxPoint(pane.x, zero));
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.SetBrush(wxBrush(SpectrumPalette::mix(series, p_palette.background,
                                                 0.78)));
        dc.SetClippingRegion(pane);
        dc.DrawPolygon((int)poly.size(), &poly[0]);
        dc.DestroyClippingRegion();
      }

      //  Band being dragged out.
      if (p_band) {
        const int a = xOf(pane, p_bandLo), b = xOf(pane, p_bandHi);
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.SetBrush(wxBrush(SpectrumPalette::mix(p_palette.text,
                                                 p_palette.background, 0.85)));
        dc.DrawRectangle(std::min(a, b), pane.y, std::abs(a - b) + 1,
                         pane.height);
      }

      //  Sticks are hit-tested wherever they are drawn; they are painted
      //  after the envelope so the fill and its outline never cover them.
      const std::vector<VibStick> sticks = p_s->spec.sticks(kind);
      const bool drawSticks = sc.sticksOnLeft;
      if (sgn) {
        dc.SetPen(wxPen(p_palette.text, 1));
        dc.DrawLine(pane.x, zero, pane.GetRight(), zero);
      }
      dc.SetClippingRegion(pane.x - 3, pane.y - 2, pane.width + 6,
                           pane.height + 4);
      if (envelope && curve.size() > 1) {
        dc.SetPen(wxPen(series, 2));
        dc.DrawLines((int)curve.size(), &curve[0]);
      }
      if (drawSticks) {
        const double top = sc.left.y.top;
        int selX = -1, selY = 0;
        for (size_t i = 0; i < sticks.size(); i++) {
          const VibStick& s = sticks[i];
          if (s.wavenumber < lo || s.wavenumber > hi) continue;
          const int x = xOf(pane, s.wavenumber);
          const int y = yAt(s.intensity, top);
          Hit h = { kind, s.mode, x, y, zero };
          p_hits.push_back(h);
          if (s.mode == p_s->selected) { selX = x; selY = y; continue; }
          const double hl = s.mode >= 0 && s.mode < (int)p_s->highlight.size()
                              ? p_s->highlight[s.mode] : 0.0;
          if (hl >= 10.0 && !s.imaginary) {
            //  Amber, series(4): none of IR, Raman, the second curve, the
            //  imaginary orange or the selected mode's text colour.
            dc.SetPen(wxPen(SpectrumPalette::mix(
                series, p_palette.series(4), std::min(1.0, 0.35 + 0.65*hl/100.0)), 4));
          } else {
            dc.SetPen(wxPen(s.imaginary ? p_palette.imaginary : series, 2));
          }
          dc.DrawLine(x, zero, x, y);
        }
        if (selX >= 0) paintSelection(dc, pane, zero, selX, selY, p_s->selected);
      } else {
        //  Sticks hidden: peaks are still clickable, at their centres.
        for (size_t i = 0; i < sticks.size(); i++) {
          const VibStick& s = sticks[i];
          if (s.wavenumber < lo || s.wavenumber > hi || s.imaginary) continue;
          const int x = xOf(pane, s.wavenumber);
          const int y = yAt(p_s->spec.envelope(kind, s.wavenumber), envAxis.y.top);
          Hit h = { kind, s.mode, x, y, zero };
          p_hits.push_back(h);
          if (s.mode == p_s->selected) paintSelection(dc, pane, zero, x, y, s.mode);
        }
      }
      //  The other calculations (#173, #562), each in its own colour and
      //  dash on the same axes: the curve outline and, with the sticks, thin sticks.  Not
      //  clickable; the table and the mode animation belong to the first.
      for (int n = 0; n < p_s->spec.compareCount(); n++) {
        if (!p_s->spec.hasCompare(kind, n)) continue;
        if (envelope) {
          std::vector<wxPoint> c2;
          for (int px = 0; px < pane.width; px++) {
            const double wn = p_s->axis.fromFraction(
                (px + 0.5) / (double)pane.width);
            c2.push_back(wxPoint(pane.x + px,
                                 yAt(p_s->spec.compareEnvelope(kind, wn, n),
                                     envAxis.y.top)));
          }
          if (c2.size() > 1) {
            dc.SetPen(comparePen(n, 2));
            dc.DrawLines((int)c2.size(), &c2[0]);
          }
        }
        if (drawSticks) {
          const std::vector<VibStick> cs = p_s->spec.compareSticks(kind, n);
          dc.SetPen(comparePen(n, 1));
          for (size_t i = 0; i < cs.size(); i++) {
            if (cs[i].wavenumber < lo || cs[i].wavenumber > hi) continue;
            const int x = xOf(pane, cs[i].wavenumber);
            dc.DrawLine(x, zero, x, yAt(cs[i].intensity, sc.left.y.top));
          }
        }
      }
      //  An experimental curve (#707) on the envelope's axis, and the
      //  difference B - A in a strip of its own at the bottom, zero line
      //  dotted, scaled to its own largest value (named in the label).
      if (envelope && !p_s->spec.electronic() && !sgn) {
        const VibSpectrum& sp = p_s->spec;
        dc.SetFont(*wxSMALL_FONT);
        int labelY = pane.y + 4;
        if (sp.hasExperimental()) {
          const double f = sp.experimentalFactor(kind, lo, hi);
          dc.SetPen(wxPen(p_palette.text, 1, wxPENSTYLE_SHORT_DASH));
          std::vector<wxPoint> run;
          for (int px = 0; px <= pane.width; px++) {
            const double v = sp.experimentalValue(
                p_s->axis.fromFraction((px + 0.5) / (double)pane.width), f);
            if (v == v && px < pane.width)
              run.push_back(wxPoint(pane.x + px, yOf(pane, v, envAxis.y.top)));
            else {
              if (run.size() > 1) dc.DrawLines((int)run.size(), &run[0]);
              run.clear();
            }
          }
          dc.SetTextForeground(p_palette.text);
          dc.DrawText(wxString::FromUTF8(("- - experimental: " + sp.experimentalLabel()).c_str()),
                      pane.x + 6, labelY);
          labelY += dc.GetCharHeight() + 2;
        }
      }
      dc.DestroyClippingRegion();
      if (p_s->spec.hasCompare(kind)) paintKey(dc, pane, series, kind);
      if (!p_s->highlightLabel.empty()) {
        dc.SetFont(*wxSMALL_FONT);
        const wxString t = wxString::Format("highlight: %s (modes with 10 %% or more)",
                                            wxString::FromUTF8(p_s->highlightLabel.c_str()));
        const wxSize e = dc.GetTextExtent(t);
        const int x0 = std::max(pane.x + 4, pane.GetRight() - e.x - 20);
        dc.SetPen(wxPen(p_palette.series(4), 4));
        dc.DrawLine(x0, pane.y + 6 + e.y / 2, x0 + 12, pane.y + 6 + e.y / 2);
        dc.SetTextForeground(p_palette.text);
        dc.DrawText(t, x0 + 16, pane.y + 6);
      }

      //  Frame, ticks and labels.
      dc.SetBrush(*wxTRANSPARENT_BRUSH);
      dc.SetPen(wxPen(p_palette.axis, 1));
      dc.DrawRectangle(pane);
      dc.SetTextForeground(p_palette.text);
      dc.SetFont(*wxSMALL_FONT);
      for (size_t i = 0; i < sc.left.y.ticks.values.size(); i++) {
        const double v = sc.left.y.ticks.values[i];
        const int y = yAt(v, sc.left.y.top);
        dc.DrawLine(pane.x - 4, y, pane.x, y);
        const wxString t = wxString::Format("%.*f", sc.left.y.ticks.decimals, v);
        const wxSize e = dc.GetTextExtent(t);
        dc.DrawText(t, pane.x - 7 - e.x, y - e.y / 2);
      }
      if (sc.hasRight) {
        dc.SetTextForeground(series);
        for (size_t i = 0; i < sc.right.y.ticks.values.size(); i++) {
          const double v = sc.right.y.ticks.values[i];
          const int y = yAt(v, sc.right.y.top);
          dc.SetPen(wxPen(series, 1));
          dc.DrawLine(pane.GetRight(), y, pane.GetRight() + 4, y);
          const wxString t = wxString::Format("%.*f", sc.right.y.ticks.decimals,
                                              v);
          dc.DrawText(t, pane.GetRight() + 7, y - ch / 2);
        }
      }
      for (size_t i = 0; i < xt.values.size(); i++) {
        const int x = xOf(pane, xt.values[i]);
        dc.SetPen(wxPen(p_palette.axis, 1));
        dc.DrawLine(x, base, x, base + 4);
        if (bottom) {
          const wxString t = wxString::Format("%.*f", xt.decimals,
                                              xt.values[i]);
          const wxSize e = dc.GetTextExtent(t);
          dc.SetTextForeground(p_palette.text);
          dc.DrawText(t, x - e.x / 2, base + 6);
        }
      }

      dc.SetFont(*wxNORMAL_FONT);
      dc.SetTextForeground(p_palette.text);
      drawVerticalText(dc, sc.left.title, 6, pane.y + pane.height / 2,
                       pane.height, true);
      if (sc.hasRight) {
        dc.SetTextForeground(series);
        drawVerticalText(dc, sc.right.title,
                         pane.GetRight() + 12 + labelWidthOf(dc, sc.right),
                         pane.y + pane.height / 2, pane.height, false);
      }
      dc.SetFont(*wxSMALL_FONT);
      dc.SetTextForeground(p_palette.text);
    }

    //  B - A (#707): a pane under the plot with a signed y axis and a solid
    //  zero line; it carries the x tick labels.
    void paintDiffPane(wxDC& dc, const wxRect& pane, VibKind kind,
                       const SpectrumTicks& xt, double top,
                       const std::vector<double>& ticks)
    {
      const VibSpectrum& sp = p_s->spec;
      const int mid = pane.y + pane.height / 2;
      const int half = pane.height / 2 - 2;
      auto yAt = [&](double v) {
        return mid - (top > 0 ? (int)std::floor(v / top * half + 0.5) : 0);
      };
      dc.SetBrush(*wxTRANSPARENT_BRUSH);
      dc.SetPen(wxPen(p_palette.grid, 1));
      for (size_t i = 0; i < xt.values.size(); i++) {
        const int x = xOf(pane, xt.values[i]);
        dc.DrawLine(x, pane.y, x, pane.GetBottom());
      }
      dc.SetPen(wxPen(p_palette.axis, 1));
      dc.DrawRectangle(pane);
      dc.SetFont(*wxSMALL_FONT);
      dc.SetTextForeground(p_palette.text);
      for (size_t i = 0; i < ticks.size(); i++)
        for (int sgn = (i == 0 ? 0 : -1); sgn <= 1; sgn += 2) {
          const double v = sgn * ticks[i];
          const int y = yAt(v);
          dc.DrawLine(pane.x - 4, y, pane.x, y);
          const wxString t = wxString::Format("%.*f", p_diffDecimals, v);
          const wxSize e = dc.GetTextExtent(t);
          dc.DrawText(t, pane.x - 7 - e.x, y - e.y / 2);
          if (i == 0) break;
        }
      for (size_t i = 0; i < xt.values.size(); i++) {
        const int x = xOf(pane, xt.values[i]);
        dc.DrawLine(x, pane.GetBottom(), x, pane.GetBottom() + 4);
        const wxString t = wxString::Format("%.*f", xt.decimals, xt.values[i]);
        const wxSize e = dc.GetTextExtent(t);
        dc.DrawText(t, x - e.x / 2, pane.GetBottom() + 6);
      }
      dc.SetClippingRegion(pane);
      dc.SetPen(wxPen(p_palette.text, 1));
      dc.DrawLine(pane.x, mid, pane.GetRight(), mid);
      std::vector<wxPoint> d;
      for (int px = 0; px < pane.width; px++)
        d.push_back(wxPoint(pane.x + px, yAt(sp.differenceEnvelope(kind,
            p_s->axis.fromFraction((px + 0.5) / (double)pane.width)))));
      const wxColour col = kind == VIB_IR ? p_palette.raman : p_palette.ir;
      if (d.size() > 1) {
        dc.SetPen(wxPen(col, 2));
        dc.DrawLines((int)d.size(), &d[0]);
      }
      dc.SetTextForeground(col);
      dc.DrawText(wxString::FromUTF8(("difference: " +
                                      sp.compareLabel(sp.differenceIndex(kind)) +
                                      " minus " + sp.label()).c_str()),
                  pane.x + 6, pane.y + 3);
      dc.DestroyClippingRegion();
      dc.SetFont(*wxNORMAL_FONT);
      dc.SetTextForeground(p_palette.text);
      drawVerticalText(dc, wxString::FromUTF8(
          ("B \xE2\x88\x92 A (" + sp.unitLabel(kind) + " per cm\xE2\x81\xBB\xC2\xB9)").c_str()), 6,
          pane.y + pane.height / 2, pane.height, true);
      dc.SetFont(*wxSMALL_FONT);
    }

    static int labelWidthOf(wxDC& dc, const Axis& a)
    {
      return labelWidth(dc, a);
    }

    //  The selected mode: the stick in the text colour, with its number
    //  above it, so it can be found against the table row.  zero is where
    //  sticks start: not the bottom when a spectrum has both signs.
    void paintSelection(wxDC& dc, const wxRect& pane, int zero, int x, int top,
                        int mode)
    {
      //  A selected mode that is also highlighted keeps the highlight
      //  colour; the number above it marks the selection.
      const bool hl = mode >= 0 && mode < (int)p_s->highlight.size() &&
                      p_s->highlight[mode] >= 10.0;
      dc.SetPen(wxPen(hl ? p_palette.series(4) : p_palette.text, 4));
      dc.DrawLine(x, zero, x, top);
      dc.SetFont(*wxSMALL_FONT);
      dc.SetTextForeground(p_palette.text);
      const wxString t = wxString::Format("%d", mode + 1);
      const wxSize e = dc.GetTextExtent(t);
      dc.DrawText(t, std::min(std::max(x - e.x / 2, pane.x),
                              pane.GetRight() - e.x),
                  std::max(pane.y, top - e.y - 2));
    }

    //  The n-th other calculation's line: hue, lightness and dash all differ,
    //  so the curves are told apart without the colours too.  Not amber
    //  (highlight) or bluish green (Raman).
    wxPen comparePen(int n, int width) const
    {
      static const unsigned char light[4][3] = {
        {185, 40, 40}, {95, 60, 175}, {125, 85, 30}, {90, 90, 90} };
      static const unsigned char dark[4][3] = {
        {255, 115, 105}, {180, 155, 255}, {215, 175, 115}, {190, 190, 190} };
      static const wxPenStyle dash[4] = {
        wxPENSTYLE_LONG_DASH, wxPENSTYLE_DOT_DASH, wxPENSTYLE_SHORT_DASH,
        wxPENSTYLE_DOT };
      if (n <= 0) return wxPen(p_palette.series(2), width);
      const unsigned char *c = (p_palette.dark_ ? dark : light)[(n - 1) % 4];
      return wxPen(wxColour(c[0], c[1], c[2]), width, dash[(n - 1) % 4]);
    }

    //  Which curve is which calculation: a swatch and a name each, at the
    //  top left of the pane.
    void paintKey(wxDC& dc, const wxRect& pane, const wxColour& first,
                  VibKind kind)
    {
      dc.SetFont(*wxSMALL_FONT);
      std::vector<wxString> names(1, wxString::FromUTF8(p_s->spec.label().c_str()));
      std::vector<wxPen> pens(1, wxPen(first, 3));
      for (int n = 0; n < p_s->spec.compareCount(); n++) {
        if (!p_s->spec.hasCompare(kind, n)) continue;
        names.push_back(wxString::FromUTF8(p_s->spec.compareLabel(n).c_str()));
        pens.push_back(comparePen(n, 3));
      }
      const int rows = (int)names.size();
      //  A solid line and at most one other keep the short swatch; a dash
      //  pattern needs a longer one to be told apart.
      const int swatch = rows > 2 ? 34 : 16;
      const int rowH = dc.GetCharHeight() + 2;
      //  Never reach under the IR | Raman switch; a long name is cut short
      //  and the tooltip carries the whole of it.
      const int maxText = std::max(30, pane.width - 12 - 18 - swatch);
      std::vector<wxString> shown(rows);
      int w = 0;
      for (int i = 0; i < rows; i++) {
        shown[i] = wxControl::Ellipsize(names[i], dc, wxELLIPSIZE_END, maxText);
        w = std::max(w, dc.GetTextExtent(shown[i]).x);
      }
      w += 16 + swatch;
      //  At the top right, where the low-wavenumber end is usually bare (the
      //  left held the strongest bands), below the IR | Raman switch and the
      //  highlight line when they occupy that corner.
      const int kx = pane.GetRight() - 6 - w;
      const int ky = pane.y + 4 + (p_keyAvoid > 0 ? dc.GetCharHeight() + 8 : 0) +
                     (p_s->highlightLabel.empty() ? 0 : rowH + 2);
      p_keyRect = wxRect(kx, ky, w, rows * rowH + 6);
      p_keyText = names[0];
      for (int i = 1; i < rows; i++) p_keyText += "\n" + names[i];
      dc.SetPen(wxPen(p_palette.grid, 1));
      dc.SetBrush(wxBrush(SpectrumPalette::mix(p_palette.background,
                                               p_palette.text, 0.03)));
      dc.DrawRectangle(kx, ky, w, rows * rowH + 6);
      for (int i = 0; i < rows; i++) {
        const int y = ky + 3 + i * rowH;
        dc.SetPen(pens[i]);
        dc.DrawLine(kx + 5, y + rowH / 2, kx + 5 + swatch, y + rowH / 2);
        dc.SetTextForeground(p_palette.text);
        dc.DrawText(shown[i], kx + 10 + swatch, y);
      }
    }

    //  IR | Raman, at the top right of the plot: which pane the compact
    //  layout shows.
    int toggleWidth(wxDC& dc)
    {
      dc.SetFont(*wxSMALL_FONT);
      int w = 3;
      for (int k = 0; k < VIB_KINDS; k++)
        if (p_s->spec.has((VibKind)k))
          w += dc.GetTextExtent(utf8(p_s->spec.kindName((VibKind)k).c_str())).x + 12;
      return w;
    }

    void paintToggle(wxDC& dc, const wxRect& pane)
    {
      dc.SetFont(*wxSMALL_FONT);
      const int pad = 6, h = dc.GetCharHeight() + 4;
      int x = pane.GetRight() - 3;
      for (int k = VIB_KINDS - 1; k >= 0; k--) {
        if (!p_s->spec.has((VibKind)k)) continue;
        const wxString name = utf8(p_s->spec.kindName((VibKind)k).c_str());
        const int w = dc.GetTextExtent(name).x + 2 * pad;
        x -= w;
        const wxRect r(x, pane.y + 3, w, h);
        p_toggle[k] = r;
        const wxColour c = kindColour((VibKind)k);
        const bool on = p_kindShown == (VibKind)k;
        dc.SetPen(wxPen(c, 1));
        dc.SetBrush(wxBrush(on ? c : p_palette.background));
        dc.DrawRectangle(r);
        dc.SetTextForeground(on ? p_palette.background : p_palette.text);
        dc.DrawText(name, r.x + pad, r.y + 2);
      }
      dc.SetTextForeground(p_palette.text);
    }

    int xOf(const wxRect& pane, double wn) const
    {
      return pane.x + (int)std::floor(p_s->axis.toFraction(wn) *
                                      (pane.width - 1) + 0.5);
    }

    static int yOf(const wxRect& pane, double v, double top,
                   bool sgn = false)
    {
      if (sgn) {
        const double g = top > 0 ? std::min(1.0, std::max(-1.0, v / top)) : 0.0;
        const int half = (pane.height - 2) / 2;
        return pane.GetBottom() - half - (int)std::floor(g * half + 0.5);
      }
      const double f = top > 0 ? std::min(1.0, std::max(0.0, v / top)) : 0.0;
      return pane.GetBottom() - (int)std::floor(f * (pane.height - 2) + 0.5);
    }

    //  The hover box is set a size under the tick labels.
    static wxFont smallerFont()
    {
      wxFont f(*wxSMALL_FONT);
      f.SetFractionalPointSize(std::max(6.0, f.GetFractionalPointSize() * 0.88));
      return f;
    }

    wxString stripHeading() const
    {
      const int m = p_s->selected;
      if (m < 0) return wxString();
      const std::vector<VibStick> ir = p_s->spec.sticks(VIB_IR);
      const std::vector<VibStick> ra = p_s->spec.sticks(VIB_RAMAN);
      const VibStick *at = nullptr, *atIr = nullptr, *atRa = nullptr;
      for (const VibStick& stick : ir) if (stick.mode == m) atIr = at = &stick;
      for (const VibStick& stick : ra) if (stick.mode == m) {
        atRa = &stick;
        if (!at) at = &stick;
      }
      const std::vector<VibStick> cd = p_s->spec.sticks(VIB_CD);
      const VibStick *atCd = nullptr;
      for (const VibStick& stick : cd) if (stick.mode == m) {
        atCd = &stick;
        if (!at) at = &stick;
      }
      if (!at) return wxString();
      const SpectrumModeNote note = m < (int)p_s->notes.size()
          ? p_s->notes[m] : SpectrumModeNote();
      wxString head = utf8(p_s->spec.itemWord().c_str()) + wxString::Format(" %d", m + 1) +
                      "    " + utf8(p_s->spec.positionText(*at).c_str());
      const std::string sym = at->irrep.empty() ? note.irrep : at->irrep;
      if (!sym.empty()) head += "    " + utf8(sym.c_str());
      if (!note.activity.empty()) head += "    " + utf8(note.activity.c_str());
      if (atIr && !p_s->spec.electronic())
        head += "    IR " + wxString::Format("%.1f ", atIr->intensity) +
                utf8(p_s->spec.unitLabel(VIB_IR).c_str());
      if (atRa && !p_s->spec.electronic())
        head += "    Raman " + wxString::Format("%.1f ", atRa->intensity) +
                utf8(p_s->spec.unitLabel(VIB_RAMAN).c_str());
      if (atCd)
        head += "    " + utf8(p_s->spec.kindName(VIB_CD).c_str()) +
                wxString::Format(" %.1f ", atCd->intensity) +
                utf8(p_s->spec.unitLabel(VIB_CD).c_str());
      if (!note.label.empty()) head += "    " + utf8(note.label.c_str());
      return head;
    }

    //  Measure and draw the same wrapped lines so a narrow window keeps
    //  the complete description and every contribution readable.
    static std::vector<wxString> wrapped(wxDC& dc, wxString text, int width)
    {
      std::vector<wxString> lines;
      width = std::max(1, width);
      while (!text.empty()) {
        size_t end = 0, space = 0;
        while (end < text.length() &&
               dc.GetTextExtent(text.Left(end + 1)).x <= width) {
          if (text[end] == ' ') space = end;
          ++end;
        }
        if (end < text.length() && space > 0) end = space;
        end = std::max(size_t(1), end);
        lines.push_back(text.Left(end));
        text = text.Mid(end).Trim(false);
      }
      return lines;
    }

    std::vector<wxString> contributionLines(wxDC& dc, int width) const
    {
      std::vector<wxString> lines;
      const int m = p_s->selected;
      if (m >= 0 && m < (int)p_s->notes.size())
        for (const auto& part : p_s->notes[m].parts) {
          const auto more = wrapped(dc, utf8(part.first.c_str()) +
                                    wxString::Format("  %.0f %%", part.second), width);
          lines.insert(lines.end(), more.begin(), more.end());
        }
      return lines;
    }

    int stripHeight(wxDC& dc, int width)
    {
      if (!p_strip || stripHeading().empty()) return 0;
      wxFont bold(*wxSMALL_FONT);
      bold.SetWeight(wxFONTWEIGHT_BOLD);
      dc.SetFont(bold);
      const int headRows = wrapped(dc, stripHeading(), width - 24).size();
      dc.SetFont(*wxSMALL_FONT);
      const int rows = contributionLines(dc, width - 24).size();
      return 10 + (headRows + rows) * (dc.GetCharHeight() + 2);
    }

    void paintStrip(wxDC& dc, const wxRect& box)
    {
      dc.SetPen(wxPen(p_palette.axis, 1));
      dc.SetBrush(wxBrush(p_palette.box));
      dc.DrawRoundedRectangle(box, 4);
      wxFont bold(*wxSMALL_FONT);
      bold.SetWeight(wxFONTWEIGHT_BOLD);
      dc.SetTextForeground(p_palette.text);
      dc.SetFont(bold);
      int y = box.y + 5;
      for (const auto& line : wrapped(dc, stripHeading(), box.width - 24)) {
        dc.DrawText(line, box.x + 12, y);
        y += dc.GetCharHeight() + 2;
      }
      p_stripText.push_back(stripHeading());
      dc.SetFont(*wxSMALL_FONT);
      for (const auto& line : contributionLines(dc, box.width - 24)) {
        dc.DrawText(line, box.x + 12, y);
        y += dc.GetCharHeight() + 2;
      }
      const int m = p_s->selected;
      if (m >= 0 && m < (int)p_s->notes.size())
        for (const auto& part : p_s->notes[m].parts)
          p_stripText.push_back(utf8(part.first.c_str()) +
                               wxString::Format("  %.0f %%", part.second));
    }

    void paintReadout(wxDC& dc, const wxSize& size)
    {
      bool imaginary = false;
      const std::vector<wxString> lines = readoutLines(p_hoverKind, p_hoverMode, &imaginary);
      if (lines.empty()) return;
      dc.SetFont(smallerFont());
      int w = 0;
      const int ch = dc.GetCharHeight();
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
      dc.SetTextForeground(imaginary ? p_palette.imaginary : p_palette.text);
      for (size_t i = 0; i < lines.size(); i++)
        dc.DrawText(lines[i], x + 6, y + 4 + (int)i * (ch + 1));
      dc.SetTextForeground(p_palette.text);
    }

    // ---- mouse ----------------------------------------------------------

    void onPaint(wxPaintEvent&)
    {
      wxAutoBufferedPaintDC dc(this);
      paintOnto(dc, GetClientSize());
    }

    //  The pane under a point, or -1.
    int paneAt(const wxPoint& p) const
    {
      for (size_t i = 0; i < p_panes.size(); i++)
        if (p_panes[i].Contains(p)) return (int)i;
      return -1;
    }

    //  Nearest stick within a few pixels of the pointer, in the pane it
    //  is over.  Distance to the drawn line, so the top of a tall stick
    //  and a short one are equally easy to find.
    const Hit *hitAt(const wxPoint& p) const
    {
      const Hit *best = 0;
      double bestD = 8.0;
      const int pane = paneAt(wxPoint(std::max(p_plotLeft,
                          std::min(p.x, p_plotLeft + p_plotWidth - 1)), p.y));
      if (pane < 0) return 0;
      for (size_t i = 0; i < p_hits.size(); i++) {
        const Hit& h = p_hits[i];
        if (!p_panes[pane].Contains(wxPoint(h.x, h.base))) continue;
        const double dx = p.x - h.x;
        const int up = std::min(h.top, h.base), down = std::max(h.top, h.base);
        const double dy = p.y < up ? up - p.y : (p.y > down ? p.y - down : 0);
        const double d = std::sqrt(dx * dx + dy * dy);
        if (d < bestD) { bestD = d; best = &h; }
      }
      return best;
    }

    double wavenumberAt(int px) const
    {
      const double f = p_plotWidth > 1
          ? (px - p_plotLeft) / (double)(p_plotWidth - 1) : 0.5;
      return p_s->axis.fromFraction(std::min(1.0, std::max(0.0, f)));
    }

    void onLeftDown(wxMouseEvent& e)
    {
      SetFocus();
      for (int k = 0; k < VIB_KINDS; k++)
        if (p_toggle[k].Contains(e.GetPosition())) {
          p_kindShown = (VibKind)k;
          Refresh();
          return;
        }
      if (paneAt(e.GetPosition()) < 0) return;
      p_pressed = true;
      p_dragging = false;
      p_pressAt = e.GetPosition();
      if (!HasCapture()) CaptureMouse();
    }

    void onMotion(wxMouseEvent& e)
    {
      const wxPoint p = e.GetPosition();
      if (p_panning) {
        const double was = wavenumberAt(p_lastPan.x), now = wavenumberAt(p.x);
        p_s->axis.pan(was - now);
        p_lastPan = p;
        p_cacheValid = false;
        Refresh();
        return;
      }
      if (p_pressed && e.LeftIsDown()) {
        if (!p_dragging && std::abs(p.x - p_pressAt.x) > 4) p_dragging = true;
        if (p_dragging) {
          p_band = true;
          p_bandLo = wavenumberAt(p_pressAt.x);
          p_bandHi = wavenumberAt(p.x);
          Refresh();
        }
        return;
      }
      if (p_keyRect.Contains(p) && p_keyText != GetToolTipText())
        SetToolTip(p_keyText);
      else if (!p_keyRect.Contains(p) && !GetToolTipText().empty())
        UnsetToolTip();
      const Hit *h = hitAt(p);
      const int mode = h ? h->mode : -1;
      if (mode != p_hoverMode || h) {
        p_hoverMode = mode;
        if (h) p_hoverKind = h->kind;
        p_hoverAt = p;
        Refresh();
      }
      SetCursor(h ? wxCursor(wxCURSOR_HAND) : wxNullCursor);
    }

    void onLeftUp(wxMouseEvent& e)
    {
      if (!p_pressed) return;
      p_pressed = false;
      if (HasCapture()) ReleaseMouse();
      if (p_dragging) {
        p_dragging = false;
        p_band = false;
        if (std::abs(e.GetPosition().x - p_pressAt.x) >= 6) {
          p_s->axis.zoomTo(wavenumberAt(p_pressAt.x),
                        wavenumberAt(e.GetPosition().x));
          p_cacheValid = false;
        }
        Refresh();
        return;
      }
      clickAt(e.GetPosition());
    }

    void onDoubleClick(wxMouseEvent& e)
    {
      if (paneAt(e.GetPosition()) >= 0 && hitAt(e.GetPosition()) == 0)
        resetZoom();
    }

    void onPanDown(wxMouseEvent& e)
    {
      if (paneAt(e.GetPosition()) < 0) return;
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
      p_panning = false;
      p_pressed = false;
      p_dragging = false;
      p_band = false;
      Refresh();
    }

    void onWheel(wxMouseEvent& e)
    {
      if (e.GetWheelAxis() == wxMOUSE_WHEEL_HORIZONTAL || e.GetWheelRotation() == 0)
        return;
      const int delta = e.GetWheelDelta() > 0 ? e.GetWheelDelta() : 120;
      const double notches = e.GetWheelRotation() / (double)delta;
      if (!p_wheelTimer.IsRunning()) {
        p_wheelAnchor = wavenumberAt(e.GetX());
        p_wheelTimer.StartOnce(16);
      }
      if (e.ShiftDown()) p_wheelPan += notches;
      else p_wheelZoom += notches;
    }

    void onWheelFrame(wxTimerEvent&)
    {
      const double zoom = p_wheelZoom, pan = p_wheelPan;
      p_wheelZoom = p_wheelPan = 0;
      p_s->axis.zoomAbout(p_wheelAnchor, std::pow(0.8, zoom));
      p_s->axis.pan(-pan * 0.1 * p_s->axis.span() *
                   (p_s->axis.reversed() ? -1 : 1));
      p_cacheValid = false;
      Refresh();
    }

    void onKey(wxKeyEvent& e)
    {
      const double step = 0.1 * p_s->axis.span() * (p_s->axis.reversed() ? 1 : -1);
      const double mid = 0.5 * (p_s->axis.lo() + p_s->axis.hi());
      switch (e.GetKeyCode()) {
        case WXK_HOME:  resetZoom(); return;
        case WXK_LEFT:  p_s->axis.pan(step); break;
        case WXK_RIGHT: p_s->axis.pan(-step); break;
        case '+': case '=': case WXK_NUMPAD_ADD:
          p_s->axis.zoomAbout(mid, 0.8); break;
        case '-': case WXK_NUMPAD_SUBTRACT:
          p_s->axis.zoomAbout(mid, 1.25); break;
        default: e.Skip(); return;
      }
      p_cacheValid = false;
      Refresh();
    }

    void onLeave(wxMouseEvent&)
    {
      if (p_hoverMode >= 0 && !p_pressed) {
        p_hoverMode = -1;
        Refresh();
      }
    }

    SpectrumClickTarget *p_owner;
    SpectrumPalette p_palette;
    std::shared_ptr<SpectrumShared> p_s;   // model, zoom, selection: shared
    VibKind         p_kindShown;           // the one pane in compact layout
    int             p_compactBelow;
    wxRect          p_toggle[VIB_KINDS];
    int             p_keyAvoid = 0;        // width the key leaves to the switch
    wxRect          p_keyRect;
    wxString        p_keyText;
    VibKind         p_hoverKind;
    int             p_hoverMode;
    wxPoint         p_hoverAt;
    int             p_diffDecimals = 1;
    bool            p_pressed, p_dragging, p_panning, p_band;
    wxPoint         p_pressAt, p_lastPan;
    double          p_bandLo, p_bandHi;

    std::vector<Hit>    p_hits;
    std::vector<wxRect> p_panes;
    int p_plotLeft = 0, p_plotWidth = 1;

    bool   p_cacheValid;
    bool   p_strip;
    std::vector<wxString> p_stripText;
    double p_cacheKey[7];
    double p_maxStick[VIB_KINDS], p_maxEnv[VIB_KINDS];
    wxTimer p_wheelTimer;
    double p_wheelZoom = 0, p_wheelPan = 0, p_wheelAnchor = 0;
};

#endif
