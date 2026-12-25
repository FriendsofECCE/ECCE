// A selected cell is readable with and without the focus, as wx draws it.
#include <cmath>
#include <cstdio>
#include <algorithm>
#include "wx/wx.h"
#include "wx/dcmemory.h"
#include "wx/grid.h"
#include "wxgui/GridSelection.H"

static double lum(const wxImage& im, int x, int y)
{
  auto c = [](double v) {
    v /= 255;
    return v <= 0.03928 ? v/12.92 : std::pow((v + 0.055)/1.055, 2.4);
  };
  return 0.2126*c(im.GetRed(x, y)) + 0.7152*c(im.GetGreen(x, y)) + 0.0722*c(im.GetBlue(x, y));
}

// The best contrast any pixel of the selected cell has to its background.
static double contrast(wxGrid *g)
{
  wxBitmap bmp(120, 30, 24);
  wxMemoryDC dc(bmp);
  wxGridCellAttr *attr = g->GetOrCreateCellAttr(0, 0);
  wxGridCellRenderer *r = attr->GetRenderer(g, 0, 0);
  r->Draw(*g, *attr, dc, wxRect(0, 0, 120, 30), 0, 0, true);
  r->DecRef();
  attr->DecRef();
  dc.SelectObject(wxNullBitmap);
  const wxImage im = bmp.ConvertToImage();
  const double back = lum(im, 117, 3);
  double best = 1;
  for (int x = 0; x < 120; x++)
    for (int y = 0; y < 30; y++) {
      const double l = lum(im, x, y);
      best = std::max(best, (std::max(l, back) + 0.05)/(std::min(l, back) + 0.05));
    }
  return best;
}

class TestApp : public wxApp
{
  int p_failures = 0;

  void check(bool ok, const char *what, double value)
  {
    printf("%s %s (contrast %.1f)\n", ok ? "ok  " : "FAIL", what, value);
    if (!ok) p_failures++;
  }

public:
  bool OnInit() override
  {
    wxFrame *frame = new wxFrame(NULL, wxID_ANY, "grid");
    wxGrid *g = new wxGrid(frame, wxID_ANY);
    g->CreateGrid(3, 2, wxGrid::wxGridSelectRows);
    g->SetCellValue(0, 0, "-0.5123 MMM");
    readableSelection(g);
    frame->Show();
    CallAfter([=]() {
      wxWindow *cells = g->GetGridWindow();
      wxFocusEvent in(wxEVT_SET_FOCUS, cells->GetId()), out(wxEVT_KILL_FOCUS, cells->GetId());
      double c = contrast(g);
      if (!g->HasFocus()) check(c >= 4.5, "before any click", c);
      cells->ProcessWindowEvent(in);
      check(g->GetSelectionForeground() ==
            wxSystemSettings::GetColour(wxSYS_COLOUR_HIGHLIGHTTEXT),
            "the theme's own colour with the focus", 0);
      cells->ProcessWindowEvent(out);
      if (!g->HasFocus()) {
        c = contrast(g);
        check(c >= 4.5, "after the focus went elsewhere", c);
      } else {
        check(false, "the test grid has no focus", 0);
      }
      printf(p_failures ? "FAILED\n" : "PASSED\n");
      fflush(stdout);
      exit(p_failures ? 1 : 0);
    });
    return true;
  }
};

wxIMPLEMENT_APP(TestApp);
