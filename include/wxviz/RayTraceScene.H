/**
 * @file
 *
 * What a viewer shows, as a scene for ECCE's own ray tracer.
 */
#ifndef RAYTRACESCENE_H_
#define RAYTRACESCENE_H_

#include <string>
#include <vector>

#include "util/RayTracer.H"

class SGViewer;
class wxWindow;

class RayTraceScene
{
  public:
    // Text the viewer draws flat on the screen (atom labels, SoText2),
    // drawn over the ray-traced picture.  lr: -1 left edge at the point,
    // 0 centred, 1 right edge; tb likewise, -1 bottom, 1 top.  size: the
    // font's height in canvas pixels.
    struct Label {
      raytrace::Vec3 pos;
      std::string text;
      raytrace::Vec3 rgb;
      int lr = -1, tb = -1;
      float size = 12;
      int line = 0;                     // of a text with several lines
    };
    // How image() runs.  parent: the progress dialog's parent (none when 0),
    // shown once the picture takes longer than half a second.
    struct Run {
      wxWindow *parent = 0;
      bool cancelOnceStarted = false;   // scripts: Cancel once a row is done
      bool cancelled = false;           // out: the picture was cancelled
    };

    // The viewer's camera for a width x height picture; atoms and bonds as
    // spheres and cylinders, read from the ChemDisplay nodes as they draw
    // them; every other shape as its triangles and lines.  Line widths are
    // measured against the canvas, refHeight pixels high.  notes: what was
    // left out, for the log (empty when nothing).
    static void collect(SGViewer *viewer, int width, int height, int refHeight,
                        raytrace::Scene &scene, std::string *notes = 0,
                        std::vector<Label> *labels = 0);
    // A ray-traced PNG of the view, opt.width x opt.height.  The rendering
    // runs on worker threads; the wx UI is touched only on this (the main)
    // thread.  A cancelled picture writes nothing.
    static bool image(SGViewer *viewer, const std::string &pngPath,
                      const raytrace::Options &opt, std::string &msg,
                      raytrace::Stats *stats = 0, Run *run = 0);
    // A picture factor times the view's size, the longer side held to 3200
    // pixels (print-sharp at 2x without drawing for minutes).
    static void defaultSize(int viewWidth, int viewHeight, int factor, int &width,
                            int &height);
    // Where a point of the scene lands in a width x height picture of the
    // camera, in pixels from the top left.  False behind the eye.
    static bool project(const raytrace::Camera &cam, const raytrace::Vec3 &p, int width,
                        int height, float &x, float &y);
};

#endif
