//  The real MoDiagramCanvas, given the levels of a stored diagram, painted
//  to an SVG or PNG file at a given size, for modiagramlabels.py.
//
//      modiagramlabels LEVELS OUT.svg|OUT.png WIDTH HEIGHT [OUT WIDTH HEIGHT]...
//
//  LEVELS is tab-separated: "L" or "X" (a calculated orbital the model has no
//  level for), the column (0-2) and name=value fields.  For an SVG, every text's
//  box goes to standard output: TEXT <file> <x> <y> <w> <h> <text>, then the two
//  columns' x ranges and the names of their levels: SPAN <file> <column> <x0> <x1>,
//  LEVEL <file> <column> <y> <the name's texts, "|" between them>
//  ("construct": the names left of the model's bars, which end at BARS <file> <x>).
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

#include <cmath>
#include <cstring>
#include <functional>
#include <set>
#include <vector>

#include <wx/wx.h>
#include <wx/dcmemory.h>
#include <wx/dcsvg.h>
#include <wx/image.h>
#include <wx/timer.h>

#include "tdat/MoDiagram.H"
//  Only the picture's own numbers will do: where the columns are, and how a
//  label is split into the texts that are drawn.
#define private public
#include "MoDiagramCanvas.H"
#undef private

class App : public wxApp
{
  public:
    virtual bool OnInit() { return true; }
    virtual void OnAssertFailure(const wxChar*, int, const wxChar*,
                                 const wxChar*, const wxChar*) {}
};

IMPLEMENT_APP_NO_MAIN(App)

/** An SVG picture that says where each text goes; the text itself is not written. */
class TextBoxes : public wxSVGFileDCImpl
{
  public:
    TextBoxes(wxDC *owner, const wxString& path, const wxSize& s)
      : wxSVGFileDCImpl(static_cast<wxSVGFileDC*>(owner), path, s.x, s.y, 72), p_name(path) {}
    virtual void DoDrawRotatedText(const wxString& text, wxCoord x, wxCoord y, double)
    {
      const wxSize s = GetOwner()->GetTextExtent(text);
      if (!text.IsEmpty())
        printf("TEXT\t%s\t%d\t%d\t%d\t%d\t%s\n", (const char*)p_name.utf8_str(),
               x, y, s.x, s.y, (const char*)text.utf8_str());
    }
    virtual void DoDrawText(const wxString& text, wxCoord x, wxCoord y)
    { DoDrawRotatedText(text, x, y, 0.0); }
  private:
    wxString p_name;
};

class BoxDC : public wxDC
{
  public:
    BoxDC(const wxString& path, const wxSize& s) : wxDC(new TextBoxes(this, path, s)) {}
};

typedef std::map<string,string> Fields;

static double num(Fields& f, const char *key, double otherwise)
{
  return f.count(key) ? atof(f[key].c_str()) : otherwise;
}

static void say(const char *file, const char *column, int y,
                const vector<MoDiagramCanvas::Piece>& pieces)
{
  printf("LEVEL\t%s\t%s\t%d\t|", file, column, y);
  for (size_t i = 0; i < pieces.size(); i++) printf("%s|", (const char*)pieces[i].text.utf8_str());
  printf("\n");
}

int main(int argc, char** argv)
{
  if (argc < 5 || (argc - 2) % 3 != 0) return 2;
  wxEntryStart(argc, argv);
  wxApp::GetInstance()->CallOnInit();
  wxInitAllImageHandlers();

  MoColumn cols[3];
  vector<MoConnection> links;
  std::ifstream in(argv[1]);
  string line;
  while (std::getline(in, line)) {
    std::stringstream ss(line);
    string kind, part;
    std::getline(ss, kind, '\t');
    std::getline(ss, part, '\t');
    const int c = atoi(part.c_str());
    Fields f;
    while (std::getline(ss, part, '\t')) {
      const size_t eq = part.find('=');
      if (eq != string::npos) f[part.substr(0, eq)] = part.substr(eq + 1);
    }
    if (kind == "K") {
      MoConnection k;
      k.leftLevel = (int)num(f, "left", -1);
      k.centreLevel = (int)num(f, "centre", -1);
      k.rightLevel = (int)num(f, "right", -1);
      k.weight = num(f, "weight", 0.0);
      links.push_back(k);
      continue;
    }
    MoLevel l;
    l.energy = num(f, "energy", 0.0);
    l.label = f["label"];
    l.irrep = f["irrep"];
    l.occupancy = num(f, "occupancy", 0.0);
    l.occupancyBeta = num(f, "occupancyBeta", -1.0);
    l.degeneracy = (int)num(f, "degeneracy", 1);
    l.pairing = (int)num(f, "pairing", -1);
    //  Levels with the same orbitals are drawn once in the computed column.
    static int orbital = 0;
    for (int d = 0; d < max(1, l.degeneracy); d++) l.orbitals.push_back(++orbital);
    if (kind == "X") {
      l.calcEnergy = l.energy;
      l.calcLabel = l.label;
      l.calcOccupancy = l.occupancy;
      l.calcDegeneracy = 1;
      cols[c].calcOnly.push_back(l);
      continue;
    }
    l.model = f.count("construct") > 0;
    if (f["construct"] != "-") l.construct = f["construct"];
    l.constructShort = l.construct.substr(0, l.construct.find('('));
    l.symLabel = f["sym"];
    l.hasCalc = f.count("calcEnergy") > 0;
    if (l.hasCalc) {
      l.calcEnergy = num(f, "calcEnergy", 0.0);
      l.calcOverlap = num(f, "calcOverlap", 1.0);
      l.calcLabel = f["calcLabel"];
      l.calcOccupancy = num(f, "calcOcc", 0.0);
      l.calcOccupancyBeta = num(f, "calcOccBeta", -1.0);
      l.calcDegeneracy = (int)num(f, "calcDeg", 1);
    }
    cols[c].levels.push_back(l);
  }
  cols[0].title = "Left";
  cols[1].title = "Model MOs";
  cols[2].title = "Right";

  wxFrame *frame = new wxFrame(NULL, wxID_ANY, "labels", wxDefaultPosition, wxSize(400, 400));
  MoDiagramCanvas *canvas = new MoDiagramCanvas(frame);
  canvas->setGroup("C1");
  canvas->setDiagram(cols[0], cols[1], cols[2], links, true, "");
  canvas->setNotes("notes", vector<string>(), "");
  canvas->setCalcHeader("This calculation");
  for (int i = 2; i + 2 < argc; i += 3) {
    const wxString path(argv[i], wxConvUTF8);
    const wxSize size(atoi(argv[i+1]), atoi(argv[i+2]));
    canvas->SetSize(size);
    if (path.EndsWith(".svg")) {
      BoxDC dc(path, size);
      canvas->paintOnto(dc, size);
      const char *name = argv[i];
      printf("SPAN\t%s\tmodel\t%d\t%d\n", name, canvas->p_barX0,
             canvas->p_barX0 + canvas->p_cLaneTotal);
      printf("BARS\t%s\t%d\n", name, canvas->p_barX0 +
             (canvas->p_cLanes.empty() ? 0 : canvas->p_cLanes[0].lineX));
      for (size_t k = 0; k < cols[1].levels.size(); k++) {
        const MoLevel& l = cols[1].levels[k];
        vector<MoDiagramCanvas::Piece> pieces;
        MoDiagramCanvas::splitLabel(l.symLabel.empty() ? l.label : l.symLabel, pieces);
        say(name, "model", canvas->p_cLanes[k].y, pieces);
        if (l.construct.empty()) continue;
        pieces.assign(1, MoDiagramCanvas::Piece{ wxString(l.construct.c_str(), wxConvUTF8), 0 });
        say(name, "construct", canvas->p_cLanes[k].y, pieces);
      }
      const vector<MoDiagramCanvas::CalcItem>& calc = canvas->p_calcRows;
      if (!calc.empty()) printf("SPAN\t%s\tcalc\t%d\t%d\n", name, calc[0].x, size.x);
      for (size_t k = 0; k < calc.size(); k++) say(name, "calc", calc[k].y, calc[k].pieces);
    } else {
      wxBitmap bitmap(size.x, size.y, 24);
      wxMemoryDC dc(bitmap);
      dc.SetBackground(*wxWHITE_BRUSH);
      dc.Clear();
      canvas->paintOnto(dc, size);
      dc.SelectObject(wxNullBitmap);
      bitmap.SaveFile(path, wxBITMAP_TYPE_PNG);
    }
  }
  frame->Destroy();
  wxEntryCleanup();
  return 0;
}
