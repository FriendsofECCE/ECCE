#include "FragOrbDiagram.H"
#include "MoLabelRows.H"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

#include <wx/dc.h>
#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>
#include <wx/dcmemory.h>

using std::string;
using std::vector;

namespace {

const char *MINUS = "\xE2\x88\x92";
const char *NDASH = "\xE2\x80\x93";
const int BAR_H = 5;
const int FO_W = 56, MO_W = 90;
const int LANE = 14;             // between a bar and its label, for the leader

string fmt(const char *f, double v)
{
  char b[64];
  snprintf(b, sizeof b, f, v);
  return b;
}

// A number with a real minus sign and no "-0.0".
string num(double v, const char *f = "%.3f")
{
  string s = fmt(f, v);
  if (s[0] == '-') {
    if (s.find_first_not_of("-0.") == string::npos) return s.substr(1);
    s = MINUS + s.substr(1);
  }
  return s;
}

string signedNum(double v, const char *f = "%.4f")
{
  const string s = num(v, f);
  return s.compare(0, 3, MINUS) == 0 ? s : "+" + s;
}

wxString wx(const string& s) { return wxString::FromUTF8(s.c_str()); }

string range(const vector<int>& n)
{
  if (n.empty()) return "";
  if (n.size() == 1) return std::to_string(n[0]);
  return std::to_string(n.front()) + NDASH + std::to_string(n.back());
}

string fragName(const FragDiagramResult& d, int f)
{
  return f >= 0 && f < (int)d.fragments.size() ? d.fragments[f] : "?";
}

}  // namespace

string fragIrrep(const string& ir)
{
  if (ir.empty()) return "?";
  // the count stays, digits after the letter are subscripts, primes are primes
  string o;
  bool letter = false;
  for (char c : ir) {
    if (c >= 'a' && c <= 'z') letter = true;
    if (letter && c >= '0' && c <= '9') o += string("\xE2\x82") + (char)(0x80 + (c - '0'));
    else if (c == '\'') o += "\xE2\x80\xB2";
    else if (c == '"') o += "\xE2\x80\xB3";
    else o += c;
  }
  return o;
}

namespace {

// Subscript runs in a label, drawn smaller and lower as the Builder's MO
// diagram sets them (MoDiagramCanvas::splitLabel): order and parity, t2g.
const char SUB_ON = '\x01', SUB_OFF = '\x02';

string irrepMarkup(const string& ir)
{
  if (ir.empty()) return "?";
  string o;
  size_t i = 0;
  while (i < ir.size() && isdigit((unsigned char)ir[i])) o += ir[i++];
  if (i < ir.size()) o += ir[i++];
  string sub;
  while (i < ir.size() && (isdigit((unsigned char)ir[i]) || ir[i] == 'g' || ir[i] == 'u')) sub += ir[i++];
  if (!sub.empty()) o += SUB_ON + sub + SUB_OFF;
  for (; i < ir.size(); i++)
    o += ir[i] == '\'' ? "\xE2\x80\xB2" : ir[i] == '"' ? "\xE2\x80\xB3" : string(1, ir[i]);
  return o;
}

string stripMarkup(const string& s)
{
  string o;
  for (char c : s) if (c != SUB_ON && c != SUB_OFF) o += c;
  return o;
}

wxFont subFont(const wxFont& f)
{
  wxFont g = f;
  g.SetPointSize(std::max(6, f.GetPointSize() - 2));
  return g;
}

// Pieces of a label: (text, subscript?)
vector<std::pair<string, bool> > pieces(const string& s)
{
  vector<std::pair<string, bool> > out(1, std::make_pair(string(), false));
  for (char c : s) {
    if (c == SUB_ON || c == SUB_OFF) { out.push_back(std::make_pair(string(), c == SUB_ON)); continue; }
    out.back().first += c;
  }
  return out;
}

wxSize richExtent(wxDC& dc, const string& s, const wxFont& f)
{
  if (s.find(SUB_ON) == string::npos) { dc.SetFont(f); return dc.GetTextExtent(wx(s)); }
  int w = 0, h = 0;
  bool sub = false;
  for (const auto& p : pieces(s)) {
    if (p.first.empty()) continue;
    dc.SetFont(p.second ? subFont(f) : f);
    const wxSize e = dc.GetTextExtent(wx(p.first));
    w += e.x;
    if (!p.second) h = std::max(h, e.y);
    sub = sub || p.second;
  }
  dc.SetFont(f);
  return wxSize(w, h + (sub ? 3 : 0));
}

void drawRich(wxDC& dc, const string& s, int x, int y, const wxFont& f)
{
  dc.SetFont(f);
  const int base = dc.GetTextExtent("Ag").y;
  for (const auto& p : pieces(s)) {
    if (p.first.empty()) continue;
    dc.SetFont(p.second ? subFont(f) : f);
    const wxSize e = dc.GetTextExtent(wx(p.first));
    dc.DrawText(wx(p.first), x, p.second ? y + base - e.y + 3 : y);
    x += e.x;
  }
  dc.SetFont(f);
}

string levelLabel(const FragDiagramResult& d, const FragDiagramChannel& ch, const FragDiagramLevel& l)
{
  // Without a point group every level would read "?" (the notes say why there
  // is none), and in C1 "62a" only repeats the number.
  const size_t g = size_t(l.fragment + 1);
  const bool symbols = g < d.groups.size() && !d.groups[g].empty() && d.groups[g] != "C1";
  const string sym = !l.shell.empty() ? l.shell + " " : !symbols ? "" : irrepMarkup(l.irrep) + " ";
  if (l.fragment >= 0) return sym + "FO " + range(l.numbers) + " " + l.position;
  string s = sym + "MO " + range(l.numbers);
  if (l.position == "HOMO" || l.position == "LUMO") s += " " + l.position;
  if (l.kind == "bonding" || l.kind == "antibonding") {
    double first = 0;
    for (const FragDiagramLine& ln : ch.lines)
      if (ln.mo == l.id && ln.fragment == 0) first += ln.share;
    if (l.position == "HOMO" || l.position == "LUMO") s += ",";
    s += " " + l.kind;
    // A Mulliken share can exceed 100 %: no composition to read off.
    if (first > 0 && first <= 1) s += ", " + fmt("%.0f %% ", 100 * first) + fragName(d, 0);
  }
  else if (l.kind == "fragment" && !l.fragments.empty()) s += " " + fragName(d, l.fragments[0]);
  return s;
}

string elide(wxDC& dc, const string& s, int maxw)
{
  if (dc.GetTextExtent(wx(s)).x <= maxw) return s;
  string t = s;
  while (!t.empty()) {
    while (!t.empty() && (t.back() & 0xC0) == 0x80) t.pop_back();
    if (!t.empty()) t.pop_back();
    if (dc.GetTextExtent(wx(t + "\xE2\x80\xA6")).x <= maxw) return t + "\xE2\x80\xA6";
  }
  return "\xE2\x80\xA6";
}

// Words onto lines no wider than maxw.
vector<string> wrap(wxDC& dc, const string& s, int maxw)
{
  vector<string> out;
  string line, word;
  auto flush = [&]() {
    if (word.empty()) return;
    const string t = line.empty() ? word : line + " " + word;
    if (!line.empty() && dc.GetTextExtent(wx(t)).x > maxw) { out.push_back(line); line = word; }
    else line = t;
    word.clear();
  };
  for (char c : s) {
    if (c == ' ') flush();
    else word += c;
  }
  flush();
  if (!line.empty()) out.push_back(line);
  for (string& l : out) l = elide(dc, l, maxw);
  return out;
}

wxFont smallFont()
{
  wxFont f = *wxNORMAL_FONT;
  f.SetPointSize(std::max(7, f.GetPointSize() - 1));
  return f;
}

// Energy axis: shortened where nothing is drawn for more than breakEv, but
// never between the HOMO and LUMO levels, whose gap is the frontier.
struct Axis
{
  struct Part { double lo, hi; int bottom, top; };
  vector<Part> parts;
  double scale = 1;   // px per eV
  double y(double e) const
  {
    for (const Part& p : parts)
      if (e >= p.lo - 1e-9 && e <= p.hi + 1e-9) return p.bottom - (e - p.lo) * scale;
    return parts.empty() ? 0 : parts.front().bottom;
  }
};

Axis makeAxis(vector<double> e, double homo, double lumo, bool frontier, double breakEv,
              int bottom, int top, int breakPx)
{
  Axis a;
  std::sort(e.begin(), e.end());
  const double pad = 0.4;
  vector<std::pair<double, double> > runs;
  for (size_t i = 0; i < e.size(); i++) {
    const bool inGap = frontier && e[i - (i ? 1 : 0)] >= homo - 1e-6 && e[i] <= lumo + 1e-6;
    if (i == 0 || (e[i] - e[i - 1] > breakEv && !inGap)) runs.push_back({e[i], e[i]});
    else runs.back().second = e[i];
  }
  double span = 0;
  for (auto& r : runs) { r.first -= pad; r.second += pad; span += r.second - r.first; }
  const int nb = (int)runs.size() - 1;
  a.scale = std::max(1.0, (bottom - top - nb * breakPx) / std::max(span, 0.1));
  double y = bottom;
  for (const auto& r : runs) {
    Axis::Part p;
    p.lo = r.first;
    p.hi = r.second;
    p.bottom = (int)std::lround(y);
    y -= (r.second - r.first) * a.scale;
    p.top = (int)std::lround(y);
    y -= breakPx;
    a.parts.push_back(p);
  }
  return a;
}

}  // namespace


int FragDiagramLayout::levelAt(const wxPoint& p) const
{
  for (const auto& h : hits)
    if (h.first.Contains(p)) return h.second;
  return -1;
}


string FragDiagramLayout::dump(const FragDiagramResult& d) const
{
  string o = "size " + std::to_string(size.x) + " " + std::to_string(size.y) + "\n";
  for (const Text& t : texts)
    o += "text " + std::to_string(t.r.x) + " " + std::to_string(t.r.y) + " " +
         std::to_string(t.r.width) + " " + std::to_string(t.r.height) + " " + t.what + ": " +
         stripMarkup(t.text) + "\n";
  for (const Seg& s : segs)
    o += "seg " + fmt("%.1f", s.x1) + " " + fmt("%.1f", s.y1) + " " + fmt("%.1f", s.x2) + " " +
         fmt("%.1f", s.y2) + " " + std::to_string(s.width) + " " + s.what + "\n";
  if (channel < d.channels.size()) {
    const FragDiagramChannel& ch = d.channels[channel];
    vector<int> drawn;
    for (const Bar& b : bars)
      if (std::find(drawn.begin(), drawn.end(), b.level) == drawn.end()) drawn.push_back(b.level);
    std::sort(drawn.begin(), drawn.end());
    for (int id : drawn) {
      const FragDiagramLevel& l = ch.levels[id];
      string n;
      for (size_t i = 0; i < l.numbers.size(); i++) n += (i ? "," : "") + std::to_string(l.numbers[i]);
      int nb = 0;
      for (const Bar& b : bars) nb += b.level == id;
      o += "level " + std::to_string(id) + " " + std::to_string(l.column) + " " +
           std::to_string(l.fragment) + " " + fmt("%.6f", l.energy) + " " + n + " bars=" +
           std::to_string(nb) + "\n";
    }
    for (const Seg& s : segs)
      if (s.what.compare(0, 5, "line ") == 0) o += s.what + "\n";
  }
  if (!placed) o += "unplaced\n";
  return o;
}


static vector<string> footNotes(const FragDiagramChannel& ch)
{
  vector<string> t(1, "Bars: one per orbital; filled occupied, open empty, half filled singly occupied. "
                      "Line width: share under 25 %, 25" + string(NDASH) + "50 %, 50 % or more.");
  t.insert(t.end(), ch.notes.begin(), ch.notes.end());
  return t;
}


string fragDiagramNotes(const FragDiagramResult& d, size_t channel)
{
  if (!d.ok || channel >= d.channels.size()) return "";
  string t;
  for (const string& n : footNotes(d.channels[channel])) t += (t.empty() ? "" : "\n\n") + n;
  return t;
}


FragDiagramLayout layoutFragDiagram(wxDC& dc, const FragDiagramResult& d, size_t channel,
                                    const FragDiagramView& v, const wxSize& size,
                                    const PlotPalette& pal)
{
  FragDiagramLayout L;
  L.size = size;
  L.channel = (int)channel;
  if (!d.ok || channel >= d.channels.size()) return L;
  const FragDiagramChannel& ch = d.channels[channel];
  const wxFont normal = *wxNORMAL_FONT, small = smallFont();
  auto ext = [&](const string& s, bool sm) { return richExtent(dc, s, sm ? small : normal); };
  const int lh = ext("Ag", false).y, sh = ext("Ag", true).y;
  const double maxOcc = d.channels.size() > 1 ? 1.0 : 2.0;
  const size_t nf = d.fragments.size();

  // Fixed texts.
  string head = v.heading.empty() ? "" : v.heading + ", ";
  head += (d.method == "scpa" ? "SCPA" : "Mulliken") + string(" shares; a line for a share of ") +
          fmt("%.0f", 100 * d.threshold) + " % or more";
  if (d.channels.size() > 1) head += ch.spin ? "; \xCE\xB2 orbitals" : "; \xCE\xB1 orbitals";
  string gap;
  if (ch.homo >= 0 && ch.lumo >= 0)
    gap = "HOMO" + string(NDASH) + "LUMO orbital-energy gap " + num(ch.gap, "%.2f") + " eV (MO " +
          range(ch.levels[ch.homo].numbers) + " to MO " + range(ch.levels[ch.lumo].numbers) + ")";
  vector<string> footLines;
  dc.SetFont(small);
  if (v.notes)
    for (const string& f : footNotes(ch))
      for (const string& l : wrap(dc, f, size.x - 16)) footLines.push_back(l);
  dc.SetFont(normal);
  const vector<string> title = wrap(dc, head, size.x - 16);
  const vector<string> verdict = wrap(dc, ch.verdict, size.x - 16);

  // Label texts and lane widths.
  vector<string> label(ch.levels.size());
  vector<int> laneW(std::max<size_t>(nf, 1), 0);
  int moLabelW = 0;
  int pitch = sh;                // of a label line, with its lowered subscript
  for (const FragDiagramLevel& l : ch.levels) {
    label[l.id] = levelLabel(d, ch, l);
    const wxSize e = ext(label[l.id], true);
    const int w = e.x;
    pitch = std::max(pitch, e.y);
    if (l.fragment < 0) moLabelW = std::max(moLabelW, w);
    else if (l.fragment < (int)nf) laneW[l.fragment] = std::max(laneW[l.fragment], w);
  }

  // The columns: the complex, then the fragments.  Each has room for a line
  // of text per level, so no label shares a line and none is left out.
  vector<vector<int> > column(nf + 1);
  for (const FragDiagramLevel& l : ch.levels)
    column[l.fragment < 0 || l.fragment >= (int)nf ? 0 : l.fragment + 1].push_back(l.id);
  int needPlot = 80;
  for (const vector<int>& c : column) needPlot = std::max(needPlot, ((int)c.size() + 1) * pitch);

  vector<double> energies;
  for (const FragDiagramLevel& l : ch.levels) energies.push_back(l.energy);
  const bool frontier = ch.homo >= 0 && ch.lumo >= 0;
  const double eH = frontier ? ch.levels[ch.homo].energy : 0, eL = frontier ? ch.levels[ch.lumo].energy : 0;

  const double growth = 1.15;
  int height = size.y;
  for (int attempt = 0; attempt < 40; attempt++) {
    L = FragDiagramLayout();
    L.channel = (int)channel;
    L.size = wxSize(size.x, height);
    auto text = [&](int x, int y, const string& s, const wxColour& c, bool sm, const string& what,
                    int level = -1) {
      const wxSize e = ext(s, sm);
      FragDiagramLayout::Text t;
      t.r = wxRect(x, y, e.x, e.y);
      t.text = s;
      t.colour = c;
      t.small = sm;
      t.what = what;
      t.level = level;
      L.texts.push_back(t);
    };
    auto seg = [&](double x1, double y1, double x2, double y2, const wxColour& c, int w,
                   const string& what, bool dashed = false) {
      FragDiagramLayout::Seg s;
      s.x1 = x1; s.y1 = y1; s.x2 = x2; s.y2 = y2;
      s.colour = c; s.width = w; s.what = what; s.dashed = dashed;
      L.segs.push_back(s);
    };

    int y = 8;
    for (const string& l : title) { text(8, y, l, pal.text, false, "title"); y += lh + 2; }
    for (const string& l : verdict) { text(8, y, l, pal.text, false, "verdict"); y += lh + 2; }
    if (!gap.empty()) { text(8, y, gap, pal.text, false, "gap"); y += lh + 2; }
    const int plotTop = y + 12;
    const int footH = 8 + lh + (footLines.empty() ? 4 : 14) + (int)footLines.size() * (sh + 2);
    const int plotBottom = height - footH;
    if (plotBottom - plotTop < needPlot) { height = (int)(height * growth) + 1; continue; }

    const Axis ax = makeAxis(energies, eH, eL, frontier, v.breakEv, plotBottom - 4, plotTop + 4, 26);
    if (!ax.parts.empty() && ax.parts.back().top < plotTop) { height = (int)(height * growth) + 1; continue; }
    L.plotTop = plotTop;
    L.plotBottom = plotBottom;

    // Ticks at least 2.2 lines apart; a part without one gets its own.
    const double raw = 2.2 * lh / ax.scale;
    const double mag = std::pow(10.0, std::floor(std::log10(raw)));
    double step = 10 * mag;
    for (double m : {1.0, 2.0, 5.0})
      if (m * mag >= raw) { step = m * mag; break; }
    const int dec = std::max(0, (int)-std::floor(std::log10(step) + 1e-9));
    const string tf = "%." + std::to_string(dec) + "f";
    vector<std::pair<double, string> > ticks;
    int tickW = 0;
    for (const Axis::Part& p : ax.parts) {
      size_t before = ticks.size();
      for (double t = std::ceil(p.lo / step) * step; t <= p.hi + 1e-9; t += step)
        ticks.push_back({t, num(std::fabs(t) < 1e-9 ? 0 : t, tf.c_str())});
      if (ticks.size() == before) {
        const double t = 0.5 * (p.lo + p.hi);
        ticks.push_back({t, num(t, "%.1f")});
      }
    }
    for (const auto& t : ticks) tickW = std::max(tickW, ext(t.second, false).x);
    const int axisX = 8 + lh + 8 + tickW + 8;

    // Columns: first fragment, complex, then one lane per other fragment.
    const int lw0 = nf ? laneW[0] : 0;
    int rightW = 0;
    for (size_t f = 1; f < nf; f++) rightW += FO_W + LANE + laneW[f] + 14;
    const int moW = MO_W + LANE + moLabelW + 6;    // bars, then their labels
    int gapW = 60;
    const int need = axisX + 12 + lw0 + LANE + FO_W + 2 * gapW + moW + rightW;
    if (need < size.x) gapW += std::min(240, (size.x - need) / 2);
    const int x0 = axisX + 12 + lw0 + LANE;       // left FO bars
    const int xc = x0 + FO_W + gapW;               // complex bars
    const int xcEnd = xc + moW;
    vector<int> xr(nf, 0);
    int xx = xcEnd + gapW;
    for (size_t f = 1; f < nf; f++) { xr[f] = xx; xx += FO_W + LANE + laneW[f] + 14; }
    if (nf) xr[0] = x0;
    L.size.x = std::max(size.x, xx);

    // Axis with its breaks.
    for (size_t i = 0; i < ax.parts.size(); i++) {
      seg(axisX, ax.parts[i].bottom, axisX, ax.parts[i].top, pal.axis, 1, "axis");
      if (i + 1 < ax.parts.size()) {
        const double yb = ax.parts[i].top - 9, yt = ax.parts[i + 1].bottom + 9;
        seg(axisX - 5, yb + 3, axisX + 5, yb - 3, pal.axis, 1, "break");
        seg(axisX - 5, yt + 3, axisX + 5, yt - 3, pal.axis, 1, "break");
      }
    }
    for (const auto& t : ticks) {
      const double ty = ax.y(t.first);
      seg(axisX - 5, ty, axisX, ty, pal.axis, 1, "tick");
      const wxSize e = ext(t.second, false);
      text(axisX - 8 - e.x, (int)std::lround(ty - e.y / 2.0), t.second, pal.text, false, "tick");
    }
    {
      const string al = "Orbital energy / eV";
      const wxSize e = ext(al, false);
      FragDiagramLayout::Text t;
      t.r = wxRect(8, (plotTop + plotBottom - e.x) / 2, e.y, e.x);
      t.text = al;
      t.colour = pal.text;
      t.vertical = true;
      t.what = "axis-label";
      L.texts.push_back(t);
    }

    // Bars (segments of their height, for the collision checks) and lines.
    auto groupX = [&](const FragDiagramLevel& l, int& a, int& w) {
      if (l.fragment < 0) { a = xc; w = MO_W; }
      else { a = l.fragment < (int)nf ? xr[l.fragment] : x0; w = FO_W; }
    };
    // The MO diagram's rules for close levels and labels (MoLabelRows): bars
    // give way by a few pixels, labels take the nearest free lines.
    vector<double> ly(ch.levels.size()), labelY(ch.levels.size());
    for (const vector<int>& c : column) {
      vector<int> cy;
      vector<double> en;
      for (int id : c) { cy.push_back((int)std::lround(ax.y(ch.levels[id].energy))); en.push_back(ch.levels[id].energy); }
      MoLabelRows::openRows(cy, [](size_t, size_t) { return BAR_H + 4; }, plotTop + 4, plotBottom - 4, &en);
      vector<MoLabelRows::LabelRow> rows;
      MoLabelRows::labelRows(cy, en, pitch, pitch, plotTop, plotBottom, rows);
      for (size_t i = 0; i < c.size(); i++) ly[c[i]] = cy[i] + 0.5;
      for (const MoLabelRows::LabelRow& r : rows)
        for (int i : r.levels) labelY[c[i]] = r.y + 0.5;
    }
    vector<bool> toRight(ch.levels.size(), false);
    for (const FragDiagramLevel& l : ch.levels) {
      int a, w;
      groupX(l, a, w);
      const int n = std::max<int>(1, (int)l.numbers.size());
      const double bw = (w - (n - 1) * 3.0) / n;
      const wxColour c = l.fragment < 0 ? pal.text : pal.series(l.fragment);
      for (int i = 0; i < n; i++) {
        const double bx = a + i * (bw + 3);
        FragDiagramLayout::Bar b;
        b.r = wxRect((int)std::lround(bx), (int)ly[l.id] - BAR_H / 2, std::max(2, (int)std::lround(bw)), BAR_H);
        b.colour = c;
        const double occ = i < (int)l.occupation.size() ? l.occupation[i] : 0;
        b.fill = std::min(1.0, std::max(0.0, occ / maxOcc));
        b.dashed = l.fragment < 0 && !l.representative;
        b.level = l.id;
        L.bars.push_back(b);
        seg(b.r.x, ly[l.id], b.r.x + b.r.width, ly[l.id], c, BAR_H, "bar " + std::to_string(l.id));
      }
      L.hits.push_back({wxRect(a - 2, (int)ly[l.id] - 5, w + 4, 10), l.id});
    }
    for (const FragDiagramLine& ln : ch.lines) {
      if (ln.fo < 0 || ln.mo < 0 || ln.fo >= (int)ch.levels.size() || ln.mo >= (int)ch.levels.size()) continue;
      const FragDiagramLevel& f = ch.levels[ln.fo];
      int a, w;
      groupX(f, a, w);
      const bool left = f.column == 0;
      const double fx = left ? a + w + 2 : a - 2;
      // On the right a line meets its level through the level's label.
      const double mx = left ? xc - 2 : xcEnd;
      const double my = left ? ly[ln.mo] : labelY[ln.mo];
      if (!left) toRight[ln.mo] = true;
      const int width = ln.share >= 0.5 ? 3 : ln.share >= 0.25 ? 2 : 1;
      seg(fx, ly[ln.fo], mx, my, pal.series(ln.fragment), width,
          "line " + std::to_string(ln.fo) + " " + std::to_string(ln.mo) + " " + fmt("%.6f", ln.share));
    }

    // Column names under the plot.
    const int namesY = plotBottom + 8;
    auto name = [&](int cx, int w, const string& s, const wxColour& c) {
      dc.SetFont(normal);
      const string t = elide(dc, s, w);
      text(cx - ext(t, false).x / 2, namesY, t, c, false, "column");
    };
    if (nf) name(x0 + FO_W / 2, FO_W + 2 * std::min(lw0, gapW - 20), fragName(d, 0), pal.series(0));
    name(xc + MO_W / 2, MO_W, "complex", pal.text);
    for (size_t f = 1; f < nf; f++) name(xr[f] + FO_W / 2, FO_W + laneW[f], fragName(d, (int)f), pal.series(f));
    int fy = namesY + lh + 8;
    for (const string& l : footLines) { text(8, fy, l, pal.text, true, "note"); fy += sh + 2; }

    // Labels beside the bars, away from the lines, joined to them where moved.
    for (const FragDiagramLevel& l : ch.levels) {
      const wxSize e = ext(label[l.id], true);
      int a, w;
      groupX(l, a, w);
      const bool left = l.fragment >= 0 && l.column == 0;
      const int x = left ? a - LANE - e.x : a + w + LANE;
      const double cy = ly[l.id], ry = labelY[l.id];
      text(x, (int)std::lround(ry - e.y / 2.0), label[l.id],
           l.fragment < 0 ? pal.text : pal.series(l.fragment), true, "label " + std::to_string(l.id), l.id);
      L.hits.push_back({L.texts.back().r, l.id});
      const string leader = "leader " + std::to_string(l.id);
      if (std::fabs(ry - cy) > 2 || toRight[l.id])
        seg(left ? a - 2 : a + w + 2, cy, left ? x + e.x + 3 : x - 3, ry, pal.axis, 1, leader);
      if (toRight[l.id]) seg(x + e.x + 3, ry, xcEnd, ry, pal.axis, 1, leader);
    }
    return L;
  }
  L.placed = false;
  return L;
}


void paintFragDiagram(wxDC& dc, const FragDiagramLayout& L, const PlotPalette& pal, int highlight)
{
  dc.SetBackground(wxBrush(pal.background));
  dc.Clear();
  const wxFont normal = *wxNORMAL_FONT, small = smallFont();
  for (const FragDiagramLayout::Seg& s : L.segs) {
    if (s.what.compare(0, 4, "bar ") == 0) continue;
    int w = s.width;
    if (highlight >= 0 && s.what.compare(0, 5, "line ") == 0) {
      int fo = -1, mo = -1;
      sscanf(s.what.c_str() + 5, "%d %d", &fo, &mo);
      if (fo == highlight || mo == highlight) w += 2;
    }
    wxPen pen(s.colour, w, s.dashed ? wxPENSTYLE_SHORT_DASH : wxPENSTYLE_SOLID);
    pen.SetCap(wxCAP_BUTT);
    dc.SetPen(pen);
    dc.DrawLine(wxRound(s.x1), wxRound(s.y1), wxRound(s.x2), wxRound(s.y2));
  }
  // With three fragments a line can pass behind a label.
  dc.SetPen(*wxTRANSPARENT_PEN);
  dc.SetBrush(wxBrush(pal.background));
  for (const FragDiagramLayout::Text& t : L.texts)
    if (t.level >= 0) dc.DrawRectangle(t.r);
  for (const FragDiagramLayout::Bar& b : L.bars) {
    wxPen pen(b.colour, b.level == highlight ? 2 : 1, b.dashed ? wxPENSTYLE_SHORT_DASH : wxPENSTYLE_SOLID);
    dc.SetPen(pen);
    dc.SetBrush(wxBrush(pal.background));
    dc.DrawRectangle(b.r);
    if (b.fill > 0.01) {
      dc.SetPen(*wxTRANSPARENT_PEN);
      dc.SetBrush(wxBrush(b.colour));
      const int filled = std::max(1, (int)std::lround(b.r.width * b.fill));
      dc.DrawRectangle(b.r.x, b.r.y, filled, b.r.height);
      // Solid dashes: hatching this low reads as an empty bar.
      dc.SetBrush(wxBrush(pal.background));
      for (int x = 7; b.dashed && x < filled - 2; x += 9) dc.DrawRectangle(b.r.x + x, b.r.y, 2, b.r.height);
    }
  }
  for (const FragDiagramLayout::Text& t : L.texts) {
    dc.SetFont(t.small ? small : normal);
    dc.SetTextForeground(t.colour);
    if (t.vertical) dc.DrawRotatedText(wx(t.text), t.r.x, t.r.y + t.r.height, 90);
    else drawRich(dc, t.text, t.r.x, t.r.y, t.small ? small : normal);
  }
}


namespace {
// "2t₂g in Oh, " or "no symmetry label (point group not determined), "
string symText(const FragDiagramResult& d, size_t which, const string& irrep)
{
  if (which >= d.groups.size()) return "";
  if (d.groups[which].empty()) return "no symmetry label (point group not determined), ";
  if (irrep.empty()) return "no symmetry label in " + d.groups[which] + " (no clean irrep), ";
  return fragIrrep(irrep) + " in " + d.groups[which] + ", ";
}
}  // namespace

string fragDiagramLevelText(const FragDiagramResult& d, size_t channel, int level)
{
  if (channel >= d.channels.size()) return "";
  const FragDiagramChannel& ch = d.channels[channel];
  if (level < 0 || level >= (int)ch.levels.size()) return "";
  const FragDiagramLevel& l = ch.levels[level];
  const size_t n = l.numbers.size();
  string occ;
  bool same = true;
  for (double o : l.occupation) same = same && std::fabs(o - l.occupation[0]) < 1e-6;
  if (!l.occupation.empty() && same) occ = "occupation " + fmt("%.3f", l.occupation[0]) + (n > 1 ? " each" : "");
  else {
    occ = "occupations";
    for (double o : l.occupation) occ += " " + fmt("%.3f", o);
  }
  string t;
  const string orbs = n > 1 ? " (" + std::to_string(n) + " degenerate orbitals)" : "";
  const string pct = fmt("%.0f %%", 100 * d.threshold);
  if (l.fragment < 0) {
    t += "MO " + range(l.numbers) + orbs + ", " + symText(d, 0, l.irrep) + l.position + ", " + num(l.energy) +
         " eV, " + occ + "\n";
    string frs;
    for (size_t i = 0; i < l.fragments.size(); i++)
      frs += (i ? (i + 1 == l.fragments.size() ? " and " : ", ") : "") + fragName(d, l.fragments[i]);
    const string op = signedNum(l.overlapPopulation);
    if (l.kind == "bonding" || l.kind == "antibonding")
      t += "Lines from " + frs + ": " + l.kind + "; the overlap population between the fragments in this MO is " +
           op + " per electron (its OPDOS contribution; " + (l.overlapPopulation > 0 ? "positive" : "negative") + ").\n";
    else if (l.kind == "fragment")
      t += "Lines from " + frs + " only; overlap population between the fragments " + op + " per electron.\n";
    else
      t += "No FO level has a share of " + pct + " or more; overlap population between the fragments " + op +
           " per electron.\n";
    t += "Sum of the shares of its lines " + fmt("%.1f %%", 100 * l.covered) + "; outside all FOs " +
         fmt("%.1f %%", std::fabs(l.remainder) < 5e-4 ? 0.0 : 100 * l.remainder) + ". " +
         (l.representative ? "Represented by the diagram (" + fmt("%.0f %%", 100 * d.covered) + " or more)."
                           : "Not represented by the diagram: under " + fmt("%.0f %%", 100 * d.covered) +
                             ", drawn dashed.") + "\n";
    t += l.partner ? "Outside the window: drawn because it shares an FO level with a drawn occupied MO level.\n"
                   : "In the window of MO levels around the HOMO and LUMO.\n";
    t += "FO levels with 1 % or more (Mulliken shares can be negative or exceed 100 %):\n";
    for (const FragDiagramShare& s : l.shares)
      t += "  " + fmt("%6.1f %%", 100 * s.share) + "  " + fragName(d, s.fragment) + " FO " + range(s.numbers) +
           " " + (s.shell.empty() ? fragIrrep(s.irrep) : s.shell) + " " + s.position + "  " + num(s.energy) + " eV" + (s.share >= d.threshold ? "  (line)" : "") +
           (s.level < 0 ? "  (not drawn)" : "") + "\n";
  } else {
    t += fragName(d, l.fragment) + " FO " + range(l.numbers) + orbs + ", " +
         (l.shell.empty() ? symText(d, l.fragment + 1, l.irrep) : l.shell + " (shell of the atom), ") +
         l.position + " of the fragment, " +
         num(l.energy) + " eV, " + occ + "\n";
    t += "Its share in each complex MO level, 1 % or more (a line where " + pct + " or more):\n";
    for (const FragDiagramShare& s : l.shares)
      t += "  " + fmt("%6.1f %%", 100 * s.share) + "  MO " + range(s.numbers) + " " + fragIrrep(s.irrep) + " " +
           s.position + "  " +
           num(s.energy) + " eV" + (s.level < 0 ? "  (not drawn)" : "") + "\n";
  }
  return t;
}


FragDiagramLayout exportFragDiagram(const FragDiagramResult& d, size_t channel, const FragDiagramView& v)
{
  wxBitmap bmp(FRAG_DIAGRAM_PNG.x, FRAG_DIAGRAM_PNG.y);
  wxMemoryDC mdc(bmp);
  wxGCDC dc(mdc);
  return layoutFragDiagram(dc, d, channel, v, FRAG_DIAGRAM_PNG, PlotPalette::light());
}


bool saveFragDiagramPng(const FragDiagramResult& d, size_t channel, const FragDiagramView& v,
                        const string& file)
{
  const FragDiagramLayout l = exportFragDiagram(d, channel, v);
  wxBitmap bmp(l.size.x, l.size.y);
  {
    wxMemoryDC mdc(bmp);
    wxGCDC dc(mdc);
    const PlotPalette pal = PlotPalette::light();
    const FragDiagramLayout again = layoutFragDiagram(dc, d, channel, v, FRAG_DIAGRAM_PNG, pal);
    paintFragDiagram(dc, again, pal, -1);
  }
  return bmp.SaveFile(wx(file), wxBITMAP_TYPE_PNG);
}


FragDiagramCanvas::FragDiagramCanvas(wxWindow *parent)
  : wxScrolledCanvas(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL | wxHSCROLL)
{
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  SetScrollRate(5, 5);
  Bind(wxEVT_PAINT, &FragDiagramCanvas::onPaint, this);
  Bind(wxEVT_SIZE, [this](wxSizeEvent& e) { relayout(); e.Skip(); });
  Bind(wxEVT_MOTION, &FragDiagramCanvas::onMotion, this);
  // The mouse works as on the plots (XYPlotCanvas): wheel zooms, drag moves,
  // double click shows everything.
  Bind(wxEVT_MOUSEWHEEL, [this](wxMouseEvent& e) {
    if (e.GetWheelRotation() != 0) zoomBy(e.GetWheelRotation() > 0 ? 1.25 : 0.8, e.GetPosition().y);
  });
  Bind(wxEVT_LEFT_DCLICK, [this](wxMouseEvent&) { showWhole(); });
  auto down = [this](wxMouseEvent& e) {
    p_dragging = false;
    p_from = e.GetPosition();
    p_viewFrom = GetViewStart();
    if (!HasCapture()) CaptureMouse();
    e.Skip();
  };
  Bind(wxEVT_LEFT_DOWN, down);
  Bind(wxEVT_MIDDLE_DOWN, down);
  Bind(wxEVT_MIDDLE_UP, [this](wxMouseEvent&) { if (HasCapture()) ReleaseMouse(); });
  Bind(wxEVT_LEFT_UP, [this](wxMouseEvent& e) {
    const bool click = HasCapture() && !p_dragging;
    if (HasCapture()) ReleaseMouse();
    if (!click) return;
    p_pick = p_layout.levelAt(CalcUnscrolledPosition(e.GetPosition()));
    Refresh();
    if (p_onLevel) p_onLevel(p_pick, true);
  });
  Bind(wxEVT_MOUSE_CAPTURE_LOST, [this](wxMouseCaptureLostEvent&) { p_dragging = false; });
}


void FragDiagramCanvas::onMotion(wxMouseEvent& e)
{
  e.Skip();
  if (HasCapture()) {
    const wxPoint by = e.GetPosition() - p_from;
    if (std::abs(by.x) + std::abs(by.y) > 4) p_dragging = true;
    if (p_dragging) Scroll(std::max(0, p_viewFrom.x - by.x / 5), std::max(0, p_viewFrom.y - by.y / 5));
    return;
  }
  const int l = p_layout.levelAt(CalcUnscrolledPosition(e.GetPosition()));
  if (l == p_hover) return;
  p_hover = l;
  Refresh();
  // A clicked level keeps its text, so that it can be read and copied.
  if (l >= 0 && p_pick < 0 && p_onLevel) p_onLevel(l, false);
}


void FragDiagramCanvas::zoomBy(double factor, int at)
{
  const double z = std::min(12.0, std::max(1.0, p_zoom * factor));
  if (z == p_zoom) return;
  if (at < 0) at = GetClientSize().y / 2;
  const double y = CalcUnscrolledPosition(wxPoint(0, at)).y;
  const double part = (y - p_layout.plotTop) / std::max(1, p_layout.plotBottom - p_layout.plotTop);
  p_zoom = z;
  relayout();
  // The energy under the pointer stays under it.
  const double now = p_layout.plotTop + part * (p_layout.plotBottom - p_layout.plotTop);
  Scroll(-1, std::max(0, (int)std::lround((now - at) / 5)));
}


void FragDiagramCanvas::showWhole()
{
  p_zoom = 1;
  relayout();
  Scroll(0, 0);
}


void FragDiagramCanvas::setDiagram(const FragDiagramResult& d, size_t channel, const FragDiagramView& v)
{
  p_data = d;
  p_channel = channel;
  p_view = v;
  p_hover = p_pick = -1;
  relayout();
}


void FragDiagramCanvas::relayout()
{
  wxClientDC cdc(this);
  wxGCDC dc(cdc);
  // Zooming moves the levels apart; the text keeps its size.
  const wxSize s = GetClientSize();
  p_layout = layoutFragDiagram(dc, p_data, p_channel, p_view,
                               wxSize(std::max(s.x, 500), (int)std::lround(std::max(s.y, 250) * p_zoom)),
                               PlotPalette::system());
  SetVirtualSize(p_layout.size);
  Refresh();
}


void FragDiagramCanvas::onPaint(wxPaintEvent&)
{
  wxAutoBufferedPaintDC pdc(this);
  DoPrepareDC(pdc);
  wxGCDC dc(pdc);
  paintFragDiagram(dc, p_layout, PlotPalette::system(), p_pick >= 0 ? p_pick : p_hover);
}
