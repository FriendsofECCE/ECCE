#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <vector>
#include <sstream>

#include <wx/wx.h>
#include <wx/glcanvas.h>
#include <GL/gl.h>

#include "inv/SoOffscreenRenderer.H"
#include "inv/SoWx/SoWxRenderArea.H"
#include "inv/SoDB.H"
#include "inv/nodes/SoSwitch.H"
#include "inv/actions/SoSearchAction.H"
#include "inv/actions/SoGetMatrixAction.H"
#include "inv/nodes/SoPerspectiveCamera.H"
#include "inv/nodes/SoOrthographicCamera.H"
#include "inv/nodes/SoIndexedTriangleStripSet.H"
#include "inv/nodes/SoVertexProperty.H"
#include "inv/misc/SoChildList.H"
#include "inv/nodes/SoSeparator.H"
#include "inv/ChemKit/ChemIso.H"
#include "inv/ChemKit/ChemDetail.H"
#include "inv/ChemKit/ChemColor.H"
#include "inv/ChemKit/ChemPerPixel.H"
#include "inv/actions/SoCallbackAction.H"
#include "inv/actions/SoRayPickAction.H"
#include "inv/SoPickedPoint.H"
#include "inv/SoPrimitiveVertex.H"
#include "inv/nodes/SoShape.H"
#include "viz/VRVector.H"
#include "inv/misc/SoChildList.H"

#include "dsm/ICalculation.H"
#include "dsm/IPropCalculation.H"
#include "dsm/JCode.H"

#include "tdat/DisplayDescriptor.H"
#include "tdat/SingleGrid.H"
#include "tdat/TAtm.H"

#include "viz/AtomLabelsCmd.H"
#include "viz/ComputeMoCmd.H"
#include "viz/CSStyleCmd.H"
#include "viz/ForegroundCmd.H"
#include "viz/GTStepCmd.H"
#include "viz/IsoSurfaceCmd.H"
#include "viz/IsoValueCmd.H"
#include "viz/NModeStepCmd.H"
#include "viz/NModeTraceCmd.H"
#include "viz/NModeVectCmd.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"
#include "viz/SurfDisplayTypeCmd.H"

#include "inv/ChemKit/ChemDisplayPath.H"
#include "inv/ChemKit/MFVec2i.H"

#include "inv/SbViewportRegion.H"
#include "inv/SoSceneManager.H"
#include "inv/actions/SoGLRenderAction.H"
#include "inv/events/SoLocation2Event.H"
#include "inv/events/SoMouseButtonEvent.H"
#include "inv/nodes/SoCamera.H"
#include "inv/sensors/SoFieldSensor.H"
#include "viz/MeasureDistCmd.H"
#include "viz/TwoDMoveCmd.H"
#include "dsm/ChemistryTask.H"
#include "dsm/EDSIFactory.H"
#include "util/Filesystem.H"
#include "util/SFile.H"
#include "util/TempStorage.H"
#include "wxviz/VizRender.H"
#include "wxviz/ViewerEvtHandler.H"
#include "wxviz/ImageConverter.H"
#include "wxviz/PovrayCmd.H"

#include "wxviz/MotionListener.H"
#include "wxviz/SceneScript.H"
#include "wxviz/SGSelection.H"
#include "wxviz/SGViewer.H"

#include "inv/SoPath.H"
#include "inv/ChemKit/ChemDisplay.H"
// Releases a path from SGContainer::getSelectionPath.
namespace { struct PathRef { SoPath *p; ~PathRef() { if (p) p->unref(); } }; }

SceneScript::SceneScript(SGViewer *viewer, SGContainer *sg,
                         IPropCalculation *calc, const string& outdir)
  : p_viewer(viewer), p_sg(sg), p_calc(calc), p_outdir(outdir)
{
}

bool SceneScript::run(const string& scriptPath)
{
  std::ifstream in(scriptPath.c_str());
  if (!in) return fail("cannot open " + scriptPath);
  string line;
  int n = 0;
  while (std::getline(in, line)) {
    n++;
    if (!command(line)) {
      char buf[32];
      snprintf(buf, sizeof buf, " (line %d)", n);
      p_msg += buf;
      return false;
    }
  }
  return true;
}

bool SceneScript::command(string line)
{
  size_t h = line.find('#');
  if (h != string::npos) line.erase(h);
  std::istringstream ss(line);
  vector<string> w;
  string t;
  while (ss >> t) w.push_back(t);
  if (w.empty()) return true;
  string rest;
  size_t p = line.find(w[0]) + w[0].size();
  size_t q = line.find_first_not_of(" \t", p);
  if (q != string::npos) rest = line.substr(q);
  while (!rest.empty() && isspace((unsigned char)rest.back())) rest.erase(rest.size() - 1);
  return exec(w, rest);
}

namespace { SoWxRenderArea *findRenderArea(wxWindow *w); int idleGrab(SoWxRenderArea *area, const string& ppm); double lastIso = 0.05; }

bool SceneScript::exec(const vector<string>& w, const string& rest)
{
  const string& c = w[0];
  if (getenv("SCENE_DEBUG")) fprintf(stderr, "SCENE exec: %s\n", rest.empty() ? c.c_str() : (c + " " + rest).c_str());
  SGFragment *frag = p_sg->getFragment();

  if (c == "coin:") {
    //  "coin: <command>": runs the command on the Coin build only.
#ifdef OIV_COIN
    if (w.size() < 2) return fail("coin: needs a command");
    string inner = rest.substr(rest.find(w[1]) + w[1].size());
    size_t q = inner.find_first_not_of(" \t");
    return exec(vector<string>(w.begin() + 1, w.end()), q == string::npos ? "" : inner.substr(q));
#else
    return true;
#endif
  } else if (c == "background") {
    //  "background r g b" (0..1), as the Background preference does.
    if (w.size() != 4) return fail("background: r g b");
    p_viewer->setBackgroundColor(SbColor(atof(w[1].c_str()), atof(w[2].c_str()), atof(w[3].c_str())));
    p_sg->setDepthCueColor(atof(w[1].c_str()), atof(w[2].c_str()), atof(w[3].c_str()));
    //  The contrasting text colour, as ViewerEvtHandler::setBackground
    //  picks it; otherwise the corner text stays green on white.
    SbColor fg = p_viewer->calculateContrastingColor();
    ForegroundCmd fgCmd("Foreground", p_sg);
    fgCmd.getParameter("red")->setDouble(fg[0]);
    fgCmd.getParameter("green")->setDouble(fg[1]);
    fgCmd.getParameter("blue")->setDouble(fg[2]);
    fgCmd.execute();
  } else if (c == "style") {
    CSStyleCmd cmd("Style", p_sg);
    DisplayDescriptor dd("default", rest, "Element");
    cmd.getParameter("descriptor")->setString(dd.toString());
    cmd.getParameter("all")->setBoolean(true);
    cmd.execute();
  } else if (c == "stylecs" && rest.find('/') != string::npos) {
    //  "stylecs <colour scheme>/<style>", e.g. "Position from CM/Ball And
    //  Stick": per-atom colours as the property colourings set them.
    size_t slash = rest.find('/');
    DisplayDescriptor dd("default", rest.substr(slash + 1), rest.substr(0, slash));
    CSStyleCmd cmd("Style", p_sg);
    cmd.getParameter("descriptor")->setString(dd.toString());
    cmd.getParameter("all")->setBoolean(true);
    cmd.execute();
  } else if (c == "stylerq" && w.size() >= 4) {
    //  "stylerq <sphereRQ> <cylinderRQ> <style>": the Display Style
    //  dialog's Update with only the two quality sliders changed (#210).
    DisplayDescriptor dd("default", rest.substr(rest.find(' ', rest.find(' ') + 1) + 1), "Element");
    dd.setSphereRQ(atoi(w[1].c_str()));
    dd.setCylinderRQ(atoi(w[2].c_str()));
    CSStyleCmd cmd("Style", p_sg);
    cmd.getParameter("descriptor")->setString(dd.toString());
    cmd.getParameter("all")->setBoolean(true);
    cmd.execute();
  } else if (c == "opacity" && (w.size() == 2 || (w.size() == 3 && w[2] == "selection"))) {
    //  "opacity <0-100> [selection]": the Display Style dialog's Atom opacity
    //  slider, for every atom or for the selected ones (a style group of
    //  their own, as the dialog's Update makes) (#879).
    const int pct = atoi(w[1].c_str());
    // A style for "the selection" with nothing selected aborts in CSStyleCmd.
    if (w.size() == 3 && (!p_sg->getFragment() || p_sg->getFragment()->m_atomHighLight.empty()))
      return fail("opacity: no atoms selected");
    DisplayDescriptor dd = p_sg->styleExists("default") ?
        p_sg->getDisplayDescriptor("default") :
        DisplayDescriptor("default", "Ball And Stick", "Element");
    dd.setAtomOpacity(pct);
    if (w.size() == 3) dd.setName("opacity" + w[1]);
    CSStyleCmd cmd("Style", p_sg);
    cmd.getParameter("descriptor")->setString(dd.toString());
    cmd.getParameter("all")->setBoolean(w.size() == 2);
    cmd.execute();
  } else if (c == "zoom" && w.size() == 2) {
    //  "zoom <factor>": dolly the camera toward its focal point.
    SoCamera *cam = p_viewer->getCamera();
    if (!cam) return fail("zoom: no camera");
    float f = (float)atof(w[1].c_str());
    //  An orthographic camera ignores its distance; its height is the zoom.
    if (cam->isOfType(SoOrthographicCamera::getClassTypeId())) {
      SoOrthographicCamera *oc = (SoOrthographicCamera*)cam;
      if (f > 0) oc->height.setValue(oc->height.getValue() / f);
      return true;
    }
    SbVec3f dir;
    cam->orientation.getValue().multVec(SbVec3f(0, 0, -1), dir);
    float d = cam->focalDistance.getValue();
    SbVec3f focal = cam->position.getValue() + dir * d;
    cam->focalDistance.setValue(d / f);
    cam->position.setValue(focal - dir * (d / f));
  } else if (c == "scale" && w.size() == 2) {
    //  "scale <px per A>": absolute scale, so a series has the same pixels
    //  per Angstrom in every picture (#1133). Orthographic: everywhere;
    //  perspective: in the focal plane (the molecule centre) only. The
    //  camera's height covers the shorter window side.
    SoCamera *cam = p_viewer->getCamera();
    wxWindow *cv = findRenderArea(p_viewer);
    const float ppa = (float)atof(w[1].c_str());
    if (!cam || !cv) return fail("scale: no camera");
    if (!(ppa > 0)) return fail("scale: pixels per Angstrom must be > 0");
    wxSize sz = cv->GetClientSize();
    const float extent = (float)std::min(sz.GetWidth(), sz.GetHeight()) / ppa;
    if (cam->isOfType(SoOrthographicCamera::getClassTypeId())) {
      ((SoOrthographicCamera*)cam)->height.setValue(extent);
    } else if (cam->isOfType(SoPerspectiveCamera::getClassTypeId())) {
      const float ang = ((SoPerspectiveCamera*)cam)->heightAngle.getValue();
      const float d = extent / (2.0f * tanf(ang / 2.0f));
      SbVec3f dir;
      cam->orientation.getValue().multVec(SbVec3f(0, 0, -1), dir);
      SbVec3f focal = cam->position.getValue() + dir * cam->focalDistance.getValue();
      cam->focalDistance.setValue(d);
      cam->position.setValue(focal - dir * d);
    } else {
      return fail("scale: unknown camera type");
    }
  } else if (c == "ortho" && w.size() == 2 && (w[1] == "on" || w[1] == "off")) {
    //  "ortho on|off": the camera button's own handler, so the icon and the
    //  camera stay in step; frame again, the cameras size views differently.
    SoCamera *cam = p_viewer->getCamera();
    if (!cam) return fail("ortho: no camera");
    const bool isOrtho = cam->isOfType(SoOrthographicCamera::getClassTypeId());
    if (isOrtho != (w[1] == "on")) {
      //  From the viewer upwards, as a toolbar click travels: in tab mode the
      //  top-level window is the Organizer, not the Builder that owns the handler.
      wxCommandEvent ev(wxEVT_MENU, ViewerEvtHandler::ID_CAMERA_TYPE);
      ev.SetEventObject(p_viewer);
      if (p_viewer->HandleWindowEvent(ev)) {
        fprintf(stderr, "SCENE ortho: via the viewer's handler\n");
      } else {
        fprintf(stderr, "SCENE ortho: no handler, camera toggled directly\n");
        p_viewer->toggleCameraType();
      }
    }
    p_viewer->viewAll();
  } else if (c == "depthcue" && w.size() == 2 && (w[1] == "on" || w[1] == "off")) {
    //  "depthcue on|off": the Depth cueing toggle's own handler.
    wxCommandEvent ev(wxEVT_MENU, ViewerEvtHandler::ID_DEPTH_CUEING);
    ev.SetEventObject(p_viewer);
    ev.SetInt(w[1] == "on");
    if (!p_viewer->HandleWindowEvent(ev)) return fail("depthcue: no handler");
    fprintf(stderr, "SCENE depthcue %s: via the viewer's handler\n", w[1].c_str());
  } else if ((c == "wheelburst" || c == "zoomburst") && w.size() == 5) {
    SoWxRenderArea *area = findRenderArea(p_viewer);
    SoCamera *camera = p_viewer->getCamera();
    if (!area || !camera) return fail("wheelburst: no viewer camera");
    wxTextCtrl *text = nullptr;
    if (w[4] == "key" || w[4] == "textkey") {
      if (w[4] == "textkey") {
        text = new wxTextCtrl(p_viewer, wxID_ANY);
        text->SetFocus();
      } else {
        area->SetFocus();
      }
      wxTheApp->Yield(true);
    }
    FILE *out = fopen((p_outdir + "/" + w[1] + ".txt").c_str(), "w");
    if (!out) return fail("wheelburst: cannot write " + w[1]);
    struct Trace {
      FILE *out;
      std::chrono::steady_clock::time_point start;
      int changes = 0;
      int frames = 0;
      double elapsed() const {
        return std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - start).count();
      }
    } trace{out, std::chrono::steady_clock::now()};
    SoFieldSensor sensor([](void *data, SoSensor *) {
      static_cast<Trace *>(data)->changes++;
    }, &trace);
    sensor.setPriority(0);
    sensor.attach(&camera->focalDistance);
    area->setFrameCallback([](void *data) {
      Trace *t = static_cast<Trace *>(data);
      fprintf(t->out, "frame %d finished_ms %.6f\n", ++t->frames, t->elapsed());
    }, &trace);
    const float before = camera->focalDistance.getValue();
    const int count = atoi(w[2].c_str()), rotation = atoi(w[3].c_str());
    for (int i = 0; i < count; ++i) {
      if (w[4] == "pinch") {
        wxZoomGestureEvent gesture(area->GetId());
        gesture.SetEventObject(area);
        gesture.SetGestureStart(i == 0);
        gesture.SetGestureEnd(i == count - 1);
        gesture.SetZoomFactor(std::pow(atof(w[3].c_str()),
                                     i / double(std::max(1, count - 1))));
        area->GetEventHandler()->ProcessEvent(gesture);
        continue;
      }
      if (w[4] == "key" || w[4] == "textkey") {
        wxKeyEvent key(wxEVT_KEY_DOWN);
        key.m_keyCode = w[3] == "add" ? WXK_NUMPAD_ADD :
                        w[3] == "subtract" ? WXK_NUMPAD_SUBTRACT : w[3][0];
        key.SetEventObject(area);
        area->GetEventHandler()->ProcessEvent(key);
        continue;
      }
      wxMouseEvent event(wxEVT_MOUSEWHEEL);
      event.SetEventObject(area);
      event.SetTimestamp(i);
      event.m_wheelRotation = rotation;
      event.m_wheelDelta = 120;
      event.m_wheelAxis = w[4] == "horizontal" ? wxMOUSE_WHEEL_HORIZONTAL : wxMOUSE_WHEEL_VERTICAL;
      const double start = trace.elapsed();
      area->GetEventHandler()->ProcessEvent(event);
      fprintf(out, "event %d timestamp %ld start_ms %.6f end_ms %.6f\n",
              i, event.GetTimestamp(), start, trace.elapsed());
    }
    fprintf(out, "immediate_changes %d\nimmediate_ratio %.9g\n", trace.changes,
            camera->focalDistance.getValue() / before);
    // Yield after dispatching the whole burst so it occupies one input frame.
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(200);
    while (std::chrono::steady_clock::now() < end) {
      wxTheApp->Yield(true);
      wxMilliSleep(2);
    }
    fprintf(out, "changes %d\nratio %.9g\nframes %d\n", trace.changes,
            camera->focalDistance.getValue() / before, trace.frames);
    area->setFrameCallback(0, 0);
    sensor.detach();
    fclose(out);
    if (text) text->Destroy();
  } else if (c == "idleframes" && w.size() == 2) {
    //  "idleframes <name>": frames the idle loop alone draws (no forced
    //  paint) after the previous command, and the last of them as
    //  <name>.ppm; shows whether a change reaches the screen by itself.
    SoWxRenderArea *area = findRenderArea(p_viewer);
    if (!area) return fail("idleframes: no render area");
    int frames = idleGrab(area, p_outdir + "/" + w[1] + ".ppm");
    FILE *o = fopen((p_outdir + "/" + w[1] + ".txt").c_str(), "w");
    if (o) { fprintf(o, "idle frames %d\n", frames); fclose(o); }
  } else if (c == "labels") {
    int type = AtomLabelsCmd::NONE;
    if (rest == "element") type = AtomLabelsCmd::ELEMENT;
    else if (rest == "name") type = AtomLabelsCmd::ATOMNAME;
    else if (rest == "charge2") type = AtomLabelsCmd::CHARGE2;
    else if (rest == "charge3") type = AtomLabelsCmd::CHARGE3;
    else if (rest == "charge4") type = AtomLabelsCmd::CHARGE4;
    else if (rest == "type") type = AtomLabelsCmd::TYPE;
    else if (rest != "none") return fail("labels: unknown type " + rest);
    //  Labels apply to the selection if there is one; clear it first,
    //  in the view as well.
    frag->m_atomHighLight.clear();
    frag->m_bondHighLight.clear();
    p_viewer->getSel()->deselectAll();
    AtomLabelsCmd cmd("AtomLabel", p_sg);
    cmd.getParameter("type")->setInteger(type);
    cmd.execute();
    p_sg->touchChemDisplay();
  } else if (c == "water") {
    if (rest != "on" && rest != "off" && rest != "auto")
      return fail("water: on, off or auto");
    p_sg->setWaterDisplay(rest == "on" ? SGContainer::WATER_SHOWN :
                          rest == "off" ? SGContainer::WATER_HIDDEN : SGContainer::WATER_AUTO);
  } else if (c == "bondlabels" || c == "residuelabels") {
    //  "residuelabels info": how many residues carry a label now, which is
    //  how a test sees that the labels follow what is drawn.
    if (c == "residuelabels" && rest == "info") {
      char said[80];
      snprintf(said, sizeof said, "labelled=%d on=%d",
               p_sg->residueLabelCount(), p_sg->residueLabelsOn() ? 1 : 0);
      return said;
    }
    if (rest != "on" && rest != "off") return fail(c + ": on, off or info");
    if (c == "bondlabels") p_sg->setBondLabels(rest == "on");
    else p_sg->setResidueLabels(rest == "on");
    p_sg->touchChemDisplay();
  } else if (c == "select") {
    //  Same route as WxVizTool::setSelection: the atoms go into the
    //  fragment's highlight list and into the viewer's selection node, which
    //  is what draws the highlight.
    vector<int> atoms;
    for (size_t i = 1; i < w.size(); i++) atoms.push_back(atoi(w[i].c_str()) - 1);
    if (atoms.empty()) return fail("select: no atoms");
    //  Numbered from 1; atomRef aborts on a bad index rather than returning.
    for (size_t j = 0; j < atoms.size(); j++)
      if (atoms[j] < 0 || (size_t)atoms[j] >= frag->numAtoms())
        return fail("select: no atom " + w[j + 1] + " (atoms are numbered from 1; 'deselect' clears)");
    frag->m_atomHighLight = atoms;
    frag->m_bondHighLight.clear();
    SGSelection *esel = p_viewer->getSel();
    esel->deselectAll();
    vector<string> names = p_sg->getDisplayStyleNames();
    int found = 0;
    for (size_t ds = 0; ds < names.size(); ds++) {
      SoPath *pathCD = p_sg->getSelectionPath(esel, ds);
      PathRef keepPath{pathCD};
      if (!pathCD) continue;
      MFVec2i lAtoms;
      int n = 0;
      for (size_t j = 0; j < atoms.size(); j++)
        if (frag->atomRef(atoms[j])->displayStyle().getName() == names[ds])
          lAtoms.set1Value(n++, SbVec2i(atoms[j], 1));
      if (n == 0) continue;
      ChemDisplayPath *cpt = new ChemDisplayPath;
      cpt->ref();
      cpt->setPath(pathCD, &lAtoms, NULL, NULL, NULL);
      esel->merge(cpt);
      cpt->unref();
      found += n;
    }
    if (!found) return fail("select: atoms not in any display");
  } else if (c == "measure" && w.size() == 3) {
    //  "measure <i> <j>": the distance label of two atoms (from 1).
    vector<int> ends;
    for (size_t i = 1; i < w.size(); i++) {
      const int a = atoi(w[i].c_str()) - 1;
      if (a < 0 || (size_t)a >= frag->numAtoms()) return fail("measure: no atom " + w[i]);
      ends.push_back(a);
    }
    //  The command measures the selected atoms; the script's own selection,
    //  which the viewer still shows, comes back after it.
    ends.swap(frag->m_atomHighLight);
    MeasureDistCmd("Measure Distance", p_sg).execute();
    ends.swap(frag->m_atomHighLight);
  } else if (c == "atomlook" && w.size() == 2) {
    //  "atomlook <name>": to <name>.txt, per atom, what the viewer's tables
    //  give it: name, label, x y z, drawn radius, colour.
    const ChemColor *colors = p_sg->getColorNode();
    std::ofstream o((p_outdir + "/" + w[1] + ".txt").c_str());
    for (size_t i = 0; i < frag->numAtoms(); i++) {
      const TAtm *a = frag->atomRef(i);
      const int row = frag->getAtomIndex(i);
      SbColor rgb(-1, -1, -1);
      if (row >= 0 && row < colors->atomColor.getNum()) rgb = colors->atomColor[row];
      char buf[400];
      snprintf(buf, sizeof buf, "%.80s '%.80s' %.4f %.4f %.4f %.4f %.3f %.3f %.3f\n",
               a->shownName().c_str(), a->displayLabel().c_str(), a->coordinates()[0],
               a->coordinates()[1], a->coordinates()[2], p_sg->displayedSphereRadius(i),
               rgb[0], rgb[1], rgb[2]);
      o << buf;
    }
    if (!o) return fail("atomlook: cannot write output");
  } else if (c == "povray" && w.size() == 2) {
    PovrayCmd cmd("Render POV-Ray", p_viewer);
    cmd.getParameter("filename")->setString(p_outdir + "/" + w[1] + ".pov");
    cmd.execute();          // false also when it worked: nothing to undo
    if (!cmd.getErrorMessage().empty()) return fail("povray: " + cmd.getErrorMessage());
  } else if (c == "deselect") {
    frag->m_atomHighLight.clear();
    frag->m_bondHighLight.clear();
    p_viewer->getSel()->deselectAll();
  } else if (c == "mo") {
    ICalculation *ic = dynamic_cast<ICalculation*>(p_calc);
    if (!ic || w.size() < 2) return fail("mo: needs a calculation and an MO number");
    double iso = w.size() > 2 && w[2] != "opaque" ? atof(w[2].c_str()) : 0.05;
    lastIso = iso;
    int res = w.size() > 3 && w[3] != "opaque" ? atoi(w[3].c_str()) : 40;
    //  Grid box: atom extent plus 3.5 Angstrom.
    double lo[3] = {1e9, 1e9, 1e9}, hi[3] = {-1e9, -1e9, -1e9};
    for (int i = 0; i < frag->numAtoms(); i++) {
      const double *x = frag->atomRef(i)->coordinates();
      for (int k = 0; k < 3; k++) {
        if (x[k] < lo[k]) lo[k] = x[k];
        if (x[k] > hi[k]) hi[k] = x[k];
      }
    }
    ComputeMoCmd mo("Compute Mo", p_sg, p_calc, 0);
    //  "mo spin [iso] [res]" draws the spin density (alpha - beta).
    const bool spin = w[1] == "spin";
    mo.getParameter("FieldType")->setString(spin ? "Spin Density" : "MO");
    mo.getParameter("CoefCutoff")->setDouble(0.0);
    mo.getParameter("SelectedMO")->setInteger(spin ? 1 : atoi(w[1].c_str()));
    mo.getParameter("Type")->setString("alpha");
    mo.getParameter("Code")->setString(ic->application()->name());
    const char *ax[3] = {"X", "Y", "Z"};
    for (int k = 0; k < 3; k++) {
      mo.getParameter(string("res") + ax[k])->setInteger(res);
      mo.getParameter(string("from") + ax[k])->setDouble(lo[k] - 3.5);
      mo.getParameter(string("to") + ax[k])->setDouble(hi[k] + 3.5);
    }
    if (!mo.execute()) return fail("mo: " + mo.getParameter("FieldComplaint")->getString());
    SingleGrid *grid = p_sg->getCurrentGrid();
    if (!grid || !(grid->fieldMax() > grid->fieldMin()))
      return fail("mo: no field computed");
    IsoSurfaceCmd surf("Iso Surface", p_sg, p_calc);
    //  "opaque" (last word): screen-door dithering shows as dots on software GL.
    const bool opaque = w.back() == "opaque";
    surf.getParameter("transparency")->setDouble(opaque ? 0.0 : 0.5);
    surf.getParameter("positiveRed")->setDouble(1.0);
    surf.getParameter("positiveGreen")->setDouble(0.0);
    surf.getParameter("positiveBlue")->setDouble(0.0);
    surf.getParameter("negativeRed")->setDouble(0.0);
    surf.getParameter("negativeGreen")->setDouble(1.0);
    surf.getParameter("negativeBlue")->setDouble(0.0);
    surf.execute();
    SurfDisplayTypeCmd type("Surface Type", p_sg, p_calc);
    type.getParameter("IsosurfStyle")->setString("Solid");
    type.execute();
    //  The Builder's MoPanel does this on focus; without it the viewer
    //  keeps its construction default and never takes the lobe mode.
    p_viewer->setTransparencyType(opaque ? SoGLRenderAction::SORTED_OBJECT_BLEND
                                         : SoGLRenderAction::SCREEN_DOOR);
    IsoValueCmd val("Iso Value", p_sg, p_calc);
    val.getParameter("Value")->setDouble(log10(iso));   // a log10 slider value
    val.getParameter("transparency")->setDouble(opaque ? 0.0 : 0.5);
    val.getParameter("positiveRed")->setDouble(1.0);
    val.getParameter("positiveGreen")->setDouble(0.0);
    val.getParameter("positiveBlue")->setDouble(0.0);
    val.getParameter("negativeRed")->setDouble(0.0);
    val.getParameter("negativeGreen")->setDouble(1.0);
    val.getParameter("negativeBlue")->setDouble(0.0);
    val.execute();
  } else if (c == "isotest") {
    //  Synthetic pi-type field over benzene (alternating p_z Gaussians), for
    //  the isosurface path without a calculation.
    const int N = 48;
    const double L = 6.0, rc = 1.397;
    SingleGrid *g = new SingleGrid();
    g->type("MO");
    g->name("synthetic pi");
    g->dimensions(N, N, N);
    g->origin(-L, -L, -L);
    g->corner(L, L, L);
    float *f = new float[N * N * N];
    for (int ix = 0; ix < N; ix++)
      for (int iy = 0; iy < N; iy++)
        for (int iz = 0; iz < N; iz++) {
          double x = -L + 2 * L * ix / (N - 1), y = -L + 2 * L * iy / (N - 1),
                 z = -L + 2 * L * iz / (N - 1), v = 0;
          for (int a = 0; a < 6; a++) {
            double cx = rc * cos(a * M_PI / 3), cy = rc * sin(a * M_PI / 3);
            double r2 = (x - cx) * (x - cx) + (y - cy) * (y - cy) + z * z;
            v += ((a % 2) ? -1 : 1) * 0.5 * z * exp(-0.9 * r2);
          }
          f[(ix * N + iy) * N + iz] = (float)v;
        }
    g->setFieldData(f);
    g->findMinMax();
    p_sg->setCurrentGrid(g);
    IsoSurfaceCmd surf("Iso Surface", p_sg, 0);
    surf.getParameter("transparency")->setDouble(0.5);
    surf.getParameter("positiveRed")->setDouble(1.0);
    surf.getParameter("positiveGreen")->setDouble(0.0);
    surf.getParameter("positiveBlue")->setDouble(0.0);
    surf.getParameter("negativeRed")->setDouble(0.0);
    surf.getParameter("negativeGreen")->setDouble(1.0);
    surf.getParameter("negativeBlue")->setDouble(0.0);
    surf.execute();
    IsoValueCmd val("Iso Value", p_sg, 0);
    val.getParameter("Value")->setDouble(log10(0.05));   // log10 slider value
    val.getParameter("transparency")->setDouble(0.5);
    val.execute();
  } else if (c == "esp") {
    //  "esp [res]": the calculation's "Density (ESP)" surface, as MoPanel
    //  computes and draws it (opaque, 0.002 isovalue, automatic range).
    ICalculation *ic = dynamic_cast<ICalculation*>(p_calc);
    if (!ic) return fail("esp: needs a calculation");
    int res = w.size() > 1 ? atoi(w[1].c_str()) : 30;
    double lo[3] = {1e9, 1e9, 1e9}, hi[3] = {-1e9, -1e9, -1e9};
    for (int i = 0; i < frag->numAtoms(); i++) {
      const double *x = frag->atomRef(i)->coordinates();
      for (int k = 0; k < 3; k++) {
        lo[k] = std::min(lo[k], x[k]);
        hi[k] = std::max(hi[k], x[k]);
      }
    }
    ComputeMoCmd mo("Compute Mo", p_sg, p_calc, 0);
    mo.getParameter("FieldType")->setString(ESP_FIELD_TYPE);
    mo.getParameter("CoefCutoff")->setDouble(0.0);
    mo.getParameter("SelectedMO")->setInteger(1);
    mo.getParameter("Type")->setString("alpha");
    mo.getParameter("Code")->setString(ic->application()->name());
    const char *ax[3] = {"X", "Y", "Z"};
    for (int k = 0; k < 3; k++) {
      mo.getParameter(string("res") + ax[k])->setInteger(res);
      mo.getParameter(string("from") + ax[k])->setDouble(lo[k] - 3.5);
      mo.getParameter(string("to") + ax[k])->setDouble(hi[k] + 3.5);
    }
    if (!mo.execute()) return fail("esp: " + mo.getParameter("FieldComplaint")->getString());
    SingleGrid *grid = p_sg->getCurrentGrid();
    if (!grid || !grid->colorFieldData()) return fail("esp: no potential computed");
    p_viewer->setTransparencyType(SoGLRenderAction::SORTED_OBJECT_BLEND);
    IsoSurfaceCmd surf("Iso Surface", p_sg, p_calc);
    surf.getParameter("transparency")->setDouble(0.0);
    surf.execute();
    SurfDisplayTypeCmd type("Surface Type", p_sg, p_calc);
    type.getParameter("IsosurfStyle")->setString("Solid");
    type.execute();
    IsoValueCmd val("Iso Value", p_sg, p_calc);
    val.getParameter("Value")->setDouble(log10(0.002));
    val.getParameter("transparency")->setDouble(0.0);
    val.execute();
  } else if (c == "field" && w.size() >= 2) {
    //  "field elf|lol|nci [res] [iso] [cutoff]": the ELF, LOL or NCI view as
    //  MoPanel computes and draws it (opaque; NCI coloured by sign(lambda2)rho).
    ICalculation *ic = dynamic_cast<ICalculation*>(p_calc);
    const bool isElf = w[1] == "elf", isLol = w[1] == "lol", isNci = w[1] == "nci";
    if (!ic || !(isElf || isLol || isNci)) return fail("field: needs a calculation and elf, lol or nci");
    const string type = isElf ? ELF_FIELD_TYPE : isLol ? LOL_FIELD_TYPE : NCI_FIELD_TYPE;
    int res = w.size() > 2 && w[2] != "opaque" ? atoi(w[2].c_str()) : 40;
    double iso = w.size() > 3 && w[3] != "opaque" ? atof(w[3].c_str()) : isElf ? 0.8 : 0.5;
    double cut = w.size() > 4 && w[4] != "opaque" ? atof(w[4].c_str()) : NCI_RHO_CUTOFF;
    double lo[3] = {1e9, 1e9, 1e9}, hi[3] = {-1e9, -1e9, -1e9};
    for (int i = 0; i < frag->numAtoms(); i++) {
      const double *x = frag->atomRef(i)->coordinates();
      for (int k = 0; k < 3; k++) {
        lo[k] = std::min(lo[k], x[k]);
        hi[k] = std::max(hi[k], x[k]);
      }
    }
    ComputeMoCmd mo("Compute Mo", p_sg, p_calc, 0);
    mo.getParameter("FieldType")->setString(type);
    mo.getParameter("CoefCutoff")->setDouble(0.0);
    mo.getParameter("SelectedMO")->setInteger(1);
    mo.getParameter("Type")->setString("alpha");
    mo.getParameter("Code")->setString(ic->application()->name());
    const char *ax[3] = {"X", "Y", "Z"};
    for (int k = 0; k < 3; k++) {
      mo.getParameter(string("res") + ax[k])->setInteger(res);
      mo.getParameter(string("from") + ax[k])->setDouble(lo[k] - 3.0);
      mo.getParameter(string("to") + ax[k])->setDouble(hi[k] + 3.0);
    }
    if (!mo.execute()) return fail("field: no field computed");
    p_viewer->setTransparencyType(isNci || w.back() == "opaque"
                                      ? SoGLRenderAction::SORTED_OBJECT_BLEND
                                      : SoGLRenderAction::SCREEN_DOOR);
    IsoSurfaceCmd surf("Iso Surface", p_sg, p_calc);
    //  "opaque" (last word): screen-door dithering shows as dots on software GL.
    const bool opaque = isNci || w.back() == "opaque";
    surf.getParameter("transparency")->setDouble(opaque ? 0.0 : 0.5);
    surf.getParameter("isovalue")->setDouble(iso);
    surf.getParameter("rhoCutoff")->setDouble(cut);
    surf.getParameter("positiveRed")->setDouble(1.0);
    surf.getParameter("positiveGreen")->setDouble(0.0);
    surf.getParameter("positiveBlue")->setDouble(0.0);
    surf.execute();
    SurfDisplayTypeCmd stype("Surface Type", p_sg, p_calc);
    stype.getParameter("IsosurfStyle")->setString("Solid");
    stype.execute();
  } else if (c == "espdump" && w.size() == 2) {
    //  "espdump <file>": the current grid (after "esp") for a numeric check
    //  against another program: a header line with the dimensions, origin and
    //  corner (Angstrom), then the density and the potential (Hartree/e) per
    //  node, z fastest (the SingleGrid itself runs x fastest).
    SingleGrid *grid = p_sg->getCurrentGrid();
    if (!grid || !grid->fieldData() || !grid->colorFieldData())
      return fail("espdump: no grid with a colour field");
    int *n = grid->dimensions();
    double *o = grid->origin(), *k = grid->corner();
    FILE *fp = fopen(w[1].c_str(), "w");
    if (!fp) return fail("espdump: cannot write " + w[1]);
    fprintf(fp, "%d %d %d %.8f %.8f %.8f %.8f %.8f %.8f\n", n[0], n[1], n[2],
            o[0], o[1], o[2], k[0], k[1], k[2]);
    float *d = grid->fieldData(), *v = grid->colorFieldData();
    //  SingleGrid keeps x fastest; written z fastest, the order of a cube file.
    for (int ix = 0; ix < n[0]; ix++)
      for (int iy = 0; iy < n[1]; iy++)
        for (int iz = 0; iz < n[2]; iz++) {
          const long i = ix + (long)n[0] * (iy + (long)n[1] * iz);
          fprintf(fp, "%.8e %.8e\n", d[i], v[i]);
        }
    fclose(fp);
  } else if (c == "esptest") {
    //  Synthetic potential-mapped density over benzene, through the same
    //  commands and transparency request MoPanel uses for "Density (ESP)":
    //  negative above and below the ring, positive at the hydrogens.
    const int N = 48;
    const double L = 6.0, rc = 1.397, rh = 1.397 + 1.087;
    SingleGrid *g = new SingleGrid();
    g->type(ESP_FIELD_TYPE);
    g->name("synthetic ESP");
    g->dimensions(N, N, N);
    g->origin(-L, -L, -L);
    g->corner(L, L, L);
    float *f = new float[N * N * N], *p = new float[N * N * N];
    for (int ix = 0; ix < N; ix++)
      for (int iy = 0; iy < N; iy++)
        for (int iz = 0; iz < N; iz++) {
          double x = -L + 2 * L * ix / (N - 1), y = -L + 2 * L * iy / (N - 1),
                 z = -L + 2 * L * iz / (N - 1), d = 0, v = 0;
          for (int a = 0; a < 6; a++) {
            double cs = cos(a * M_PI / 3), sn = sin(a * M_PI / 3);
            double rC = (x - rc * cs) * (x - rc * cs) + (y - rc * sn) * (y - rc * sn) + z * z;
            double rH = (x - rh * cs) * (x - rh * cs) + (y - rh * sn) * (y - rh * sn) + z * z;
            d += 0.5 * exp(-2.8 * sqrt(rC)) + 0.2 * exp(-3.0 * sqrt(rH));
            v += 0.05 * exp(-0.8 * rH);
          }
          v -= 0.04 * exp(-0.3 * (x * x + y * y)) * (z * z) / (0.5 + z * z);
          f[(ix * N + iy) * N + iz] = (float)d;
          p[(ix * N + iy) * N + iz] = (float)v;
        }
    g->setFieldData(f);
    g->findMinMax();
    g->setColorFieldData(p);
    g->findColorMinMax();
    p_sg->setCurrentGrid(g);
    double alpha = w.size() > 1 ? atof(w[1].c_str()) : 0.0;
    p_viewer->setTransparencyType(SoGLRenderAction::SORTED_OBJECT_BLEND);
    IsoSurfaceCmd surf("Iso Surface", p_sg, 0);
    surf.getParameter("transparency")->setDouble(alpha);
    surf.execute();
    SurfDisplayTypeCmd type("Surface Type", p_sg, 0);
    type.getParameter("IsosurfStyle")->setString("Solid");
    type.execute();
    IsoValueCmd val("Iso Value", p_sg, 0);
    val.getParameter("Value")->setDouble(log10(0.002));
    val.getParameter("transparency")->setDouble(alpha);
    val.execute();
  } else if (c == "vizfile" && w.size() == 3) {
    //  "vizfile <name> <size>": the thumbnail / Save As image path,
    //  VizRender::file then ImageConverter, to <name>.png.
    int sz = atoi(w[2].c_str());
    string rgb = p_outdir + "/" + w[1] + ".rgb";
    SFile file(rgb);
    if (!VizRender::file(p_viewer->getTopNode(), &file, "RGB", sz, sz, 0.2, 0.3, 0.4))
      return fail("vizfile: " + VizRender::msg());
    try {
      ImageConverter().convert(rgb, p_outdir + "/" + w[1] + ".png", sz, sz, 8, true);
    } catch (EcceException& e) {
      return fail(string("vizfile: ") + e.what());
    }
  } else if (c == "saveimage" && (w.size() == 3 || w.size() == 4)) {
    //  "saveimage <path.png> <factor> [white]": File > Save Image's render.
    wxWindow *cv = findRenderArea(p_viewer);
    if (!cv) return fail("saveimage: no render area");
    if (w.size() == 4 && w[3] != "white") return fail("saveimage: unknown option " + w[3]);
    wxSize sz = cv->GetClientSize();
    const bool white = w.size() == 4;
    const int factor = atoi(w[2].c_str());
    if (!(p_image ? p_image(w[1], sz.GetWidth(), sz.GetHeight(), white, factor)
                  : VizRender::image(p_viewer, w[1], sz.GetWidth(), sz.GetHeight(),
                                     white, factor)))
      return fail("saveimage: " + VizRender::msg());
  } else if (c == "offscreen" && w.size() == 3) {
    //  "offscreen <name> <size>": this script's own offscreen renderer
    //  (480 is the canvas size, which snapshot() reads from the canvas).
    int sz = atoi(w[2].c_str());
    if (sz == 480) return fail("offscreen: 480 would read the canvas");
    return snapshot(w[1], sz, 0.2f, 0.3f, 0.4f);
  } else if (c == "perpixel" && w.size() == 2) {
    //  "perpixel <name>": whether the last rendered context drew atoms and
    //  bonds with per-pixel lighting (on/off/unavailable) to <name>.txt.
    FILE *o = fopen((p_outdir + "/" + w[1] + ".txt").c_str(), "w");
    if (!o) return fail("perpixel: cannot write");
    fprintf(o, "%s\n", ChemPerPixel::status());
    fclose(o);
  } else if (c == "isolobe" && w.size() == 3) {
    //  "isolobe <both|pos|neg> <transparency>": redraw the isosurface with
    //  that transparency, optionally leaving only one lobe (the other's
    //  threshold is set above any field value), for per-lobe depth checks.
    IsoValueCmd val("Iso Value", p_sg, p_calc);
    val.getParameter("Value")->setDouble(log10(lastIso));
    val.getParameter("transparency")->setDouble(atof(w[2].c_str()));
    val.execute();
    SoSwitch *sw = (SoSwitch *)p_sg->getMORoot()->getChild(0);
    SoSeparator *sep = (SoSeparator *)sw->getChild(0);
    if (w[1] == "none" && sep->getNumChildren() == 3) {
      ((ChemIso *)sep->getChild(1))->threshold.setValue(1e9);
      ((ChemIso *)sep->getChild(2))->threshold.setValue(1e9);
    } else if (w[1] != "both" && sep->getNumChildren() == 3) {
      ChemIso *hide = (ChemIso *)sep->getChild(w[1] == "pos" ? 2 : 1);
      hide->threshold.setValue(1e9);
    }
  } else if (c == "nmvect" || c == "nmstep") {
    if (!p_calc || w.size() < 2) return fail(c + ": needs a calculation and a mode");
    int mode = atoi(w[1].c_str());
    if (c == "nmvect") {
      NModeVectCmd v("Normal Mode Vectors", p_sg, p_calc);
      v.getParameter("Mode")->setInteger(mode);
      v.getParameter("Color")->setString("#cccc00");
      v.getParameter("Sign")->setBoolean(false);
      if (!v.execute()) return fail("nmvect: no VIB data");
      p_sg->getNMRoot()->whichChild.setValue(SO_SWITCH_NONE);
      p_sg->getNMVecRoot()->whichChild.setValue(SO_SWITCH_ALL);
    } else {
      NModeTraceCmd t("Normal Mode Animation", p_sg, p_calc);
      t.getParameter("Mode")->setInteger(mode);
      t.execute();
      NModeStepCmd s("Normal Mode Step", p_sg, p_calc);
      s.getParameter("Index")->setInteger(w.size() > 2 ? atoi(w[2].c_str()) : 0);
      s.execute();
      p_sg->getNMVecRoot()->whichChild.setValue(SO_SWITCH_NONE);
    }
  } else if (c == "gtstep") {
    if (!p_calc || w.size() < 2) return fail("gtstep: needs a calculation and a step");
    if (p_traceStep && p_traceStep(atoi(w[1].c_str()))) return true;
    GTStepCmd g("Trace Step", p_sg, p_calc);
    g.getParameter("Index")->setInteger(atoi(w[1].c_str()));
    g.getParameter("PropKey")->setString("GEOMTRACE");
    g.execute();
    p_sg->touchChemDisplay();
  } else if (c == "transparency" && w.size() == 2) {
    SoGLRenderAction::TransparencyType t;
    if (w[1] == "SCREEN_DOOR") t = SoGLRenderAction::SCREEN_DOOR;
    else if (w[1] == "DELAYED_ADD") t = SoGLRenderAction::DELAYED_ADD;
    else if (w[1] == "SORTED_OBJECT_BLEND") t = SoGLRenderAction::SORTED_OBJECT_BLEND;
#ifdef OIV_COIN
    else if (w[1] == "SORTED_LAYERS_BLEND") t = SoGLRenderAction::SORTED_LAYERS_BLEND;
#endif
    else return fail("transparency: unknown mode " + w[1]);
    p_viewer->setTransparencyType(t);
#ifdef OIV_COIN
  } else if (c == "layerpasses" && w.size() == 2) {
    SoWxRenderArea *a = findRenderArea(p_viewer);
    if (!a) return fail("no render area");
    a->getSceneManager()->getGLRenderAction()->setSortedLayersNumPasses(atoi(w[1].c_str()));
#endif
  } else if (c == "pick" && w.size() >= 3) {
    return pickAtoms(w[1], vector<string>(w.begin() + 2, w.end()));
  } else if (c == "wxpick" && w.size() >= 3) {
    return pickAtoms(w[1], vector<string>(w.begin() + 2, w.end()), true);
  } else if (c == "drag" && w.size() == 5) {
    return dragAtom(w[1], atoi(w[2].c_str()), atoi(w[3].c_str()), atoi(w[4].c_str()));
  } else if (c == "vizthumb" && w.size() == 4) {
    //  vizthumbnail's own entry point: VizRender::thumbnail(url, ...) builds
    //  the container from the stored calculation, renders offscreen, stores
    //  the JPEG on the task; read it back from the data server.
    if (!p_calc) return fail("vizthumb: needs a calculation");
    string url = p_calc->getURL().toString();
    int tw = atoi(w[2].c_str()), th = atoi(w[3].c_str());
    if (!VizRender::thumbnail(url, tw, th)) {
      FILE *u = fopen((p_outdir + "/" + w[1] + ".UNAVAILABLE").c_str(), "w");
      if (u) { fprintf(u, "%s\n", VizRender::msg().c_str()); fclose(u); }
      return true;
    }
    return exec({"storedthumb", w[1]}, w[1]);
  } else if (c == "storedthumb" && w.size() == 2) {
    //  "storedthumb <name>": the calculation's stored thumbnail (as the
    //  Builder's savethumb or vizthumb wrote it) -> <name>.jpg.
    if (!p_calc) return fail("storedthumb: needs a calculation");
    string url = p_calc->getURL().toString();
    ChemistryTask *task = dynamic_cast<ChemistryTask *>(EDSIFactory::getResource(url));
    SFile *tmp = TempStorage::getTempFile();
    if (!task || !task->getThumbnail(tmp)) return fail("storedthumb: thumbnail not stored");
    std::error_code ec;
    ecce::fs::copy_file(tmp->path(), p_outdir + "/" + w[1] + ".jpg",
                        ecce::fs::copy_options::overwrite_existing, ec);
    if (ec) return fail("storedthumb: copy failed");
  } else if (c == "redraws" && w.size() >= 3) {
    return countRedraws(w[1], vector<string>(w.begin() + 2, w.end()));
  } else if (c == "camera") {
    //  "camera [label]": the viewer's camera on stderr, to check what an
    //  action did to the user's view.
    SoCamera *cam = p_viewer->getCamera();
    if (!cam) return fail("camera: no camera");
    SbVec3f p = cam->position.getValue(), axis;
    float angle;
    cam->orientation.getValue().getValue(axis, angle);
    float size = 0;
    if (cam->isOfType(SoPerspectiveCamera::getClassTypeId()))
      size = ((SoPerspectiveCamera*)cam)->heightAngle.getValue();
    else if (cam->isOfType(SoOrthographicCamera::getClassTypeId()))
      size = ((SoOrthographicCamera*)cam)->height.getValue();
    fprintf(stderr, "SCENE camera %s: pos %.5g %.5g %.5g rot %.5g %.5g %.5g %.5g"
            " focal %.5g size %.5g type %s\n", rest.c_str(), p[0], p[1], p[2],
            axis[0], axis[1], axis[2], angle, cam->focalDistance.getValue(), size,
            cam->isOfType(SoOrthographicCamera::getClassTypeId()) ? "orthographic"
                                                                  : "perspective");
  } else if (c == "viewall") {
    p_viewer->viewAll();
  } else if (c == "resetview") {
    //  The Builder's Reset View: camera only.
    p_viewer->resetToHomePosition();
    p_viewer->viewAll();
  } else if ((c == "rotate" || c == "rotatex") && w.size() == 2) {
    //  Orbit the camera about the world y axis (rotatex: x axis) through
    //  the origin, by degrees, relative to where it is now.
    SoCamera *cam = p_viewer->getCamera();
    if (!cam) return fail(c + ": no camera");
    SbRotation r(c == "rotate" ? SbVec3f(0, 1, 0) : SbVec3f(1, 0, 0),
                 (float)(atof(w[1].c_str()) * M_PI / 180.0));
    SbVec3f pos = cam->position.getValue(), np;
    r.multVec(pos, np);
    cam->position.setValue(np);
    cam->orientation.setValue(cam->orientation.getValue() * r);   // orient, then orbit
  } else if (c == "exportiso" && w.size() == 2) {
    //  "exportiso <name>": the isosurface triangles in world space (position,
    //  normal, packed colour per ChemIso) plus the camera, to <name>-iso.txt,
    //  for tools/coin/isoref.py's renderer-independent reference image.
    return exportIso(w[1]);
  } else if (c == "timeframes" && w.size() == 3) {
    //  "timeframes <name> <frames>": orbit 2 degrees about the focal point,
    //  paint synchronously, glFinish, per frame (4 s cap); writes
    //  mean/median/p95 ms to <name>.txt.  About the focal point, not the
    //  origin, so a zoomed-in view stays on what it shows.
    SoWxRenderArea *area = findRenderArea(p_viewer);
    SoCamera *cam = p_viewer->getCamera();
    if (!area || !cam) return fail("timeframes: no render area");
    int frames = atoi(w[2].c_str());
    std::vector<double> ms;
    SbRotation r(SbVec3f(0, 1, 0), (float)(2.0 * M_PI / 180.0));
    wxStopWatch total;
    for (int i = 0; i < 3 + frames && total.Time() < 4000; i++) {
      wxStopWatch f;
      SbVec3f dir, np;
      cam->orientation.getValue().multVec(SbVec3f(0, 0, -1), dir);
      SbVec3f focal = cam->position.getValue() + dir * cam->focalDistance.getValue();
      r.multVec(cam->position.getValue() - focal, np);
      cam->position.setValue(focal + np);
      cam->orientation.setValue(cam->orientation.getValue() * r);   // orient, then orbit
      area->Refresh(false);
      area->Update();
      glFinish();
      if (i >= 3) ms.push_back((double)f.TimeInMicro().ToLong() / 1000.0);
    }
    if (ms.empty()) return fail("timeframes: no frames");
    double sum = 0;
    for (size_t i = 0; i < ms.size(); i++) sum += ms[i];
    std::sort(ms.begin(), ms.end());
    FILE *o = fopen((p_outdir + "/" + w[1] + ".txt").c_str(), "w");
    if (o) {
      fprintf(o, "frames %d mean_ms %.2f median_ms %.2f p95_ms %.2f\n", (int)ms.size(),
              sum / ms.size(), ms[ms.size() / 2], ms[(size_t)(0.95 * (ms.size() - 1))]);
      fclose(o);
    }
  } else if (c == "handturn" && w.size() == 3) {
    return handTurn(w[1], atoi(w[2].c_str()));
  } else if (c == "clear") {
    p_sg->clearGridScene();
    p_sg->getNMVecRoot()->whichChild.setValue(SO_SWITCH_NONE);
    p_sg->getNMRoot()->whichChild.setValue(SO_SWITCH_NONE);
  } else if (c == "snap" && w.size() == 2) {
    return snapshot(w[1], 480, 0.2f, 0.3f, 0.4f);
  } else if (c == "thumb" && w.size() == 2) {
    return snapshot(w[1], 64, 0.0f, 0.0f, 0.0f);
  } else if (c == "nmtest") {
    //  One short arrow per atom, without a calculation.
    SGFragment *frag = p_sg->getFragment();
    SoSwitch *root = p_sg->getNMVecRoot();
    root->removeAllChildren();
    for (int j = 0; frag && j < (int)frag->numAtoms(); j++) {
      const double *x = frag->atomRef(j)->coordinates();
      VRVector *v = new VRVector;
      v->fixedThickness(true);
      v->position(x[0], x[1], x[2]);
      v->direction(0.3, 0.2, 0.0);
      v->setColor(0.8f, 0.8f, 0.0f);
      root->addChild(v);
    }
    root->whichChild.setValue(SO_SWITCH_ALL);
    p_sg->updateNMVecStarts();
    SoDB::getSensorManager()->processDelayQueue(FALSE);
  } else if (c == "nmhide") {
    p_sg->getNMVecRoot()->whichChild.setValue(SO_SWITCH_NONE);
    SoDB::getSensorManager()->processDelayQueue(FALSE);
  } else if (c == "stickradius" && w.size() == 2) {
    //  The bond cylinder radius of the first display style.
    FILE *o = fopen((p_outdir + "/" + w[1] + ".txt").c_str(), "w");
    if (!o) return fail("stickradius: cannot write");
    fprintf(o, "%.6f\n", p_sg->getChemDisplayParam(0)->bondCylinderRadius.getValue());
    fclose(o);
  } else if (c == "nmcheck" && w.size() == 2) {
    return nmCheck(w[1]);
  } else if (p_ext) {
    return p_ext(*this, w);
  } else {
    return fail("unknown command: " + c);
  }
  return true;
}

namespace {

struct Frame {
  vector<unsigned char> px;
  int w, h, samples;
  bool got;
  Frame() : w(0), h(0), samples(0), got(false) {}
};

//  Runs inside the render area's redraw, after the scene is drawn and
//  before the swap, so the back buffer is the finished frame.
void grabFrame(void *p)
{
  Frame *f = (Frame *)p;
  GLint vp[4];
  glGetIntegerv(GL_VIEWPORT, vp);
  f->w = vp[2];
  f->h = vp[3];
  f->px.resize((size_t)f->w * f->h * 3);
  glFinish();
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(vp[0], vp[1], f->w, f->h, GL_RGB, GL_UNSIGNED_BYTE, &f->px[0]);
#ifndef GL_SAMPLES
  // Windows' GL headers stop at 1.1; the value is fixed by the GL 1.3 spec.
# define GL_SAMPLES 0x80A9
#endif
  glGetIntegerv(GL_SAMPLES, &f->samples);
  f->got = true;
}

void writePpm(const string& path, int w, int h, const unsigned char *rgb);
struct IdleFrames { Frame f; int n; };
void countAndGrab(void *p) { IdleFrames *g = (IdleFrames *)p; g->n++; grabFrame(&g->f); }

int idleGrab(SoWxRenderArea *area, const string& ppm)
{
  IdleFrames g;
  g.n = 0;
  area->setFrameCallback(countAndGrab, &g);
  for (int k = 0; k < 100; k++) { wxTheApp->Yield(true); wxMilliSleep(5); }
  area->setFrameCallback(0, 0);
  if (g.f.got) writePpm(ppm, g.f.w, g.f.h, &g.f.px[0]);
  return g.n;
}

SoWxRenderArea *findRenderArea(wxWindow *w)
{
  if (SoWxRenderArea *a = dynamic_cast<SoWxRenderArea *>(w)) return a;
  for (wxWindowList::iterator it = w->GetChildren().begin();
       it != w->GetChildren().end(); ++it)
    if (SoWxRenderArea *a = findRenderArea(*it)) return a;
  return 0;
}

void writePpm(const string& path, int w, int h, const unsigned char *rgb)
{
  FILE *f = fopen(path.c_str(), "wb");
  if (!f) return;
  fprintf(f, "P6\n%d %d\n255\n", w, h);
  //  GL rows are bottom-up
  for (int y = h - 1; y >= 0; y--) fwrite(rgb + (size_t)y * w * 3, 1, (size_t)w * 3, f);
  fclose(f);
}

}  // namespace


namespace {

SbVec2s atomPixel(SGViewer *v, SGFragment *frag, int atom)
{
  SbVec3f p = frag->getAtomCoordinates(atom), d;
  const SbViewportRegion& vpr = v->getViewportRegion();
  SbViewVolume vv = v->getCamera()->getViewVolume(vpr.getViewportAspectRatio());
  vv.projectToScreen(p, d);
  SbVec2s sz = vpr.getViewportSizePixels();
  return SbVec2s((short)(d[0] * sz[0] + 0.5f), (short)(d[1] * sz[1] + 0.5f));
}

void sendMouse(SoSceneManager *m, bool down, SbVec2s pos, double t)
{
  SoMouseButtonEvent e;
  e.setButton(SoMouseButtonEvent::BUTTON1);
  e.setState(down ? SoButtonEvent::DOWN : SoButtonEvent::UP);
  e.setPosition(pos);
  e.setTime(SbTime(t));
  m->processEvent(&e);
}

void sendMove(SoSceneManager *m, SbVec2s pos, double t)
{
  SoLocation2Event e;
  e.setPosition(pos);
  e.setTime(SbTime(t));
  m->processEvent(&e);
}

//  What the Builder does on a plain selection pick (Builder::
//  selectionChangeCB reads the selection back into the fragment).
void finishCB(void *data, ChemSelection *sel)
{
  SGFragment *frag = (SGFragment *)data;
  ((SGSelection *)sel)->readSelection(frag);
}

//  Builder::motionChanged, minus the command manager.
class DragListener : public MotionListener
{
 public:
  DragListener(SGContainer *sg) : p_sg(sg) {}
  virtual void motionChanged(const MotionData& d)
  {
    SGFragment *frag = p_sg->getFragment();
    if (d.isButton1() && frag && frag->m_atomHighLight.size() > 0) {
      TwoDMoveCmd cmd("Translate", p_sg);
      cmd.getParameter("deltax")->setDouble(d.getDeltaX());
      cmd.getParameter("deltay")->setDouble(d.getDeltaY());
      cmd.getParameter("deltaz")->setDouble(d.getDeltaZ());
      cmd.getParameter("movez")->setBoolean(d.wasShiftDown());
      cmd.getParameter("doundo")->setBoolean(d.wasStartMotion());
      cmd.execute();
    }
    p_sg->adjustAtomContainers();
  }
 private:
  SGContainer *p_sg;
};

}  // namespace

//  "pick <name> <atom>...": click each atom (1-based) through the viewer's
//  scene manager, the path a wx mouse event takes once translated to an
//  SoEvent (SoHandleEventAction -> SGSelection::handleEvent -> its own
//  SoRayPickAction).  Writes the selection after each click.
//  "wxpick": the same as wx mouse events on the canvas, in its logical
//  units, so the conversion to framebuffer pixels is tested too.
bool SceneScript::pickAtoms(const string& name, const vector<string>& atoms,
                            bool viaWx)
{
  SoWxRenderArea *area = findRenderArea(p_viewer);
  SGFragment *frag = p_sg->getFragment();
  if (!area || !frag) return fail("pick: no render area");
  static bool wired = false;
  if (!wired) {
    p_viewer->getSel()->addFinishCallback(finishCB, frag);
    wired = true;
  }
  wxTheApp->Yield(true);
  FILE *o = fopen((p_outdir + "/" + name + ".txt").c_str(), "w");
  if (!o) return fail("pick: cannot write output");
  double t = 100.0;
  for (size_t i = 0; i < atoms.size(); i++) {
    int a = atoi(atoms[i].c_str()) - 1;
    SbVec2s pos = atomPixel(p_viewer, frag, a);
    frag->m_atomHighLight.clear();
    if (viaWx) {
      const double s = area->GetContentScaleFactor();
      const int lx = (int)std::lround(pos[0] / s);
      const int ly = (int)std::lround((area->getGlxSize()[1] - 1 - pos[1]) / s);
      for (int k = 0; k < 2; k++) {
        wxMouseEvent e(k == 0 ? wxEVT_LEFT_DOWN : wxEVT_LEFT_UP);
        e.m_x = lx;
        e.m_y = ly;
        e.m_leftDown = (k == 0);
        e.SetEventObject(area);
        e.SetTimestamp((long)((t + 0.05 * k) * 1000));
        area->GetEventHandler()->ProcessEvent(e);
      }
      fprintf(o, "scale %g logical (%d,%d) ", s, lx, ly);
    } else {
      sendMouse(area->getSceneManager(), true, pos, t);
      sendMouse(area->getSceneManager(), false, pos, t + 0.05);
    }
    t += 1.0;
    fprintf(o, "click atom %d at (%d,%d): selected", a + 1, pos[0], pos[1]);
    for (size_t k = 0; k < frag->m_atomHighLight.size(); k++)
      fprintf(o, " %d", frag->m_atomHighLight[k] + 1);
    fprintf(o, "\n");
    p_viewer->getSel()->deselectAll();
  }
  fclose(o);
  return true;
}

//  "drag <name> <atom> <dx> <dy>": click the atom, then press on it, hold
//  past the drag delay, move by (dx,dy) pixels in 5 steps and release; the
//  motion goes to a listener that does what Builder::motionChanged does.
//  Writes the atom's coordinates before and after.
bool SceneScript::dragAtom(const string& name, int atom1, int dx, int dy)
{
  SoWxRenderArea *area = findRenderArea(p_viewer);
  SGFragment *frag = p_sg->getFragment();
  if (!area || !frag) return fail("drag: no render area");
  static DragListener *listener = 0;
  static bool wired = false;
  if (!wired) {
    listener = new DragListener(p_sg);
    p_viewer->getSel()->addFinishCallback(finishCB, frag);
    p_viewer->getSel()->addMotionListener(listener);
    wired = true;
  }
  p_viewer->setSelectModeDrag(true);
  wxTheApp->Yield(true);
  SoSceneManager *m = area->getSceneManager();
  int a = atom1 - 1;
  SbVec2s pos = atomPixel(p_viewer, frag, a);
  FILE *o = fopen((p_outdir + "/" + name + ".txt").c_str(), "w");
  if (!o) return fail("drag: cannot write output");
  const double *x = frag->atomRef(a)->coordinates();
  fprintf(o, "atom %d before %.3f %.3f %.3f at (%d,%d)\n", atom1, x[0], x[1], x[2], pos[0], pos[1]);

  frag->m_atomHighLight.clear();
  sendMouse(m, true, pos, 200.0);
  sendMouse(m, false, pos, 200.05);
  fprintf(o, "selected:");
  for (size_t k = 0; k < frag->m_atomHighLight.size(); k++) fprintf(o, " %d", frag->m_atomHighLight[k] + 1);
  fprintf(o, "\n");

  double t = 300.0;
  sendMouse(m, true, pos, t);
  t += 0.5;                                   // past the 333 ms delay
  sendMove(m, pos, t);
  for (int i = 1; i <= 5; i++) {
    t += 0.05;
    sendMove(m, SbVec2s(pos[0] + dx * i / 5, pos[1] + dy * i / 5), t);
  }
  sendMouse(m, false, SbVec2s(pos[0] + dx, pos[1] + dy), t + 0.05);
  wxTheApp->Yield(true);
  x = frag->atomRef(a)->coordinates();
  fprintf(o, "atom %d after %.3f %.3f %.3f\n", atom1, x[0], x[1], x[2]);
  fclose(o);
  return true;
}

namespace {
void countFrame(void *p) { ++*(int *)p; }

void writeDrawn(FILE *o, const char *when, int frames, double ms)
{
  const ChemDisplay::Drawn& d = ChemDisplay::drawn();
  fprintf(o, "%s frames %d ms %.1f batches %ld triangles %ld dots %ld lines %ld full %ld\n",
          when, frames, ms, d.batches, d.triangles, d.dots, d.lines, d.fullSpheres);
}
}

//  "handturn <name> <frames>": turns the view with the right mouse button as
//  a hand does, then lets go and waits.  Writes what was sent to GL in the
//  last frame of the turn and in the one that follows at rest; the turn's
//  last picture is <name>.ppm.
bool SceneScript::handTurn(const string& name, int frames)
{
  SoWxRenderArea *area = findRenderArea(p_viewer);
  if (!area || frames < 1) return fail("handturn: no render area");
  FILE *o = fopen((p_outdir + "/" + name + ".txt").c_str(), "w");
  if (!o) return fail("handturn: cannot write output");
  const wxSize size = area->GetClientSize();
  long stamp = 1000;
  auto send = [&](wxEventType type, int x, bool down) {
    wxMouseEvent e(type);
    e.SetEventObject(area);
    e.SetX(x);
    e.SetY(size.y / 2);
    e.SetTimestamp(stamp += 20);
    e.SetRightDown(down);
    area->GetEventHandler()->ProcessEvent(e);
  };
  int drawn = 0;
  Frame last;
  ChemDisplay::takeDrawnMoving();
  send(wxEVT_RIGHT_DOWN, size.x / 4, true);
  area->setFrameCallback(countFrame, &drawn);
  wxStopWatch watch;
  int turned = 0;
  while (turned < frames && (turned < 5 || watch.Time() < 4000)) {
    ChemDisplay::drawn() = ChemDisplay::Drawn();
    turned++;
    send(wxEVT_MOTION, size.x / 4 + 1 + turned * (size.x / 2 - 1) / frames, true);
  }
  glFinish();
  writeDrawn(o, "turning", drawn, watch.TimeInMicro().ToDouble() / 1000.0 / turned);
  area->setFrameCallback(grabFrame, &last);
  send(wxEVT_MOTION, size.x / 2, true);
  if (last.got) writePpm(p_outdir + "/" + name + ".ppm", last.w, last.h, &last.px[0]);
  send(wxEVT_RIGHT_UP, size.x / 2, false);
  drawn = 0;
  area->setFrameCallback(countFrame, &drawn);
  ChemDisplay::drawn() = ChemDisplay::Drawn();
  for (wxStopWatch rest; rest.Time() < 1500;) {
    wxTheApp->Yield(true);
    wxMilliSleep(5);
  }
  writeDrawn(o, "rest", drawn, 0.0);
  area->setFrameCallback(0, 0);
  fclose(o);
  return true;
}

//  "redraws <name> <step>...": N geometry-trace steps, one scene change
//  each, letting the wx loop idle between them but never forcing a paint
//  (no Refresh/Update, unlike snap); writes how many frames each produced.
bool SceneScript::countRedraws(const string& name, const vector<string>& steps)
{
  SoWxRenderArea *area = findRenderArea(p_viewer);
  if (!area || !p_calc) return fail("redraws: needs a calculation");
  int frames = 0;
  for (int i = 0; i < 20; i++) wxTheApp->Yield(true);     // settle
  area->setFrameCallback(countFrame, &frames);
  FILE *o = fopen((p_outdir + "/" + name + ".txt").c_str(), "w");
  if (!o) return fail("redraws: cannot write output");
  int total = 0;
  for (size_t i = 0; i < steps.size(); i++) {
    int before = frames;
    GTStepCmd g("Trace Step", p_sg, p_calc);
    g.getParameter("Index")->setInteger(atoi(steps[i].c_str()));
    g.getParameter("PropKey")->setString("GEOMTRACE");
    g.execute();
    p_sg->touchChemDisplay();
    for (int k = 0; k < 60 && frames == before; k++) {
      wxTheApp->Yield(true);
      wxMilliSleep(5);
    }
    wxTheApp->Yield(true);
    fprintf(o, "step %s: %d frame(s)\n", steps[i].c_str(), frames - before);
    if (frames > before) total++;
  }
  area->setFrameCallback(0, 0);
  fprintf(o, "changes %d, changes that produced a render %d\n", (int)steps.size(), total);
  fclose(o);
  fprintf(stderr, "redraws %s: %d changes, %d rendered\n", name.c_str(), (int)steps.size(), total);
  return true;
}

bool SceneScript::exportIso(const string& name)
{
  SoWxRenderArea *area = findRenderArea(p_viewer);
  SoPerspectiveCamera *cam = dynamic_cast<SoPerspectiveCamera *>(p_viewer->getCamera());
  if (!area || !cam) return fail("exportiso: needs a perspective camera");
  SoSearchAction sa;
  sa.setType(ChemIso::getClassTypeId(), FALSE);
  sa.setInterest(SoSearchAction::ALL);
  sa.apply(p_viewer->getTopNode());
  FILE *o = fopen((p_outdir + "/" + name + "-iso.txt").c_str(), "w");
  if (!o) return fail("exportiso: cannot write");
  wxSize sz = area->GetClientSize();
  SbVec3f pos = cam->position.getValue(), ax;
  float ang;
  cam->orientation.getValue().getValue(ax, ang);
  fprintf(o, "size %d %d\ncamera %.9g %.9g %.9g  %.9g %.9g %.9g %.9g  %.9g %.9g\n", sz.x, sz.y,
          pos[0], pos[1], pos[2], ax[0], ax[1], ax[2], ang, cam->heightAngle.getValue(),
          cam->aspectRatio.getValue());
  for (int k = 0; k < sa.getPaths().getLength(); k++) {
    SoPath *path = sa.getPaths()[k];
    SoGetMatrixAction ma(SbViewportRegion(SbVec2s(sz.x, sz.y)));
    ma.apply(path);
    SbMatrix m = ma.getMatrix(), nm = ma.getMatrix().inverse().transpose();
    ChemIso *iso = (ChemIso *)path->getTail();
    SoChildList *cl = iso->getChildren();
    if (!cl || cl->getLength() == 0) continue;
    SoIndexedTriangleStripSet *ts = (SoIndexedTriangleStripSet *)(*cl)[0];
    SoVertexProperty *vp = (SoVertexProperty *)ts->vertexProperty.getValue();
    int nv = vp->vertex.getNum(), nn = vp->normal.getNum();
    uint32_t rgba = vp->orderedRGBA.getNum() ? vp->orderedRGBA[0] : 0xffffffff;
    fprintf(o, "lobe %d %u %d\n", k, (unsigned)rgba, nn == nv);
    const int32_t *ci = ts->coordIndex.getValues(0);
    int n = ts->coordIndex.getNum();
    for (int i = 0, st = 0; i < n; i++) {
      if (ci[i] < 0) { st = i + 1; continue; }
      if (i - st < 2 || ci[i - 1] < 0 || ci[i - 2] < 0) continue;
      //  odd triangles of a strip are wound the other way; undo that so the
      //  winding is the one GL's two-sided lighting sees.
      int id[3] = {ci[i - 2], ci[i - 1], ci[i]};
      if ((i - st) % 2 == 1) std::swap(id[1], id[2]);
      fputs("tri", o);
      for (int v = 0; v < 3; v++) {
        SbVec3f P, N(0, 0, 0);
        m.multVecMatrix(vp->vertex[id[v]], P);
        if (nn == nv) nm.multDirMatrix(vp->normal[id[v]], N);
        fprintf(o, " %.7g %.7g %.7g %.7g %.7g %.7g", P[0], P[1], P[2], N[0], N[1], N[2]);
      }
      fputs("\n", o);
    }
  }
  fclose(o);
  return true;
}

//  "snap": the real canvas, read back with glReadPixels at its own size.
//  "thumb": the offscreen renderer the calculation thumbnail uses; where it
//  cannot make a context (Coin under Xvfb) a .UNAVAILABLE note is written
//  instead of failing the run.
bool SceneScript::snapshot(const string& name, int size, float r, float g,
                           float b)
{
  ChemDisplay::FullQuality fullQuality;
  if (size == 480) {
    SoWxRenderArea *area = findRenderArea(p_viewer);
    if (!area) return fail("no render area");
    Frame f;
    area->setFrameCallback(grabFrame, &f);
    //  Up to ~2 s: wxOSX paints a fresh window later than wxGTK does.
    for (int i = 0; i < 200 && !f.got; i++) {
      wxTheApp->Yield(true);
      area->Refresh(false);
      area->Update();
      if (!f.got) wxMilliSleep(10);
    }
    area->setFrameCallback(0, 0);
    if (!f.got) return fail("canvas never painted: " + name);
    fprintf(stderr, "snap %s: GL_SAMPLES %d\n", name.c_str(), f.samples);
    writePpm(p_outdir + "/" + name + ".ppm", f.w, f.h, &f.px[0]);
    return true;
  }

  //  Kept alive for the process: the vendored class crashes in Mesa when
  //  it is destroyed, and the thumbnail path holds one for the same reason.
  static SoOffscreenRenderer *rend = 0;
  SbViewportRegion vp;
  vp.setWindowSize(SbVec2s(size, size));
  if (!rend) rend = new SoOffscreenRenderer(vp);
  rend->setComponents(SoOffscreenRenderer::RGB);
  rend->setBackgroundColor(SbColor(r, g, b));
#ifdef OIV_COIN
  //  Thumbnails draw with the viewer's mode, to exercise it through EGL.
  if (SoWxRenderArea *a = findRenderArea(p_viewer)) {
    SoGLRenderAction *src = a->getSceneManager()->getGLRenderAction();
    rend->getGLRenderAction()->setTransparencyType(src->getTransparencyType());
    rend->getGLRenderAction()->setSortedLayersNumPasses(src->getSortedLayersNumPasses());
  }
#endif
  if (!rend->render(p_viewer->getTopNode()) || !rend->getBuffer()) {
    std::ofstream(p_outdir + "/" + name + ".UNAVAILABLE")
        << "SoOffscreenRenderer::render failed\n";
    return true;
  }
  writePpm(p_outdir + "/" + name + ".ppm", size, size, rend->getBuffer());
  return true;
}


namespace {

struct TipData { SbVec3f centre; float maxDist; };

void arrowTriangle(void *d, SoCallbackAction *a, const SoPrimitiveVertex *v1,
                   const SoPrimitiveVertex *v2, const SoPrimitiveVertex *v3)
{
  TipData *t = (TipData *)d;
  const SoPrimitiveVertex *v[3] = {v1, v2, v3};
  for (int i = 0; i < 3; i++) {
    SbVec3f p;
    a->getModelMatrix().multVecMatrix(v[i]->getPoint(), p);
    float dist = (p - t->centre).length();
    if (dist > t->maxDist) t->maxDist = dist;
  }
}

}  // namespace

//  Two measurements from the scene as drawn, neither from NModeVectCmd's
//  arithmetic: how far the arrow's geometry reaches from the atom centre,
//  and where a ray along the arrow meets that atom's sphere.
bool SceneScript::nmCheck(const string& name)
{
  SGFragment *frag = p_sg->getFragment();
  SoWxRenderArea *area = findRenderArea(p_viewer);
  if (!frag || !area) return fail("nmcheck: no fragment or render area");
  SbViewportRegion vpr(SbVec2s(480, 480));
  SoSearchAction sa;
  sa.setType(VRVector::getClassTypeId(), FALSE);
  sa.setInterest(SoSearchAction::ALL);
  sa.apply(p_sg->getNMVecRoot());
  FILE *o = fopen((p_outdir + "/" + name + ".txt").c_str(), "w");
  if (!o) return fail("nmcheck: cannot write");
  fprintf(o, "# atom elem |d|_A tip_A sphere_A tip_minus_sphere_A verdict\n");
  for (int k = 0; k < sa.getPaths().getLength(); k++) {
    VRVector *vec = (VRVector *)sa.getPaths()[k]->getTail();
    const double *pos = frag->atomRef(k)->coordinates(), *dir = vec->getDirection();
    SbVec3f c((float)pos[0], (float)pos[1], (float)pos[2]);
    SbVec3f u((float)dir[0], (float)dir[1], (float)dir[2]);
    float dlen = u.length();
    TipData td = {c, 0.0f};
    SoCallbackAction ca;
    ca.addTriangleCallback(SoShape::getClassTypeId(), arrowTriangle, &td);
    ca.apply(vec);
    float sphere = -1.0f;
    if (dlen > 0.0f) {
      u /= dlen;
      const float L = 6.0f;
      SoRayPickAction rp(vpr);
      rp.setRay(c + u * L, -u, 0.0f, L);
      rp.setPickAll(TRUE);
      rp.apply(p_viewer->getTopNode());
      const SoPickedPointList& pl = rp.getPickedPointList();
      for (int i = 0; i < pl.getLength(); i++) {
        const ChemDetail *cd = dynamic_cast<const ChemDetail *>(pl[i]->getDetail());
        if (!cd) continue;
        int32_t ai = -1, bi = -1;
        cd->getAtomBondIndex(ai, bi);
        if (ai != k || bi >= 0) continue;
        float r = (pl[i]->getPoint() - c).length();
        if (r > sphere) sphere = r;
      }
    }
    const char *verdict = sphere < 0.0f ? "no-sphere-hit"
                        : (td.maxDist <= sphere ? "INSIDE" : "outside");
    fprintf(o, "%d %s %.4f %.4f %.4f %.4f %s\n", k + 1,
            frag->atomRef(k)->atomicSymbol().c_str(), dlen, td.maxDist, sphere,
            td.maxDist - sphere, verdict);
  }
  fclose(o);
  return true;
}

namespace {

struct FrameLog {
  SGContainer *sg;
  string prefix;
  FILE *log;
  int n;
  wxStopWatch clock;
};

void logFrame(void *d)
{
  FrameLog *f = (FrameLog *)d;
  GLint vp[4];
  glGetIntegerv(GL_VIEWPORT, vp);
  vector<unsigned char> px((size_t)vp[2] * vp[3] * 3);
  glFinish();
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(vp[0], vp[1], vp[2], vp[3], GL_RGB, GL_UNSIGNED_BYTE, &px[0]);
  char buf[32];
  snprintf(buf, sizeof buf, "-%02d.ppm", f->n);
  writePpm(f->prefix + buf, vp[2], vp[3], &px[0]);
  //  The thresholds the drawn isosurfaces carry at this frame, read from
  //  the scene graph, not from whoever set them.
  SoSearchAction sa;
  sa.setType(ChemIso::getClassTypeId(), FALSE);
  sa.setInterest(SoSearchAction::ALL);
  sa.apply(f->sg->getMORoot());
  fprintf(f->log, "frame %02d t=%ldms %dx%d isosurfaces %d thresholds", f->n,
          f->clock.Time(), vp[2], vp[3], sa.getPaths().getLength());
  for (int k = 0; k < sa.getPaths().getLength(); k++)
    fprintf(f->log, " %.6g", ((ChemIso *)sa.getPaths()[k]->getTail())->threshold.getValue());
  //  The colour each atom is drawn in at this frame, resolved through the
  //  colour node's binding as ChemDisplay resolves it.
  ChemColor *cn = f->sg->getColorNode();
  SGFragment *frag = f->sg->getFragment();
  if (cn && frag) {
    bool indexed = cn->atomColorBinding.getValue() == ChemColor::ATOM_PER_ATOM_INDEXED;
    fprintf(f->log, " binding %s atoms", indexed ? "indexed" : "per-atom");
    for (int a = 0; a < (int)frag->numAtoms(); a++) {
      int i = indexed ? frag->atomRef(a)->atomicNumber() : a;
      if (i < 0 || i >= cn->atomColor.getNum()) i = 0;
      const SbColor& c = cn->atomColor[i];
      fprintf(f->log, " %s=%.3f,%.3f,%.3f",
              frag->atomRef(a)->atomicSymbol().c_str(), c[0], c[1], c[2]);
    }
  }
  fprintf(f->log, "\n");
  fflush(f->log);
  f->n++;
}

}  // namespace

bool SceneScript::recordFrames(wxWindow *canvasOwner, const string& name,
                               std::function<void()> act, int settleMs)
{
  SoWxRenderArea *area = findRenderArea(canvasOwner);
  if (!area) return fail("recordframes: no render area");
  FrameLog f;
  f.sg = p_sg;
  f.prefix = p_outdir + "/" + name;
  f.log = fopen((f.prefix + "-frames.txt").c_str(), "w");
  if (!f.log) return fail("recordframes: cannot write");
  f.n = 0;
  area->setFrameCallback(logFrame, &f);
  act();
  //  Let any deferred redraw land too.
  wxStopWatch settle;
  while (settle.Time() < settleMs) { wxTheApp->Yield(true); wxMilliSleep(10); }
  area->setFrameCallback(0, 0);
  fclose(f.log);
  return true;
}
