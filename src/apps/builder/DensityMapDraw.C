#include <algorithm>
#include <cmath>
#include <functional>

#include <wx/brush.h>
#include <wx/control.h>
#include <wx/bitmap.h>
#include <wx/font.h>
#include <wx/image.h>
#include <wx/pen.h>
#include <wx/gdicmn.h>

#include "DensityMapDraw.H"

using namespace DensityPlane;

namespace {

//  Okabe-Ito blue and vermillion: positive and negative lobes differ in
//  colour AND in line style, so the map survives colour-blindness and a
//  black-and-white printout.
const wxColour POSITIVE(0, 114, 178), NEGATIVE(213, 94, 0);

//  A sign colour shaded by |level|: pale for the outermost contour, full
//  colour for the largest, so a map shows magnitude as well as sign.
wxColour shade(const wxColour& c, size_t k, size_t n)
{
  const double w = n > 1 ? 0.35 + 0.65 * double(k) / (n - 1) : 1.0;
  auto mix = [w](unsigned char v) { return (unsigned char)(255 - w * (255 - v)); };
  return wxColour(mix(c.Red()), mix(c.Green()), mix(c.Blue()));
}

//  viridis, 0 (dark purple) to 0.85 (green-yellow); its bright yellow end
//  is not drawn, it vanishes on white.
wxColour viridis(double t)
{
  static const double stops[5][3] = {
    { 68, 1, 84 }, { 59, 82, 139 }, { 33, 145, 140 }, { 94, 201, 98 },
    { 253, 231, 37 } };
  t = std::max(0.0, std::min(1.0, t));
  const double x = t * 0.85 * 4.0;
  const int i = std::min(3, (int)x);
  const double f = x - i;
  return wxColour((unsigned char)(stops[i][0] + f*(stops[i+1][0] - stops[i][0])),
                  (unsigned char)(stops[i][1] + f*(stops[i+1][1] - stops[i][1])),
                  (unsigned char)(stops[i][2] + f*(stops[i+1][2] - stops[i][2])));
}

wxString levelText(double v)
{
  return wxString::Format("%g", v);
}

//  Blue where density is gained, red where lost, white at zero; t in -1..1.
wxColour diverging(double t)
{
  t = std::max(-1.0, std::min(1.0, t));
  const double w = fabs(t);
  const wxColour& c = t >= 0 ? POSITIVE : NEGATIVE;
  auto mix = [w](unsigned char v) { return (unsigned char)(255 - w * (255 - v)); };
  return wxColour(mix(c.Red()), mix(c.Green()), mix(c.Blue()));
}

//  The name; an atom off the plane also gives its distance from it.
wxString atomLabelText(const Mark& k)
{
  wxString t = wxString::FromUTF8(k.label.c_str());
  if (fabs(k.off) >= 0.3) t += wxString::Format(wxString::FromUTF8(" (%.1f \xC3\x85)"), fabs(k.off));
  return t;
}

//  Named in the picture when within this distance of the plane (A).
const double LABEL_DIST = 1.5;
bool isLabelled(const Mark& k) { return fabs(k.off) <= LABEL_DIST; }
}  // namespace


namespace {

//  Where the map lies in the panel.  A long molecule (Map::slim) is turned so
//  that its long side runs along the panel's, its short side is cropped to
//  what the panel shows, and in an upright panel the legend goes below it.
//  Every other map keeps u across, the whole window and the legend at the right.
struct Geometry
{
  double scale;               // px per A, the same in both directions
  double ox, oy, pw, ph;      // the frame, px
  double u0, u1, v0, v1;      // the part of the window shown, A
  bool turned, below;
  int left, top;

  Geometry(const wxSize& size, const Map& m);
  double x(double u, double v) const
  { return turned ? ox + (v1 - v)*scale : ox + (u - u0)*scale; }
  double y(double u, double v) const
  { return turned ? oy + ph - (u - u0)*scale : oy + ph - (v - v0)*scale; }
  //  A rotation, never a mirror image: v then falls from left to right.
  void at(double px, double py, double& u, double& v) const
  {
    const double a = (px - ox)/scale, b = (oy + ph - py)/scale;
    u = u0 + (turned ? b : a);
    v = turned ? v1 - a : v0 + b;
  }
};

Geometry::Geometry(const wxSize& size, const Map& m)
{
  const bool small = size.y < 300;
  below = m.slim > 0 && size.y > size.x;
  //  The legend gives way before the plot does in a narrow pane.
  left = below ? 50 : 62;
  top = small ? 26 : below ? 28 : 34;
  const int right = below ? 14 : std::max(92, std::min(150, size.x * 3 / 10));
  //  A map with nothing in it gets a strip of its own under the axes for
  //  the explanation, so the text never lies over the plot.
  const bool zero = !(fabs(m.zmax) + fabs(m.zmin) > 0);
  const int bottom = below ? (small ? 66 : 104) : small ? 26 : zero ? 112 : 62;
  const double avail = std::max(50, size.x - left - right);
  const double availH = std::max(50, size.y - top - bottom);
  const double w = (m.nu - 1)*m.step, h = (m.nv - 1)*m.step;
  u0 = m.u0;  u1 = m.u0 + w;  v0 = m.v0;  v1 = m.v0 + h;
  auto fit = [&](double roomU, double roomV) {
    if (!(m.slim > 0)) return std::min(roomU / w, roomV / h);
    return w >= h ? std::min(roomU / w, roomV / (m.slim*w))
                  : std::min(roomV / h, roomU / (m.slim*h));
  };
  const double across = fit(avail, availH), up = fit(availH, avail);
  turned = m.slim > 0 && !m.plane.upright && up > across;
  scale = turned ? up : across;
  if (m.slim > 0) {
    const double roomU = (turned ? availH : avail) / scale;
    const double roomV = (turned ? avail : availH) / scale;
    const double cutU = std::max(0.0, 0.5*(w - roomU)), cutV = std::max(0.0, 0.5*(h - roomV));
    u0 += cutU;  u1 -= cutU;  v0 += cutV;  v1 -= cutV;
  }
  pw = (turned ? v1 - v0 : u1 - u0)*scale;
  ph = (turned ? u1 - u0 : v1 - v0)*scale;
  ox = left + 0.5*(avail - pw);  oy = top + 0.5*(availH - ph);
}

//  1, 2, 5, 10, ... A: the smallest step whose labels, `room` px each, do
//  not touch.
int tickStep(double scale, int room)
{
  for (int decade = 1; decade < 100000; decade *= 10)
    for (int k : { 1, 2, 5 })
      if (k*decade*scale >= room) return k*decade;
  return 1000000;
}

bool isHydrogen(const std::string& label)
{
  return label.size() > 1 && label[0] == 'H' && label[1] >= '0' && label[1] <= '9';
}

}  // namespace

bool densityMapPointAt(const wxSize& size, const Map& m, int px, int py,
                       double& u, double& v)
{
  if (m.nu < 2 || m.nv < 2) return false;
  const Geometry g(size, m);
  if (px < g.ox || px > g.ox + g.pw || py < g.oy || py > g.oy + g.ph) return false;
  g.at(px, py, u, v);
  return true;
}

std::vector<std::string> densityMapLabelled(const DensityPlane::Map& m)
{
  std::vector<std::string> out;
  for (size_t a = 0; a < m.atoms.size(); a++)
    if (isLabelled(m.atoms[a])) out.push_back(m.atoms[a].label);
  return out;
}

//  Orbital: sign picks blue or orange, white at the node, full colour at
//  half the log range and darker towards the innermost level (the book's
//  signed map).  Total and other densities: viridis over the same log range.
wxColour densityMapFillColour(const Map& m, const vector<double>& lv, double z)
{
  const double lo = lv.empty() ? 0 : lv.front(), hi = lv.empty() ? 0 : lv.back();
  const double a = fabs(z);
  if (!(lo > 0) || !(a >= lo)) return *wxWHITE;
  const double t = hi > lo ? std::min(1.0, log(a/lo)/log(hi/lo)) : 1.0;
  if (m.quantity != ORBITAL) return viridis(t);
  const wxColour& c = z >= 0 ? POSITIVE : NEGATIVE;
  auto mix = [&](unsigned char v) {
    const double f = t < 0.5 ? 2*t : 1.0 - 0.45*(2*t - 1);     // 0..1 white to full, then darker
    return (unsigned char)(t < 0.5 ? 255 - f*(255 - v) : f*v);
  };
  return wxColour(mix(c.Red()), mix(c.Green()), mix(c.Blue()));
}

//  Where the atoms' names go.  Atoms behind one another project to one point:
//  their names are stacked.  When names still overlap, or in a long molecule's
//  map, each takes a free place around its atom, heavy atoms first, or is
//  left out.
static void placeAtomLabels(wxDC& dc, const Map& m, const vector<wxPoint>& mark,
                            DensityMapLayout& where)
{
  vector<size_t> named;
  for (size_t a = 0; a < m.atoms.size(); a++)
    if (isLabelled(m.atoms[a])) named.push_back(a);
  auto extent = [&](size_t a) {
    return dc.GetTextExtent(atomLabelText(m.atoms[a]));
  };
  auto hits = [](const wxRect& r, const vector<wxRect>& all) {
    for (const wxRect& o : all) if (r.Intersects(o)) return true;
    return false;
  };
  vector<wxRect> placed;
  bool clash = m.slim > 0;
  for (size_t q = 0; q < named.size() && !clash; q++) {
    const wxPoint& p = mark[named[q]];
    int lx = p.x + 6, ly = p.y - 16;
    for (const wxRect& o : placed)
      if (abs(o.x - lx) < 30 && abs(o.y - ly) < 14) ly = o.y + 14;
    const wxRect r(wxPoint(lx, ly), extent(named[q]));
    //  A line of text is a little higher than its letters.
    clash = hits(wxRect(r).Deflate(0, 2), placed);
    placed.push_back(r);
    where.labelled.push_back(m.atoms[named[q]].label);
  }
  if (!clash) { where.labels = placed; return; }

  where.labelled.clear();
  std::stable_sort(named.begin(), named.end(), [&](size_t a, size_t b) {
    return !isHydrogen(m.atoms[a].label) && isHydrogen(m.atoms[b].label);
  });
  for (size_t a : named) {
    const wxSize e = extent(a);
    const wxPoint p = mark[a];
    const wxPoint tries[] = {
      { p.x + 6, p.y - 16 }, { p.x + 6, p.y - e.y/2 }, { p.x + 6, p.y + 3 },
      { p.x - 6 - e.x, p.y - 16 }, { p.x - 6 - e.x, p.y - e.y/2 }, { p.x - 6 - e.x, p.y + 3 } };
    bool done = false;
    //  First a place that hides no other atom's mark, then any free one.
    for (int pass = 0; pass < 2 && !done; pass++)
      for (const wxPoint& at : tries) {
        const wxRect r(at, e);
        if (!where.frame.Contains(r) || hits(r, where.labels)) continue;
        bool covers = false;
        for (size_t o = 0; o < mark.size() && pass == 0 && !covers; o++)
          covers = o != a && wxRect(r).Inflate(3).Contains(mark[o]);
        if (covers) continue;
        where.labels.push_back(r);
        where.labelled.push_back(m.atoms[a].label);
        done = true;
        break;
      }
  }
}

//  The title without its last parts ("MOs 20-21 added" of "MOs 20-21 added,
//  sum of squares") when the whole of it is too wide.
static wxString titleThatFits(wxDC& dc, wxString title, int room)
{
  while (dc.GetTextExtent(title).x > room) {
    size_t cut = wxString::npos;
    for (const char *sep : { ", ", "  ", " - " }) {
      const size_t at = title.rfind(sep);
      if (at != wxString::npos && at > 0 && (cut == wxString::npos || at > cut))
        cut = at;
    }
    if (cut == wxString::npos) break;
    title.Truncate(cut);
  }
  return title;
}

void paintDensityMap(wxDC& dc, const wxSize& size, bool have,
                     const Map& map, const wxString& message, bool fill,
                     DensityMapLayout *layout)
{
  dc.SetBackground(*wxWHITE_BRUSH);
  dc.Clear();
  dc.SetTextForeground(*wxBLACK);
  if (!have) {
    dc.DrawLabel(message, wxRect(size), wxALIGN_CENTER);
    return;
  }
  const Map& m = map;
  const bool roomy = size.y >= 300;   // axis title and plane text need it
  const Geometry g(size, m);
  const double scale = g.scale, ox = g.ox, oy = g.oy, pw = g.pw, ph = g.ph;
  const int left = g.left;
  DensityMapLayout where;
  where.turned = g.turned;
  where.frame = wxRect(wxRound(ox), wxRound(oy), wxRound(pw), wxRound(ph));

  wxFont base = dc.GetFont();
  wxFont bold = base; bold.SetWeight(wxFONTWEIGHT_BOLD);
  dc.SetFont(bold);
  //  Never into the legend column: the status line carries the full title.
  const int titleRoom = std::max(40, g.below ? size.x - left - 6
                                             : wxRound(ox + pw) + 8 - left);
  where.title = wxControl::Ellipsize(
      titleThatFits(dc, wxString::FromUTF8(m.title.c_str()), titleRoom), dc,
      wxELLIPSIZE_END, titleRoom);
  dc.DrawText(where.title, left, 8);
  dc.SetFont(base);

  //  Frame and Angstrom axes.
  dc.SetPen(wxPen(wxColour(120, 120, 120), 1));
  dc.SetBrush(*wxTRANSPARENT_BRUSH);
  dc.DrawRectangle(wxRound(ox), wxRound(oy), wxRound(pw), wxRound(ph));
  const double left0 = g.turned ? g.v0 : g.u0, left1 = g.turned ? g.v1 : g.u1;
  const double low0 = g.turned ? g.u0 : g.v0, low1 = g.turned ? g.u1 : g.v1;
  int widest = 0;
  for (int t : { (int)ceil(left0), (int)floor(left1) })
    widest = std::max(widest, dc.GetTextExtent(wxString::Format("%d", t)).x);
  const int xStep = tickStep(scale, widest + 4);
  const int yStep = tickStep(scale, dc.GetTextExtent("0").y);
  for (int t = (int)ceil(left0/xStep)*xStep; t <= (int)floor(left1); t += xStep) {
    const int x = wxRound(g.turned ? g.x(0, t) : g.x(t, 0));
    const wxString text = wxString::Format("%d", t);
    const wxRect box(x - 15, wxRound(oy + ph) + 5, 30, 14);
    dc.DrawLine(x, wxRound(oy + ph), x, wxRound(oy + ph) + 4);
    dc.DrawLabel(text, box, wxALIGN_CENTER);
    where.uTicks.push_back(wxRect(dc.GetTextExtent(text)).CentreIn(box));
  }
  for (int t = (int)ceil(low0/yStep)*yStep; t <= (int)floor(low1); t += yStep) {
    const int y = wxRound(g.turned ? g.y(t, 0) : g.y(0, t));
    const wxString text = wxString::Format("%d", t);
    const wxRect box(wxRound(ox) - 30, y - 7, 24, 14);
    dc.DrawLine(wxRound(ox) - 4, y, wxRound(ox), y);
    dc.DrawLabel(text, box, wxALIGN_RIGHT);
    const wxSize e = dc.GetTextExtent(text);
    where.vTicks.push_back(wxRect(box.GetRight() + 1 - e.x, box.y, e.x, e.y));
  }
  //  The unit is on the axes at any size; the long title only when there is room.
  dc.DrawLabel(wxString::FromUTF8("\xC3\x85"), wxRect(wxRound(ox) - 46, wxRound(oy + ph) + 5, 24, 14),
               wxALIGN_RIGHT);
  if (roomy) dc.DrawLabel(wxString::FromUTF8("distance in the plane (\xC3\x85)"),
               wxRect(wxRound(ox), wxRound(oy + ph) + 22, wxRound(pw), 16),
               wxALIGN_CENTER);

  //  Contours, clipped to the frame.
  dc.SetClippingRegion(wxRound(ox), wxRound(oy), wxRound(pw) + 1, wxRound(ph) + 1);
  struct Line { double value; wxColour colour; wxPenStyle style; };
  vector<Line> legend;
  bool scaled = false;
  const vector<double> lv = m.difference ? vector<double>() : mapLevels(m, scaled);
  //  The interpolated value at every screen pixel of the frame.
  auto paintField = [&](const std::function<wxColour(double)>& colourOf) {
    const int w = std::max(1, wxRound(pw)), h = std::max(1, wxRound(ph));
    wxImage img(w, h, false);
    unsigned char *d = img.GetData();
    for (int py = 0; py < h; py++)
      for (int px = 0; px < w; px++) {
        double u, v;
        g.at(ox + px + 0.5, oy + ph - (h - py - 0.5), u, v);
        const double z = m.at(u, v);
        const wxColour c = colourOf(z);
        unsigned char *q = d + 3*((size_t)py*w + px);
        q[0] = c.Red(); q[1] = c.Green(); q[2] = c.Blue();
      }
    dc.DrawBitmap(wxBitmap(img), wxRound(ox), wxRound(oy));
  };
  //  With a fill the lines are neutral grey: a line in the fill's own colour vanishes.
  const bool filled = fill && !m.difference && !lv.empty();
  if (filled) paintField([&](double z) { return densityMapFillColour(m, lv, z); });
  const wxColour ink(70, 70, 70);
  if (m.difference) {
    const double lim = m.colourLimit > 0 ? m.colourLimit : 1.0;
    paintField([&](double z) { return diverging(z/lim); });
  } else if (m.quantity != ORBITAL) {
    for (size_t k = 0; k < lv.size(); k++) {
      Line l = { lv[k], filled ? ink : viridis(lv.size() > 1 ? double(k)/(lv.size()-1) : 0.0), wxPENSTYLE_SOLID };
      legend.push_back(l);
    }
  } else {
    for (size_t k = lv.size(); k-- > 0;) {
      Line l = { lv[k], filled ? ink : shade(POSITIVE, k, lv.size()), wxPENSTYLE_SOLID };
      legend.push_back(l);
    }
    for (size_t k = 0; k < lv.size(); k++) {
      Line l = { -lv[k], filled ? ink : shade(NEGATIVE, k, lv.size()), wxPENSTYLE_SHORT_DASH };
      legend.push_back(l);
    }
  }
  //  The nodes of a wavefunction: where psi changes sign.  Grey but thicker
  //  than the contours: a small inner node (2s) lies among the dense
  //  contours near the nucleus and was lost as a thin grey line.
  const bool nodes = m.quantity == ORBITAL && m.zmax > 0 && m.zmin < 0;
  if (nodes) {
    Line l = { 0.0, wxColour(140, 140, 140), wxPENSTYLE_SOLID };
    legend.push_back(l);
  }
  for (size_t k = 0; k < legend.size(); k++) {
    dc.SetPen(wxPen(legend[k].colour, nodes && k + 1 == legend.size() ? 2 : 1,
                    legend[k].style));
    const vector<Segment> seg = contour(m, legend[k].value);
    const bool nodeLine = nodes && k + 1 == legend.size();
    const double floorZ = 1e-3 * std::max(fabs(m.zmin), fabs(m.zmax));
    for (size_t s = 0; s < seg.size(); s++) {
      //  A basis-set tail changes sign far out where psi is below 0.1 % of
      //  its peak; that is noise, not a node (an exact 2p has no ring).
      if (nodeLine) {
        const int ci = std::max(0, std::min(m.nu - 2, (int)floor(((seg[s].u0 + seg[s].u1)/2 - m.u0)/m.step)));
        const int cj = std::max(0, std::min(m.nv - 2, (int)floor(((seg[s].v0 + seg[s].v1)/2 - m.v0)/m.step)));
        double top = 0;
        for (int dj = 0; dj < 2; dj++)
          for (int di = 0; di < 2; di++)
            top = std::max(top, fabs(m.z[(size_t)(cj + dj)*m.nu + ci + di]));
        if (top < floorZ) continue;
      }
      dc.DrawLine(wxRound(g.x(seg[s].u0, seg[s].v0)), wxRound(g.y(seg[s].u0, seg[s].v0)),
                  wxRound(g.x(seg[s].u1, seg[s].v1)), wxRound(g.y(seg[s].u1, seg[s].v1)));
    }
  }

  //  Atoms: filled when in the plane, open and grey when off it.  Every atom
  //  within LABEL_DIST of the plane is named, so the nuclei can be told
  //  apart in any plane, a screen-parallel one and after an offset included.
  vector<wxPoint> mark(m.atoms.size());
  for (size_t a = 0; a < m.atoms.size(); a++) {
    const Mark& k = m.atoms[a];
    const bool inPlane = fabs(k.off) < 0.3;
    mark[a] = wxPoint(wxRound(g.x(k.u, k.v)), wxRound(g.y(k.u, k.v)));
    dc.SetPen(wxPen(inPlane ? *wxBLACK : wxColour(190, 190, 190), 1));
    dc.SetBrush(inPlane ? wxBrush(*wxBLACK) : wxBrush(wxColour(235, 235, 235)));
    dc.DrawCircle(mark[a], inPlane ? 4 : 3);
    //  The atoms the plane was picked through get a ring and a bold name.
    if (k.defines) {
      dc.SetBrush(*wxTRANSPARENT_BRUSH);
      dc.SetPen(wxPen(*wxBLACK, 1));
      dc.DrawCircle(mark[a], 7);
    }
  }
  placeAtomLabels(dc, m, mark, where);
  for (size_t q = 0; q < where.labels.size(); q++) {
    const size_t a = std::find_if(m.atoms.begin(), m.atoms.end(), [&](const Mark& k) {
      return k.label == where.labelled[q]; }) - m.atoms.begin();
    dc.SetTextForeground(fabs(m.atoms[a].off) < 0.3 ? *wxBLACK : wxColour(110, 110, 110));
    wxFont font = dc.GetFont();
    const wxFont plain = font;
    if (m.atoms[a].defines) dc.SetFont(font.Bold());
    dc.DrawText(atomLabelText(m.atoms[a]), where.labels[q].GetPosition());
    dc.SetFont(plain);
  }
  dc.DestroyClippingRegion();
  const bool zero = !(fabs(m.zmax) + fabs(m.zmin) > 0);
  if (zero && roomy) {
    dc.SetTextForeground(wxColour(80, 80, 80));
    dc.DrawLabel(wxString::FromUTF8("zero in this plane \xE2\x80\x94 a \xCF\x80 orbital is zero on the\n"
                                    "axis or nodal plane: move the plane off it"),
                 wxRect(left, wxRound(oy + ph) + 40, std::max(120, wxRound(ox + pw) - left), 40),
                 wxALIGN_LEFT | wxALIGN_TOP);
    dc.SetTextForeground(*wxBLACK);
  }

  const wxString unit = m.quantity == DENSITY ? wxString::FromUTF8(m.difference ? "\xCE\x94\xCF\x81 / e bohr\xE2\x81\xBB\xC2\xB3" : "e / bohr\xC2\xB3")
                  : m.quantity == ORBITAL_SET ? wxString::FromUTF8("\xCF\x88\xC2\xB2 / bohr\xC2\xB3")
                                     : wxString::FromUTF8("\xCF\x88 / bohr\xE2\x81\xBB\xC2\xB3\xE2\x81\x84\xC2\xB2");
  if (g.below) {
    if (!zero) {
      //  One row of levels under the map, lowest at the left: a sample of each
      //  contour line, or the fill's colour bar, with as many values as fit.
      std::sort(legend.begin(), legend.end(),
                [](const Line& a, const Line& b) { return a.value < b.value; });
      const int y0 = wxRound(oy + ph) + (roomy ? 42 : 22);
      const int x0 = wxRound(ox), w = std::max(1, wxRound(pw));
      struct Text { int x; wxString text; };
      vector<Text> texts;
      wxString note = unit + wxString::Format(", max %.3g", m.zmax);
      if (m.quantity == ORBITAL || m.difference) note += wxString::Format(", min %.3g", m.zmin);
      const bool signedMap = m.quantity == ORBITAL;
      if (m.difference || filled) {
        for (int x = 0; x < w; x++) {
          const double s = w > 1 ? 2.0*x/(w - 1) - 1.0 : 0;       // -1 left .. +1 right
          double z = 0;
          if (filled) {
            z = lv.front()*pow(lv.back()/lv.front(), signedMap ? fabs(s) : (1.0 + s)/2);
            if (signedMap && fabs(s) < 0.02) z = 0;
            else if (signedMap && s < 0) z = -z;
          }
          dc.SetPen(wxPen(m.difference ? diverging(s) : densityMapFillColour(m, lv, z), 1));
          dc.DrawLine(x0 + x, y0, x0 + x, y0 + 10);
        }
        dc.SetPen(wxPen(wxColour(120, 120, 120), 1));
        dc.SetBrush(*wxTRANSPARENT_BRUSH);
        dc.DrawRectangle(x0, y0, w, 11);
        if (m.difference || signedMap) {
          const double end = m.difference ? m.colourLimit : lv.back();
          texts.push_back({ x0, wxString::Format("-%.3g", end) });
          texts.push_back({ x0 + w/2, "0" });
          texts.push_back({ x0 + w, wxString::Format("+%.3g", end) });
          note += m.difference ? "; blue: gain, red: loss" : nodes ? "; grey: node" : "";
        } else {
          for (size_t k = 0; k < lv.size(); k++)
            texts.push_back({ x0 + (int)(lv.size() > 1 ? k*w/(lv.size() - 1) : 0), levelText(lv[k]) });
        }
      } else {
        for (size_t k = 0; k < legend.size(); k++) {
          const double cell = double(w)/legend.size();
          const int xa = x0 + wxRound(k*cell) + 2, xb = x0 + wxRound((k + 1)*cell) - 2;
          dc.SetPen(wxPen(legend[k].colour, 3, legend[k].style));
          dc.DrawLine(xa, y0 + 5, xb, y0 + 5);
          texts.push_back({ (xa + xb)/2, (signedMap && legend[k].value > 0 ? "+" : "") +
                                         levelText(legend[k].value) });
        }
        if (legend.empty()) note = "no level reached; " + note;
      }
      //  Every value, every other one, ...: the first stride that fits.
      vector<wxRect> boxes;
      for (size_t stride = 1; stride <= texts.size(); stride++) {
        boxes.clear();
        bool fits = true;
        for (size_t k = 0; k < texts.size() && fits; k += stride) {
          const wxSize e = dc.GetTextExtent(texts[k].text);
          const int x = std::max(2, std::min(size.x - 2 - e.x, texts[k].x - e.x/2));
          fits = boxes.empty() || x >= boxes.back().GetRight() + 5;
          boxes.push_back(wxRect(wxPoint(x, y0 + 12), e));
        }
        if (!fits) continue;
        dc.SetTextForeground(*wxBLACK);
        for (size_t k = 0; k < boxes.size(); k++)
          dc.DrawText(texts[k*stride].text, boxes[k].GetPosition());
        where.legend = boxes;
        break;
      }
      dc.SetTextForeground(wxColour(80, 80, 80));
      dc.DrawText(wxControl::Ellipsize(note, dc, wxELLIPSIZE_END, size.x - left - 6),
                  left, y0 + 27);
    }
    if (roomy)
      dc.DrawText(wxControl::Ellipsize(wxString::FromUTF8(m.plane.description.c_str()), dc,
                                       wxELLIPSIZE_END, size.x - left - 6), left, size.y - 18);
    if (layout) *layout = where;
    return;
  }

  //  Legend: every drawn level.
  int ly = wxRound(oy);
  const int lx = wxRound(ox + pw) + 16;
  dc.SetBrush(*wxTRANSPARENT_BRUSH);
  dc.SetPen(*wxBLACK_PEN);
  dc.DrawText(unit, lx, ly - 18);
  if (m.difference) {
    //  Colour bar, +limit at the top; the ends saturate.
    const int bh = std::max(60, std::min(wxRound(ph) - 40, 160));
    for (int y = 0; y < bh; y++) {
      dc.SetPen(wxPen(diverging(1.0 - 2.0*y/(bh - 1)), 1));
      dc.DrawLine(lx, ly + y, lx + 20, ly + y);
    }
    dc.SetPen(wxPen(wxColour(120, 120, 120), 1));
    dc.DrawRectangle(lx, ly, 21, bh);
    dc.SetTextForeground(*wxBLACK);
    dc.DrawText(wxString::Format("+%.3g", m.colourLimit), lx + 26, ly - 2);
    dc.DrawText("0", lx + 26, ly + bh/2 - 7);
    dc.DrawText(wxString::Format("-%.3g", m.colourLimit), lx + 26, ly + bh - 14);
    ly += bh + 4;
    dc.SetTextForeground(wxColour(80, 80, 80));
    dc.DrawText("gain: blue, loss: red", lx, ly);
    ly += 17;
  }
  if (filled) {
    //  Log colour bar: signed maps +innermost .. 0 .. -innermost, the
    //  outermost level (below it nothing is coloured) marked beside the middle.
    const bool signedMap = m.quantity == ORBITAL;
    const int bh = std::max(60, std::min(wxRound(ph) - 40, 140));
    const double lo = lv.front(), hi = lv.back();
    for (int y = 0; y < bh; y++) {
      const double s = 1.0 - 2.0*y/(bh - 1);      // +1 top .. -1 bottom
      const double a = signedMap ? fabs(s) : (1.0 + s)/2;
      double z = lo*pow(hi/lo, a);
      if (signedMap && fabs(s) < 0.02) z = 0;
      else if (signedMap && s < 0) z = -z;
      dc.SetPen(wxPen(densityMapFillColour(m, lv, z), 1));
      dc.DrawLine(lx, ly + y, lx + 20, ly + y);
    }
    dc.SetPen(wxPen(wxColour(120, 120, 120), 1));
    dc.DrawRectangle(lx, ly, 21, bh);
    dc.SetTextForeground(*wxBLACK);
    dc.DrawText((signedMap ? "+" : "") + levelText(hi), lx + 26, ly - 2);
    dc.DrawText(signedMap ? "0" : levelText(lo), lx + 26, signedMap ? ly + bh/2 - 7 : ly + bh - 14);
    if (signedMap) dc.DrawText("-" + levelText(hi), lx + 26, ly + bh - 14);
    ly += bh + 4;
    dc.SetTextForeground(wxColour(80, 80, 80));
    dc.DrawText(wxString::Format("log scale, from %s", levelText(lo)), lx, ly);
    ly += 17;
  }
  //  A low panel names some levels, spread over the list with its first and
  //  last, rather than losing the end; the node line is always named.
  const int under = zero ? 0 : m.quantity == ORBITAL ? 42 : 25;
  const int rows = std::max(2, (size.y - ly - under) / 17);
  const int levels = (int)legend.size() - (nodes && !legend.empty() ? 1 : 0);
  const int named = std::min(levels, std::max(2, rows - ((int)legend.size() - levels)));
  int next = 0;   // names drawn so far
  for (int k = 0; k < (int)legend.size(); k++) {
    if (k < levels) {
      const int want = named > 1 ? (next*(levels - 1) + (named - 1)/2) / (named - 1) : 0;
      if (next >= named || k != want) continue;
      next++;
    }
    dc.SetPen(wxPen(legend[k].colour, 2, legend[k].style));
    dc.DrawLine(lx, ly + 8, lx + 26, ly + 8);
    dc.SetTextForeground(*wxBLACK);
    wxString t = k >= levels
        ? wxString::FromUTF8("node (\xCF\x88 = 0)") : levelText(legend[k].value);
    if (m.quantity == ORBITAL && legend[k].value > 0) t = "+" + t;
    dc.DrawText(t, lx + 32, ly);
    where.side.push_back(wxRect(wxPoint(lx + 32, ly), dc.GetTextExtent(t)));
    ly += 17;
  }
  if (legend.empty() && !m.difference) {
    wxString t = zero ? "zero in this plane" : "no level reached";
    //  The column is narrower than this text in a narrow panel.
    if (lx + dc.GetTextExtent(t).x > size.x) t.Replace(zero ? " plane" : " reached", zero ? "\nplane" : "\nreached");
    dc.DrawText(t, lx, ly);
    where.side.push_back(wxRect(wxPoint(lx, ly), dc.GetMultiLineTextExtent(t)));
    ly += t.Contains("\n") ? 34 : 17;
  }
  dc.SetTextForeground(wxColour(80, 80, 80));
  if (!zero) {
    dc.DrawText(wxString::Format("max %.3g", m.zmax), lx, ly + 8);
    if (m.quantity == ORBITAL || m.difference)
      dc.DrawText(wxString::Format("min %.3g", m.zmin), lx, ly + 25);
  }
  if (roomy)
    dc.DrawText(wxString::FromUTF8(m.plane.description.c_str()), left, size.y - 18);
  if (layout) *layout = where;
}
