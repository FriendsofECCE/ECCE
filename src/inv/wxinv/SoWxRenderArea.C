#include "inv/actions/SoHandleEventAction.H"
#include "inv/actions/SoGLRenderAction.H"
#include "inv/elements/SoWindowElement.H"

#ifdef OIV_COIN
#include <Inventor/SbColor.h>
#include <Inventor/elements/SoGLCacheContextElement.h>
#include <Inventor/misc/SoContextHandler.h>
#ifdef __APPLE__
#include <OpenGL/OpenGL.h>
#endif
#endif
#include "inv/ChemKit/ChemDisplayParam.H"
#include "inv/SoWx/SoWx.H"
#include "inv/SoWx/SoWxRenderArea.H"
#include "inv/SoWx/SoWxViewer.H"
#include "inv/SoWx/SoWxDevice.H"
#include "inv/SoWx/SoWxMouse.H"
#include "inv/SoWx/SoWxKeyboard.H"
#include "util/FrameTiming.H"
#include "util/GLPath.H"


#include "wx/display.h"
#if defined(__WXGTK__)
#include <GL/glx.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#ifdef __GLIBC__
#include <dlfcn.h>
#include <execinfo.h>
#endif
using std::cerr;


//  The largest a canvas may be: the client area of the display it is on.
//  macOS aborts the process (a SkyLight assertion in CGLSetSurface) when a
//  GL context is attached to a view outside the bounds it allows.
static wxSize canvasCap(const wxWindow *w)
{
  int idx = wxDisplay::GetFromWindow(w);
  return wxDisplay(idx == wxNOT_FOUND ? 0u : (unsigned)idx)
           .GetClientArea().GetSize();
}


static bool exceedsCap(const wxWindow *w, wxSize *capped)
{
  wxSize cap = canvasCap(w), size = w->GetSize();
  *capped = wxSize(wxMin(size.x, cap.x), wxMin(size.y, cap.y));
  return cap.x > 0 && cap.y > 0 && *capped != size;
}


//  ECCE_DEBUG_VIEWER_SIZE=1: one line per resize and per paint whose
//  geometry differs from the last, for a scene drawn offset on one
//  desktop only (XWayland).
static void debugViewerSize(const wxWindow *w, const char *what,
                            const SbVec2s &glx)
{
  static int on = -1;
  if (on < 0) on = getenv("ECCE_DEBUG_VIEWER_SIZE") ? 1 : 0;
  if (!on) return;
  static wxString last;
  const wxPoint pos = w->GetPosition(), scr = w->GetScreenPosition();
  const wxSize client = w->GetClientSize(), size = w->GetSize(),
               parent = w->GetParent() ? w->GetParent()->GetClientSize()
                                       : wxSize(0, 0);
  wxString line = wxString::Format(
      "pos %d,%d screen %d,%d size %dx%d client %dx%d parent %dx%d "
      "scale %.2f glx %dx%d", pos.x, pos.y, scr.x, scr.y, size.x, size.y,
      client.x, client.y, parent.x, parent.y,
      w->GetContentScaleFactor(), glx[0], glx[1]);
#if defined(__WXGTK__)
  if (strcmp(what, "paint") == 0) {
    GLint vp[4] = {0, 0, 0, 0};
    glGetIntegerv(GL_VIEWPORT, vp);
    unsigned int dw = 0, dh = 0;
    Display *dpy = glXGetCurrentDisplay();
    GLXDrawable drw = glXGetCurrentDrawable();
    if (dpy && drw) {
      glXQueryDrawable(dpy, drw, GLX_WIDTH, &dw);
      glXQueryDrawable(dpy, drw, GLX_HEIGHT, &dh);
    }
    line += wxString::Format(" viewport %d,%d %dx%d drawable %ux%u",
                             vp[0], vp[1], vp[2], vp[3], dw, dh);
  }
#endif
  if (line == last) return;
  last = line;
  fprintf(stderr, "[VIEWER] %s %s\n", what, (const char*)line.mb_str());
}


#if defined(__linux__) && defined(OIV_COIN)
//  Coin's depth peeling copies each layer out of the window's framebuffer
//  with glCopyTexImage2D/glCopyTexSubImage2D.  The canvas is multisampled
//  (#210), and GL does not define a copy from a multisampled read buffer:
//  most drivers resolve it quietly, NVIDIA under XWayland drew the frame
//  shifted (#360).  These definitions take precedence over libGL's for
//  Coin's calls; a copy from a multisampled default framebuffer is first
//  resolved into a single-sample framebuffer with glBlitFramebuffer, which
//  is defined, and copied from there.
#include <dlfcn.h>
#include <GL/glext.h>
#include <map>

namespace {

typedef void (*CopyTexImageFn)(GLenum, GLint, GLenum, GLint, GLint, GLsizei,
                               GLsizei, GLint);
typedef void (*CopyTexSubImageFn)(GLenum, GLint, GLint, GLint, GLint, GLint,
                                  GLsizei, GLsizei);

struct ResolveFns {
  PFNGLGENFRAMEBUFFERSPROC genFramebuffers;
  PFNGLBINDFRAMEBUFFERPROC bindFramebuffer;
  PFNGLGENRENDERBUFFERSPROC genRenderbuffers;
  PFNGLBINDRENDERBUFFERPROC bindRenderbuffer;
  PFNGLRENDERBUFFERSTORAGEPROC renderbufferStorage;
  PFNGLFRAMEBUFFERRENDERBUFFERPROC framebufferRenderbuffer;
  PFNGLCHECKFRAMEBUFFERSTATUSPROC checkFramebufferStatus;
  PFNGLBLITFRAMEBUFFERPROC blitFramebuffer;
  bool ok;
};

const ResolveFns &resolveFns()
{
  static ResolveFns f;
  static bool loaded = false;
  if (!loaded) {
    loaded = true;
#define ECCE_GLPROC(T, n) (T)glXGetProcAddressARB((const GLubyte*)n)
    f.genFramebuffers = ECCE_GLPROC(PFNGLGENFRAMEBUFFERSPROC, "glGenFramebuffers");
    f.bindFramebuffer = ECCE_GLPROC(PFNGLBINDFRAMEBUFFERPROC, "glBindFramebuffer");
    f.genRenderbuffers = ECCE_GLPROC(PFNGLGENRENDERBUFFERSPROC, "glGenRenderbuffers");
    f.bindRenderbuffer = ECCE_GLPROC(PFNGLBINDRENDERBUFFERPROC, "glBindRenderbuffer");
    f.renderbufferStorage = ECCE_GLPROC(PFNGLRENDERBUFFERSTORAGEPROC, "glRenderbufferStorage");
    f.framebufferRenderbuffer = ECCE_GLPROC(PFNGLFRAMEBUFFERRENDERBUFFERPROC, "glFramebufferRenderbuffer");
    f.checkFramebufferStatus = ECCE_GLPROC(PFNGLCHECKFRAMEBUFFERSTATUSPROC, "glCheckFramebufferStatus");
    f.blitFramebuffer = ECCE_GLPROC(PFNGLBLITFRAMEBUFFERPROC, "glBlitFramebuffer");
#undef ECCE_GLPROC
    f.ok = f.genFramebuffers && f.bindFramebuffer && f.genRenderbuffers &&
           f.bindRenderbuffer && f.renderbufferStorage &&
           f.framebufferRenderbuffer && f.checkFramebufferStatus &&
           f.blitFramebuffer;
  }
  return f;
}

//  One single-sample framebuffer per GL context, grown as needed.
struct ResolveTarget { GLuint fbo, color, depth; GLsizei w, h; };

//  Binds, as the read framebuffer, a single-sample copy of the region of
//  the multisampled default framebuffer a copy is about to read; returns
//  false (nothing changed) when no resolve is needed or possible.
bool resolveForCopy(GLenum internalformat, GLint x, GLint y, GLsizei w,
                    GLsizei h, GLint *savedReadBuffer)
{
  static int enabled = -1;
  if (enabled < 0) {
    const char *e = getenv("ECCE_GL_RESOLVE_COPIES");
    enabled = (e && *e == '0') ? 0 : 1;
  }
  if (!enabled) return false;
  GLint readFbo = 0, sampleBuffers = 0;
  glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFbo);
  if (readFbo != 0) return false;
  glGetIntegerv(GL_SAMPLE_BUFFERS, &sampleBuffers);
  if (sampleBuffers == 0) return false;
  const ResolveFns &f = resolveFns();
  if (!f.ok) return false;

  const bool depth = internalformat == GL_DEPTH_COMPONENT ||
                     internalformat == GL_DEPTH_COMPONENT16 ||
                     internalformat == GL_DEPTH_COMPONENT24 ||
                     internalformat == GL_DEPTH_COMPONENT32;
  static std::map<GLXContext, ResolveTarget> targets;
  ResolveTarget &t = targets[glXGetCurrentContext()];
  const GLsizei needW = x + w, needH = y + h;
  if (t.fbo == 0 || t.w < needW || t.h < needH) {
    if (t.fbo == 0) {
      f.genFramebuffers(1, &t.fbo);
      f.genRenderbuffers(1, &t.color);
      f.genRenderbuffers(1, &t.depth);
    }
    t.w = std::max(t.w, needW);
    t.h = std::max(t.h, needH);
    f.bindRenderbuffer(GL_RENDERBUFFER, t.color);
    f.renderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, t.w, t.h);
    f.bindRenderbuffer(GL_RENDERBUFFER, t.depth);
    f.renderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, t.w, t.h);
    f.bindRenderbuffer(GL_RENDERBUFFER, 0);
    GLint drawFbo = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFbo);
    f.bindFramebuffer(GL_DRAW_FRAMEBUFFER, t.fbo);
    f.framebufferRenderbuffer(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                              GL_RENDERBUFFER, t.color);
    f.framebufferRenderbuffer(GL_DRAW_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                              GL_RENDERBUFFER, t.depth);
    const GLenum status = f.checkFramebufferStatus(GL_DRAW_FRAMEBUFFER);
    f.bindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFbo);
    if (status != GL_FRAMEBUFFER_COMPLETE) return false;
  }

  GLint drawFbo = 0, readBuffer = GL_BACK;
  glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFbo);
  glGetIntegerv(GL_READ_BUFFER, &readBuffer);
  *savedReadBuffer = readBuffer;
  while (glGetError() != GL_NO_ERROR) {}
  f.bindFramebuffer(GL_DRAW_FRAMEBUFFER, t.fbo);
  //  The blit is clipped by the scissor test like any draw.
  const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
  if (scissor) glDisable(GL_SCISSOR_TEST);
  f.blitFramebuffer(x, y, x + w, y + h, x, y, x + w, y + h,
                    depth ? GL_DEPTH_BUFFER_BIT : GL_COLOR_BUFFER_BIT,
                    GL_NEAREST);
  if (scissor) glEnable(GL_SCISSOR_TEST);
  f.bindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFbo);
  if (glGetError() != GL_NO_ERROR) return false;
  f.bindFramebuffer(GL_READ_FRAMEBUFFER, t.fbo);
  if (!depth) glReadBuffer(GL_COLOR_ATTACHMENT0);
  return true;
}

void endResolve(GLint readBuffer)
{
  resolveFns().bindFramebuffer(GL_READ_FRAMEBUFFER, 0);
  glReadBuffer((GLenum)readBuffer);
}

}  // namespace

extern "C" void glCopyTexImage2D(GLenum target, GLint level,
                                 GLenum internalformat, GLint x, GLint y,
                                 GLsizei width, GLsizei height, GLint border)
{
  static CopyTexImageFn real =
      (CopyTexImageFn)dlsym(RTLD_NEXT, "glCopyTexImage2D");
  GLint rb = GL_BACK;
  const bool resolved = resolveForCopy(internalformat, x, y, width, height, &rb);
  real(target, level, internalformat, x, y, width, height, border);
  if (resolved) endResolve(rb);
}

extern "C" void glCopyTexSubImage2D(GLenum target, GLint level,
                                    GLint xoffset, GLint yoffset, GLint x,
                                    GLint y, GLsizei width, GLsizei height)
{
  static CopyTexSubImageFn real =
      (CopyTexSubImageFn)dlsym(RTLD_NEXT, "glCopyTexSubImage2D");
  //  The texture's own format decides colour or depth.
  GLint fmt = GL_RGBA;
  glGetTexLevelParameteriv(target, level, GL_TEXTURE_INTERNAL_FORMAT, &fmt);
  GLint rb = GL_BACK;
  const bool resolved = resolveForCopy((GLenum)fmt, x, y, width, height, &rb);
  real(target, level, xoffset, yoffset, x, y, width, height);
  if (resolved) endResolve(rb);
}
#endif


BEGIN_EVENT_TABLE(SoWxRenderArea, wxGLCanvas)
  EVT_SIZE(SoWxRenderArea::OnSize)
  EVT_PAINT(SoWxRenderArea::OnPaint)
  EVT_ERASE_BACKGROUND(SoWxRenderArea::OnEraseBackground)
  EVT_MOUSE_EVENTS(SoWxRenderArea::OnMouse)
  EVT_KEY_DOWN(SoWxRenderArea::OnKeyboard)
  EVT_KEY_UP(SoWxRenderArea::OnKeyboard)
  EVT_SET_FOCUS(SoWxRenderArea::OnFocus)
  EVT_KILL_FOCUS(SoWxRenderArea::OnFocus)
END_EVENT_TABLE()
  ;

namespace {

//  What visual to ask wx for when the caller names none -- which is every
//  caller.
//
//  This class already states what it wants a few lines below:
//      p_glModes = SO_GLX_RGB | SO_GLX_DOUBLE | SO_GLX_ZBUFFER | ...
//  but that is Inventor's own bookkeeping and was never passed to wx, so
//  the canvas was created with a NULL attribute list and took whatever
//  default visual the platform handed it.  Under X11 that default has
//  been fine for years.  It need not be under Wayland, and the symptom
//  reported for issue #83 -- every atom a flat green, correct in the
//  OFFSCREEN thumbnail rendered from the same scene graph -- is what a
//  wrong on-screen format looks like.  The same "all green under Wayland,
//  correct under X11" is reported by others on entirely different
//  hardware (Broadcom vc4 on a Raspberry Pi), which argues for a format
//  negotiation problem rather than one vendor's driver.
//
//  So ask for what the code already says it wants.  If the display cannot
//  provide it we fall back to the previous behaviour rather than failing
//  to create a canvas at all.
int *resolveGLAttributes(int *supplied)
{
  if (supplied != 0) {
    return supplied;
  }
  static int attribs[] = { WX_GL_RGBA,
                           WX_GL_DOUBLEBUFFER,
                           WX_GL_DEPTH_SIZE, 24,
                           0 };
  static bool checked = false;
  static bool usable = false;
  if (!checked) {
    checked = true;
    //  ECCE_GL_DEFAULT_VISUAL=1 restores the previous behaviour of taking
    //  whatever visual the platform offers.  This changes the GL context
    //  for every viewer on every platform to fix a fault seen on one, so
    //  it needs a way back that does not require a rebuild -- the same
    //  reasoning as ECCE_GATEWAY_WINDOW.
    const char *v = getenv("ECCE_GL_DEFAULT_VISUAL");
    bool forced = (v != 0 && *v != '\0' && *v != '0');
    usable = !forced && wxGLCanvas::IsDisplaySupported(attribs);
  }
  return usable ? attribs : (int*)0;
}

}  // namespace


SoWxRenderArea::SoWxRenderArea(wxWindow * parent,
                               wxWindowID id,
                               const wxPoint& pos,
                               const wxSize& size,
                               long style,
                               const char * name,
                               int * attribList,
                               const wxPalette& palette,
                               SbBool buildInSideParent,
                               SbBool getMouseInput,
                               SbBool getKeyboardInput,
                               SbBool buildNow)
  // wx3.x reordered wxGLCanvas's attribList-taking constructor's parameters
  // relative to wx2.8 (attribList moved right after id, ahead of
  // pos/size/style/name/palette rather than after them), and "name" is now
  // wxString rather than a raw "const char *" (implicit conversion still
  // applies).
  : wxGLCanvas(parent, id, resolveGLAttributes(attribList), pos, size, style, name, palette),
    p_glContext(NULL), p_cacheContext(0)
{
  // GLWidget stuff
  p_glModes = SO_GLX_RGB | SO_GLX_DOUBLE | SO_GLX_ZBUFFER | SO_GLX_OVERLAY;
  p_waitForExpose = false;
  p_drawToFrontBuffer = false;
  p_enableDrawToFrontBuffer = false;
  p_glxSize.setValue(0, 0);

  p_windowResized = false;
  p_resizeRedraw.SetOwner(this);
  Bind(wxEVT_TIMER, [this](wxTimerEvent&) { settled(); },
       p_resizeRedraw.GetId());
  p_inPaint = false;
  p_redrawPending = false;
  p_frameCB = 0;
  p_frameCBData = 0;
  p_band = false;
  p_bandX0 = p_bandY0 = p_bandX1 = p_bandY1 = 0;

  // wx3.x wxGLCanvas no longer implicitly creates/owns a GL context (that
  // was wx2.8 behavior) - we must create and manage one explicitly now.
  p_glContext = new wxGLContext(this);
  if (!p_glContext->IsOK()) {
    std::cerr << "ECCE viewer: no OpenGL context for this canvas; it stays blank" << std::endl;
    delete p_glContext;
    p_glContext = NULL;
  }
#ifdef OIV_COIN
  //  Every canvas has its own, unshared GL context, so each must be its own
  //  Coin cache context: under one shared id, the display lists, shader
  //  programs and glGetString() strings Coin keeps for one context are used
  //  in the others, and dangle once that context is gone.
  p_cacheContext = SoGLCacheContextElement::getUniqueCacheContext();
#endif

  constructorCommon(getMouseInput, getKeyboardInput, buildNow);

  initGraphic();
  initOverlayGraphic();

  p_windowResized = true;
}


SoWxRenderArea::~SoWxRenderArea()
{
  // Remove our callback from old selection node
  if (p_selection != NULL) {
    p_selection->removeChangeCallback(SoWxRenderArea::selectionChangeCB, this);
    
    // Unref the old selection node
    p_selection->unref(); 
  }
  
  // @todo What is this?
  // unregisterWidget(getGlxMgrWidget());
  // if (mapColors != NULL)
  //   free(mapColors);
  // if (overlayMapColors != NULL)
  //   free(overlayMapColors);
  
#ifdef OIV_COIN
  //  Coin frees a context's caches and glue only while it is current; if it
  //  cannot be made current they stay behind, under an id never reused.
  if (p_glContext != NULL && p_cacheContext != 0 && SetCurrent(*p_glContext)) {
    SoContextHandler::destructingContext(p_cacheContext);
#ifdef __APPLE__
    //  Nothing may find the deleted context still current.
    CGLSetCurrentContext(NULL);
#endif
  }
#endif
  if (p_glContext != NULL)
    delete p_glContext;

  if (p_mouseDevice != NULL)
    delete p_mouseDevice;
  if (p_keyboardDevice != NULL)
    delete p_keyboardDevice;
  delete p_sceneMgr;
  delete p_overlaySceneMgr;
  delete p_deviceList;
}


/**
 * Make the new user supplied scene graph the rendering root.
 */
void SoWxRenderArea::setSceneGraph(SoNode *newScene)
{
  // Deactivate while we change the scene so that our sensors
  // get unhooked before the data changes beneath us.
  p_sceneMgr->deactivate();

  p_sceneMgr->setSceneGraph(newScene);

  // draw new scene graphs to the front buffer by default since
  // the scene will be different (we might has well see something
  // happening for the first redraw).
  if (isDrawToFrontBufferEnable())
    p_drawToFrontBuffer = true;

  // we activate only if we are visible.
  // after all, if we're not on screen, the visibility change
  // callback will invoke activate() once we are on screen.
  if (isVisible() && p_autoRedraw) {
    p_sceneMgr->activate();
    requestRedraw();
  }
}


/**
 * Return the rendering root.
 */
SoNode * SoWxRenderArea::getSceneGraph()
{
  return p_sceneMgr->getSceneGraph();
}


/**
 * Set the scene graph to render in the overlay bit planes.
 */
void SoWxRenderArea::setOverlaySceneGraph(SoNode *newScene)
{
  // @todo Worry about overlay later.
  //  if (! getOverlayWidget())
  //    return;
  
  // Deactivate while we change the scene so that our sensors
  // get unhooked before the data changes beneath us.
  p_overlaySceneMgr->deactivate();
  
  p_overlaySceneMgr->setSceneGraph(newScene);
  
  // we activate only if we are visible.
  // after all, if we're not on screen, the visibility change
  // callback will invoke activate() once we are on screen.
  if (isVisible() && p_autoRedraw) {
    p_overlaySceneMgr->activate();
    p_overlaySceneMgr->scheduleRedraw();
  }
}


/**
 * Get the scene graph to render in the overlay bit planes.
 */
SoNode * SoWxRenderArea::getOverlaySceneGraph()
{
  return p_overlaySceneMgr->getSceneGraph();
}


/**
 * Register interest to handle events for the passed device.
 * If device is already in the list, then make sure it's enabled.
 */
void SoWxRenderArea::registerDevice(SoWxDevice *device)
{
  // Add the device if it's not already in the list of devices
  int index = p_deviceList->find(device);
  // ??? mott, shouldn't we return if the device is found ?
  if (index == -1)
    p_deviceList->append(device);
  
  // tell the device the window size
  device->setWindowSize(getGlxSize());
  
  // Tell the device to register event interest for our widget
  // Widget w = getOverlayWidget() ? getOverlayWidget() : getNormalWidget();
  device->enable(this);
}


/**
 * Unregister interest in the passed device.
 */
void SoWxRenderArea::unregisterDevice(SoWxDevice *device)
{
  // Find the device in our device list
  int index = p_deviceList->find(device);
  if (index == -1)
    return;
  
  // Remove the device from the list of devices
  p_deviceList->remove(index);
  
  // Tell the device to register event interest for our widget
  // Widget w = getOverlayWidget() ? getOverlayWidget() : getNormalWidget();
  // if (w)
  device->disable(this);
}


/**
 * Set the window background color when in RGB mode.
 * (default to black (0,0,0));
 */
void SoWxRenderArea::setBackgroundColor(const SbColor &c)
{
  p_sceneMgr->setBackgroundColor(c);
}


/**
 * Get the window background color when in RGB mode.
 */
const SbColor & SoWxRenderArea::getBackgroundColor() const
{
  return p_sceneMgr->getBackgroundColor();
}


/**
 * Set the window background color when in color index mode.
 * (default to black (index 0)).
 */
void SoWxRenderArea::setBackgroundIndex(int index)
{
  p_sceneMgr->setBackgroundIndex(index);
}


/**
 * Get the window background color when in color index mode.
 */
int SoWxRenderArea::getBackgroundIndex() const
{
  return p_sceneMgr->getBackgroundIndex();
}


/**
 * Set the overlay window background color index.
 * (default to 0 (clear color)).
 */
void SoWxRenderArea::setOverlayBackgroundIndex(int index)
{
  p_overlaySceneMgr->setBackgroundIndex(index);
}


/**
 * Get the overlay window background color index.
 */
int SoWxRenderArea::getOverlayBackgroundIndex() const
{
  return p_overlaySceneMgr->getBackgroundIndex();
}


/**
 * @todo Worry about color map later.
 * Loads the color map with the given colors.
 void SoWxRenderArea::setColorMap(int startIndex, int num,
 const SbColor *colors)
 {
 if (mapColors != NULL)
 free(mapColors);
 mapColors = (XColor *) malloc(sizeof(XColor) * num);
 mapColorNum = num;
 XColor *xcol = mapColors;
 for (int i=0; i<num; i++, xcol++) {
 xcol->red   = (unsigned short) (colors[i][0] * 65535);
 xcol->green = (unsigned short) (colors[i][1] * 65535);
 xcol->blue  = (unsigned short) (colors[i][2] * 65535);
 xcol->flags = DoRed|DoGreen|DoBlue;
 xcol->pixel = startIndex + i;
 }
  
 // now load those colors into the color map
 if (colorMap != 0)
 XStoreColors(getDisplay(), colorMap, mapColors, mapColorNum);
 }
*/


#ifdef OIV_COIN
static void syncPickViewport(SoSceneManager *sm)
{
  sm->getHandleEventAction()->setViewportRegion(
      sm->getGLRenderAction()->getViewportRegion());
}
#endif

/**
 * Set current viewport region to use for rendering.
 */
void SoWxRenderArea::setViewportRegion(const SbViewportRegion &newRegion) 
{
  p_sceneMgr->getGLRenderAction()->setViewportRegion(newRegion);
#ifdef OIV_COIN
  syncPickViewport(p_sceneMgr);
#endif
}


/**
 * Get current viewport region to use for rendering.
 */
const SbViewportRegion & SoWxRenderArea::getViewportRegion() const
{
  return p_sceneMgr->getGLRenderAction()->getViewportRegion();
}


/**
 * Set the transparency type.
 */
void SoWxRenderArea::setTransparencyType(SoGLRenderAction::TransparencyType type)
{
  p_fellBack = false;   // every request is a fresh scene: measure again
  p_requestedTransp = type;
  p_transpRequested = true;
  applyTransparency();
  requestRedraw();
}


void SoWxRenderArea::setQuickTransparency(bool quick)
{
  if (quick == p_quickTransp) return;
  p_quickTransp = quick;
  applyTransparency();
}


void SoWxRenderArea::setBlendInsteadOfStipple(bool on)
{
  if (on == p_blendNoStipple) return;
  p_blendNoStipple = on;
  applyTransparency();
  requestRedraw();
}


void SoWxRenderArea::setFallbackCallback(FallbackCallback cb, void *data)
{
  p_fallbackCB = cb;
  p_fallbackCBData = data;
}


// SCREEN_DOOR is what the lobes ask for; in Coin builds that means accurate
// (depth-peeled) blending unless something rules it out.
void SoWxRenderArea::applyTransparency()
{
  p_drawnNode = 0;   // the scene has to be drawn again, though no node changed
  SoGLRenderAction *a = p_sceneMgr->getGLRenderAction();
  if (getenv("ECCE_DEBUG_TRANSPARENCY"))
    fprintf(stderr, "[TRANSPARENCY] request=%d quick=%d noAlpha=%d fellBack=%d\n",
            (int)p_requestedTransp, (int)p_quickTransp, (int)p_noAlpha,
            (int)p_fellBack);
  // With polyhedra shown, additive blending (what the orbital panels ask
  // for as they hide their lobes) would wash the faces out on white: it is
  // drawn as a lobe request instead.
  // Nothing transparent asked for yet: the single-pass mode the viewer was
  // built with, not six peeling passes over an opaque scene.
  if (!p_transpRequested && !p_blendNoStipple) {
    a->setTransparencyType(SoGLRenderAction::SCREEN_DOOR);
    return;
  }
  SoGLRenderAction::TransparencyType req = p_requestedTransp;
  if (p_blendNoStipple &&
      (req == SoGLRenderAction::ADD || req == SoGLRenderAction::DELAYED_ADD ||
       req == SoGLRenderAction::SORTED_OBJECT_ADD))
    req = SoGLRenderAction::SCREEN_DOOR;
#ifdef OIV_COIN
  if (req == SoGLRenderAction::SCREEN_DOOR &&
      !p_quickTransp && !p_noAlpha && !p_fellBack && !p_softwareGL) {
    a->setTransparencyType(SoGLRenderAction::SORTED_LAYERS_BLEND);
    a->setSortedLayersNumPasses(6);   // measured: 4 passes miss ~5% of overlaps
    p_recentCount = 0;
    return;
  }
#endif
  if (req == SoGLRenderAction::SCREEN_DOOR && p_blendNoStipple) {
    a->setTransparencyType(SoGLRenderAction::SORTED_OBJECT_BLEND);
    return;
  }
  a->setTransparencyType(req);
}


// Called with each frame's time while peeling is active.  A median of five
// frames keeps one slow first frame (shader and context setup) from
// tripping it; the switch is one-way until the mode is requested again.
void SoWxRenderArea::timeFrame(double ms)
{
  static double limit = -2;
  if (limit < -1) {
    const char *e = getenv("ECCE_TRANSPARENCY_FALLBACK_MS");
    limit = (e && *e) ? atof(e) : 100.0;
  }
  if (limit <= 0) return;

  p_recentMs[p_recentCount++ % 5] = ms;
  if (p_recentCount < 5) return;
  double v[5];
  for (int i = 0; i < 5; i++) v[i] = p_recentMs[i];
  std::sort(v, v + 5);
  if (v[2] <= limit) return;

  p_fellBack = true;
  applyTransparency();
  if (p_fallbackCB) p_fallbackCB(p_fallbackCBData);
}



/**
 * Get the transparency type.
 */
SoGLRenderAction::TransparencyType SoWxRenderArea::getTransparencyType() const
{
  return p_sceneMgr->getGLRenderAction()->getTransparencyType();
}


/**
 * Set antialiasing on GL rendering action.
 */
void SoWxRenderArea::setAntialiasing(SbBool smoothing, int numPasses)
{
  SoGLRenderAction *ra = getGLRenderAction();

  if (smoothing == ra->isSmoothing() && numPasses == ra->getNumPasses())
    return;
    
  // The visual needs to change if we are now enabling or disabling
  // the accumulation buffer
  SbBool needToChangeVisual = ((numPasses >  1 && ra->getNumPasses() == 1) ||
                               (numPasses == 1 && ra->getNumPasses() >  1));
  
  // now create a visual with the right info - this tries to
  // preserve as many setting as the original visual, with just
  // the antialiasing changed.
  if (needToChangeVisual) {
  }
  else // only the number of passes changed, so just redraw
    requestRedraw();
  
  // finally set the stuff on the render action
  p_sceneMgr->setAntialiasing(smoothing, numPasses);
}


/**
 * Get antialiasing on GL rendering action.
 */
void SoWxRenderArea::getAntialiasing(SbBool &smoothing, int &numPasses) const
{
  p_sceneMgr->getAntialiasing(smoothing, numPasses);
}


/**
 * Set clearFirst flag.
 * Enable/prevent window clearing from happening before a rendering
 * starts (default is clearBeforeRender TRUE).
 */
void SoWxRenderArea::setClearBeforeRender(SbBool trueOrFalse)
{
  p_clearFirst = trueOrFalse;
}


/**
 * Get clearFirst flag.
 */
SbBool SoWxRenderArea::isClearBeforeRender() const
{
  return p_clearFirst;
}


/**
 * Set clearOverlayFirst flag.
 */
void SoWxRenderArea::setClearBeforeOverlayRender(SbBool trueOrFalse)
{
  p_clearOverlayFirst = trueOrFalse;
}


/**
 * Get clearOverlayFirst flag.
 */
SbBool SoWxRenderArea::isClearBeforeOverlayRender() const
{
  return p_clearOverlayFirst;
}


/**
 * Turn auto-redraw on or off. If turning on, then activate the scene
 * sensor.
 */
void SoWxRenderArea::setAutoRedraw(SbBool flag)
{
  if (flag == p_autoRedraw)
    return;
  
  p_autoRedraw = flag;
  
  if (p_autoRedraw) {
    if (isVisible())
      activate();
  }
  else
    deactivate();
}


/**
 * Get autoRedraw flag.
 */
SbBool SoWxRenderArea::isAutoRedraw() const
{
  return p_autoRedraw;
}


/**
 * Set the priority of the redraw sensor.
 */
void SoWxRenderArea::setRedrawPriority(uint32_t priority)
{
  p_sceneMgr->setRedrawPriority(priority);
  p_overlaySceneMgr->setRedrawPriority(priority);
}


/**
 * Get the priority of the redraw sensor.
 */
uint32_t SoWxRenderArea::getRedrawPriority() const
{
  return p_sceneMgr->getRedrawPriority();
}


/**
 * Get the default priority number.
 */
uint32_t SoWxRenderArea::getDefaultRedrawPriority()
{
  return SoSceneManager::getDefaultRedrawPriority();
}


/**
 * Calling this forces the render area to be redrawn now.
 * It is not necessary to call this method if auto redraw is enabled
 * (which is the default).
 */
void SoWxRenderArea::render()
{
  // @todo Replace it with Refresh()?
  redraw();
}


/**
 * Calling this forces the render area to be redrawn now.
 * It is not necessary to call this method if auto redraw is enabled
 * (which is the default).
 */
void SoWxRenderArea::renderOverlay()
{
  // @todo Replace it with Refresh()?
  redrawOverlay();
}


//  From this many milliseconds on a drawing is not repeated without a reason.
static const long SLOW_DRAWING = 50;


// ECCE_DEBUG_DRAW=2: who asked for a drawing, in the form of the stall log.
static void traceAsk(const char *what)
{
#ifdef __GLIBC__
  static const bool on = getenv("ECCE_DEBUG_DRAW") &&
                         atoi(getenv("ECCE_DEBUG_DRAW")) > 1;
  if (!on) return;
  void *frames[24];
  const int n = backtrace(frames, 24);
  fprintf(stderr, "[DRAWASK] %s\t", what);
  for (int i = 2; i < n; i++) {
    Dl_info info;
    if (!dladdr(frames[i], &info) || !info.dli_fname) continue;
    const char *base = strrchr(info.dli_fname, '/');
    fprintf(stderr, "%s%s+0x%lx", i > 2 ? " < " : "",
            base ? base + 1 : info.dli_fname,
            (unsigned long)((char *)frames[i] - (char *)info.dli_fbase));
  }
  fprintf(stderr, "\n");
#else
  (void)what;
#endif
}


static void makeFrameOpaque(const void *area, const SbColor &bg, int w, int h);


void SoWxRenderArea::requestRedraw()
{
  p_drawnNode = 0;
  if (p_holds) { p_drawOwed = true; return; }
  if (p_settling) return;   // settled() asks again
  traceAsk("request");
  p_sceneMgr->scheduleRedraw();
}


void SoWxRenderArea::Refresh(bool eraseBackground, const wxRect *rect)
{
  p_drawnNode = 0;
  if (p_holds) { p_drawOwed = true; return; }
  p_settling = false;
  traceAsk("refresh");
  wxGLCanvas::Refresh(eraseBackground, rect);
}


void SoWxRenderArea::Update()
{
  if (!p_holds) wxGLCanvas::Update();
}


void SoWxRenderArea::releaseDrawing()
{
  if (p_holds == 0 || --p_holds > 0 || !p_drawOwed) return;
  p_drawOwed = false;
  //  Not drawn at once: the panels that come and go now change the size of
  //  the view, and those changes share this drawing.
  p_settling = true;
  p_resizeRedraw.StartOnce(100);
}


void SoWxRenderArea::settled()
{
  p_settling = false;
  //  Drawn meanwhile: only the window's buffer may still have the old size
  //  (#275), and a paint brings that up to date.
  if (sceneIsDrawn() && !p_windowResized) wxGLCanvas::Refresh(false);
  else requestRedraw();
}


//  The finished frame, still in the back buffer.
void SoWxRenderArea::keepPicture()
{
  if (!isDoubleBuffer() || p_glxSize[0] <= 0 || p_glxSize[1] <= 0) return;
  glPushAttrib(GL_TEXTURE_BIT | GL_PIXEL_MODE_BIT);
  glReadBuffer(GL_BACK);
  const bool fresh = p_picture == 0 || p_pictureSize != p_glxSize;
  if (p_picture == 0) glGenTextures(1, &p_picture);
  glBindTexture(GL_TEXTURE_2D, p_picture);
  if (fresh) {
    while (glGetError() != GL_NO_ERROR) { }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 0, 0, p_glxSize[0], p_glxSize[1], 0);
    p_pictureSize = p_glxSize;
    if (glGetError() != GL_NO_ERROR) p_pictureSize.setValue(0, 0);
  } else
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, p_glxSize[0], p_glxSize[1]);
  glPopAttrib();
}


//  The last frame at the top left of the view, the background around it.
void SoWxRenderArea::showPicture()
{
  const float w = p_glxSize[0], h = p_glxSize[1];
  const float pw = p_pictureSize[0], ph = p_pictureSize[1];
  const SbColor bg = getBackgroundColor();
  glPushAttrib(GL_ALL_ATTRIB_BITS);
  glDisable(GL_SCISSOR_TEST);
  glViewport(0, 0, p_glxSize[0], p_glxSize[1]);
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  glClearColor(bg[0], bg[1], bg[2], 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);
  if (p_picture != 0 && pw > 0) {
    glMatrixMode(GL_TEXTURE);
    glPushMatrix();
    glLoadIdentity();
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0, w, 0, h, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glDisable(GL_LIGHTING);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_FOG);
    glDisable(GL_POLYGON_STIPPLE);
    glDisable(GL_TEXTURE_GEN_S);
    glDisable(GL_TEXTURE_GEN_T);
    for (int i = 0; i < 6; i++) glDisable(GL_CLIP_PLANE0 + i);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, p_picture);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0); glVertex2f(0, h - ph);
    glTexCoord2f(1, 0); glVertex2f(pw, h - ph);
    glTexCoord2f(1, 1); glVertex2f(pw, h);
    glTexCoord2f(0, 1); glVertex2f(0, h);
    glEnd();
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_TEXTURE);
    glPopMatrix();
  }
  glPopAttrib();
  makeFrameOpaque(this, bg, p_glxSize[0], p_glxSize[1]);
  glFlush();
  SwapBuffers();
}


/**
 * Schedule a redraw to happen sometime soon.
 */
void SoWxRenderArea::scheduleRedraw()
{
  p_drawnNode = 0;   // an explicit request always draws
  if (isAutoRedraw())
    requestRedraw();
  else {
    //    redraw();
    Refresh(false);
  }
  Update();
}


/**
 * Schedule a redraw to happen sometime soon.
 */
void SoWxRenderArea::scheduleOverlayRedraw()
{
  if (isAutoRedraw())
    p_overlaySceneMgr->scheduleRedraw();
  else
    redrawOverlay();
}


/**
 * Convenience to set up the redraw mechansim whenever the selection changes.
 */
void SoWxRenderArea::redrawOnSelectionChange(SoSelection *s)
{
  // Ref the new selection node
  if (s != NULL)
    s->ref();
  
  // Remove our callback from old selection node
  if (p_selection != NULL) {
    p_selection->removeChangeCallback(SoWxRenderArea::selectionChangeCB, this);
    
    // Unref the old selection node
    p_selection->unref(); 
  }
  
  p_selection = s;
  
  // Add our callback to this selection node. (We've already ref'd this new sel node)
  if (p_selection != NULL)
    p_selection->addChangeCallback(SoWxRenderArea::selectionChangeCB, this);
}


/**
 * Convenience to set up the redraw mechansim whenever the selection changes.
 */
void SoWxRenderArea::redrawOverlayOnSelectionChange(SoSelection *s)
{
  // Remove our callback from old selection node
  if (p_overlaySelection != NULL)
    p_overlaySelection->removeChangeCallback(SoWxRenderArea::overlaySelectionChangeCB, this);

  p_overlaySelection = s;
  
  // Add our callback to this selection node
  if (p_overlaySelection != NULL)
    p_overlaySelection->addChangeCallback(SoWxRenderArea::overlaySelectionChangeCB, this);
}


/**
 * Call this convenience method to have this render area redraw
 * whenever the selection list changes in the passed node. This
 * is useful if using a highlight render action like the
 * SoBoxHighlightRenderAction to correctly render whenever the
 * selection changes. Pass NULL to turn this off.
 */
void SoWxRenderArea::setEventCallback(SoWxRenderAreaEventCB *fcn, void * userData)
{
  p_appEventHandler = fcn;
  p_appEventHandlerData = userData;
}


/**
 * Set the scene manager.
 */
void SoWxRenderArea::setSceneManager(SoSceneManager *sm)
{
  p_sceneMgr = sm;
}


/**
 * Get the scene manager.
 */
SoSceneManager * SoWxRenderArea::getSceneManager() const
{
  return p_sceneMgr;
}


/**
 * Set the overlay scene manager.
 */
void SoWxRenderArea::setOverlaySceneManager(SoSceneManager *sm)
{
  p_overlaySceneMgr = sm;
}


/**
 * Get the overlay scene manager.
 */
SoSceneManager * SoWxRenderArea::getOverlaySceneManager() const
{
  return p_overlaySceneMgr;
}


/**
 * Set the GL render action.
 */
void SoWxRenderArea::setGLRenderAction(SoGLRenderAction *ra)
{
  p_sceneMgr->setGLRenderAction(ra);
}


/**
 * Get the GL render action.
 */
SoGLRenderAction * SoWxRenderArea::getGLRenderAction() const
{
  return p_sceneMgr->getGLRenderAction();
}


/**
 * Set the overlay GL render action.
 */
void SoWxRenderArea::setOverlayGLRenderAction(SoGLRenderAction *ra)
{
  p_overlaySceneMgr->setGLRenderAction(ra);
}


/**
 * Get the overlay GL render action.
 */
SoGLRenderAction * SoWxRenderArea::getOverlayGLRenderAction() const
{
  return p_overlaySceneMgr->getGLRenderAction();
}


void SoWxRenderArea::setRubberBand(bool on, short x0, short y0, short x1,
                                   short y1)
{
  if (!on && !p_band) return;
  p_band = on;
  p_bandX0 = x0; p_bandY0 = y0; p_bandX1 = x1; p_bandY1 = y1;
  Refresh(false);
}


//  The canvas asks for an alpha channel (depth peeling) and Coin clears it to
//  0, which leaves the background of every frame transparent: a compositing
//  X server then shows what lies beneath the GL window instead of the
//  background colour, black while a slow load keeps GTK from painting (#999).
//  ECCE_TEST_RENDER_CORNER=1 reports a corner pixel of each frame, before and
//  after, for tests/apps/render_alpha_test.py.
static void makeFrameOpaque(const void *area, const SbColor &bg, int w, int h)
{
  static const bool report = getenv("ECCE_TEST_RENDER_CORNER") != 0;
  GLubyte before[4] = { 0, 0, 0, 0 };
  if (report) glReadPixels(1, 1, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, before);

  GLboolean mask[4];
  GLfloat clear[4];
  glGetBooleanv(GL_COLOR_WRITEMASK, mask);
  glGetFloatv(GL_COLOR_CLEAR_VALUE, clear);
  const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
  if (scissor) glDisable(GL_SCISSOR_TEST);
  glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
  glClearColor(0, 0, 0, 1);
  glClear(GL_COLOR_BUFFER_BIT);
  glColorMask(mask[0], mask[1], mask[2], mask[3]);
  glClearColor(clear[0], clear[1], clear[2], clear[3]);
  if (scissor) glEnable(GL_SCISSOR_TEST);

  if (report) {
    GLubyte after[4] = { 0, 0, 0, 0 };
    glReadPixels(1, 1, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, after);
    fprintf(stderr, "RENDER_CORNER before %d %d %d %d after %d %d %d %d "
            "area %p bg %.2f %.2f %.2f size %dx%d\n",
            before[0], before[1], before[2], before[3],
            after[0], after[1], after[2], after[3],
            area, bg[0], bg[1], bg[2], w, h);
  }
}


//  Drawn in the GL frame itself, after the scene, so it works the same on
//  X11 and XWayland and needs no overlay planes.
void SoWxRenderArea::drawRubberBand()
{
  GLint vp[4];
  glGetIntegerv(GL_VIEWPORT, vp);
  glPushAttrib(GL_ALL_ATTRIB_BITS);
  glMatrixMode(GL_PROJECTION);
  glPushMatrix();
  glLoadIdentity();
  glOrtho(0, vp[2], 0, vp[3], -1, 1);
  glMatrixMode(GL_MODELVIEW);
  glPushMatrix();
  glLoadIdentity();
  glDisable(GL_LIGHTING);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_TEXTURE_2D);
  glDisable(GL_CULL_FACE);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  const float x0 = p_bandX0 + 0.5f, y0 = p_bandY0 + 0.5f;
  const float x1 = p_bandX1 + 0.5f, y1 = p_bandY1 + 0.5f;
  glColor4f(0.0f, 0.45f, 0.70f, 0.15f);
  glBegin(GL_QUADS);
  glVertex2f(x0, y0); glVertex2f(x1, y0); glVertex2f(x1, y1); glVertex2f(x0, y1);
  glEnd();
  glLineWidth(2.0f);
  glColor4f(0.90f, 0.62f, 0.0f, 1.0f);
  glBegin(GL_LINE_LOOP);
  glVertex2f(x0, y0); glVertex2f(x1, y0); glVertex2f(x1, y1); glVertex2f(x0, y1);
  glEnd();
  glMatrixMode(GL_PROJECTION);
  glPopMatrix();
  glMatrixMode(GL_MODELVIEW);
  glPopMatrix();
  glPopAttrib();
}


/**
 * This routine draws the scene graph (called by expose events and the
 * scene graph sensor)
 * @todo Many changeds in this function. Wonder if content should be moved into OnPaint
 */
void SoWxRenderArea::redraw()
{
  if (!isVisible() || p_waitForExpose || p_stopped)
    return;

  wxPaintDC dc(this);

#ifndef __WXMOTIF__
  if (!p_glContext) return;
#endif

  //  Never attach the context to a canvas larger than the screen; OnSize()
  //  shrinks it and the size change brings another paint.
  wxSize capped;
  if (exceedsCap(this, &capped))
    return;

  //  Drawing with no current context renders into whichever one is current.
  if (!SetCurrent(*p_glContext))
    return;
  //  The toolkit paints this canvas whenever anything around it changes.  A
  //  large scene that is on screen, or one about to change, is not drawn
  //  again for that (#343).
  if (isDoubleBuffer() && !p_drawToFrontBuffer &&
      (p_holds || p_settling ||
       (p_drawMs >= SLOW_DRAWING && sceneIsDrawn() && !p_windowResized &&
        p_picture != 0 && p_pictureSize == p_glxSize))) {
    showPicture();
    return;
  }
  traceAsk("draw");
  const wxLongLong started = wxGetLocalTimeMillis();
  debugViewerSize(this, "paint", p_glxSize);

  //  ECCE_DEBUG_GL_VISUAL=1 reports, once, what visual this canvas
  //  actually got.  No GL attributes are requested anywhere -- the whole
  //  GLX_RGBA / depth / accum / stencil block further down is commented
  //  out behind "@todo Work on visual stuff later" -- so the canvas takes
  //  whatever the platform hands it, and that need not be the same under
  //  X11 and XWayland.
  //
  //  For issue #83, the uniform green hue seen only on a Wayland session:
  //  RGBA_MODE is the one to read.  ECCE still has live colour-index code
  //  (isRGBMode() is tested a few lines below, and calls glClearIndex when
  //  it is false), and a canvas that ends up indexed without a colormap
  //  looks exactly like one flat colour.  The offscreen thumbnail renders
  //  correctly from the same scene graph, so the difference is here.
  static bool reportedVisual = false;
  if (!reportedVisual && getenv("ECCE_DEBUG_GL_VISUAL")) {
    reportedVisual = true;
    GLboolean rgbaMode = GL_FALSE, doubleBuf = GL_FALSE, stereo = GL_FALSE;
    GLint r = 0, g = 0, b = 0, a = 0, depth = 0, stencil = 0, idx = 0;
    glGetBooleanv(GL_RGBA_MODE, &rgbaMode);
    glGetBooleanv(GL_DOUBLEBUFFER, &doubleBuf);
    glGetBooleanv(GL_STEREO, &stereo);
    glGetIntegerv(GL_RED_BITS, &r);
    glGetIntegerv(GL_GREEN_BITS, &g);
    glGetIntegerv(GL_BLUE_BITS, &b);
    glGetIntegerv(GL_ALPHA_BITS, &a);
    glGetIntegerv(GL_DEPTH_BITS, &depth);
    glGetIntegerv(GL_STENCIL_BITS, &stencil);
    glGetIntegerv(GL_INDEX_BITS, &idx);
    const GLubyte *vendor   = glGetString(GL_VENDOR);
    const GLubyte *renderer = glGetString(GL_RENDERER);
    const GLubyte *version  = glGetString(GL_VERSION);
    printf("[GLVISUAL] vendor   : %s\n", vendor   ? (const char*)vendor   : "?");
    printf("[GLVISUAL] renderer : %s\n", renderer ? (const char*)renderer : "?");
    printf("[GLVISUAL] version  : %s\n", version  ? (const char*)version  : "?");
    printf("[GLVISUAL] RGBA_MODE=%d  INDEX_BITS=%d   <- indexed would be 0/nonzero\n",
           (int)rgbaMode, (int)idx);
    printf("[GLVISUAL] rgba bits=%d/%d/%d/%d  depth=%d  stencil=%d\n",
           (int)r, (int)g, (int)b, (int)a, (int)depth, (int)stencil);
    printf("[GLVISUAL] doublebuffer=%d  stereo=%d\n",
           (int)doubleBuf, (int)stereo);
    printf("[GLVISUAL] ECCE isRGBMode()=%d  isDoubleBuffer()=%d\n",
           isRGBMode() ? 1 : 0, isDoubleBuffer() ? 1 : 0);
    fflush(stdout);
  }

  // @todo Not here in Xt version. Wonder if should be done in GLWidget.
  glEnable(GL_DEPTH_TEST);

  if (p_drawToFrontBuffer && isDrawToFrontBufferEnable() && isDoubleBuffer()) {
    if (isRGBMode()) {
      SbColor color = getBackgroundColor();
      glClearColor(color[0], color[1], color[2], 0);
    } else
      glClearIndex(getBackgroundIndex());
    glClear(GL_COLOR_BUFFER_BIT);
    SwapBuffers();
    
    glReadBuffer(GL_FRONT); // Needed for acbuf antialiasing
    glDrawBuffer(GL_FRONT);
  }
  
  if (p_windowResized) {
    sizeChanged(p_glxSize);
    p_windowResized = false;
  }
  
  if (!GLPath::known())
    GLPath::record((const char*)glGetString(GL_RENDERER),
                   (const char*)glGetString(GL_VENDOR),
                   (const char*)glGetString(GL_VERSION));
  // Overlay text is drawn in framebuffer pixels.  wxMSW reports content
  // scale 1 even at 200 %, where the text needs the DPI factor.
  double textScale = GetContentScaleFactor();
#ifdef __WXMSW__
  if (GetDPIScaleFactor() > textScale) textScale = GetDPIScaleFactor();
#endif
  GLPath::setContentScaleFactor(textScale);
#ifdef OIV_COIN
  if (!p_alphaChecked) {
    p_softwareGL = GLPath::software();
    GLint alphaBits = 0;
    glGetIntegerv(GL_ALPHA_BITS, &alphaBits);
    p_alphaChecked = true;
    if (getenv("ECCE_DEBUG_TRANSPARENCY"))
      fprintf(stderr, "[TRANSPARENCY] first frame alpha bits=%d\n", (int)alphaBits);
    if (alphaBits < 8) { p_noAlpha = true; applyTransparency(); }
    //  A request made before this frame could not know the renderer, and
    //  would keep the six passes until five slow frames had been drawn.
    else if (p_softwareGL) applyTransparency();
    if (getenv("ECCE_DEBUG_TRANSPARENCY"))
      fprintf(stderr, "[TRANSPARENCY] first frame software=%d peeling=%d\n",
              (int)p_softwareGL,
              (int)(p_sceneMgr->getGLRenderAction()->getTransparencyType()
                    == SoGLRenderAction::SORTED_LAYERS_BLEND));
  }
  const bool peeling = p_sceneMgr->getGLRenderAction()->getTransparencyType()
                       == SoGLRenderAction::SORTED_LAYERS_BLEND;
  wxLongLong t0 = peeling ? wxGetLocalTimeMillis() : wxLongLong(0);
  actualRedraw();
  if (peeling) {
    glFinish();
    timeFrame((wxGetLocalTimeMillis() - t0).ToDouble());
  }
#else
  actualRedraw();
#endif
  if (p_frameCB) p_frameCB(p_frameCBData);
  if (p_band) drawRubberBand();
  if (isRGBMode())
    makeFrameOpaque(this, getBackgroundColor(), p_glxSize[0], p_glxSize[1]);

  keepPicture();

  // swap those buffers!
  if (isDoubleBuffer()) {
    if (p_drawToFrontBuffer && isDrawToFrontBufferEnable()) {
      // no need to swap here - instead restore the buffer and 
      // clear the flag now that we have drawn to the front buffer
      glReadBuffer(GL_BACK); // Needed for acbuf antialiasing
      glDrawBuffer(GL_BACK);
      glFlush();
    }
    else {
      glFlush();
      SwapBuffers();
    }
  }
  else
    glFlush();
  
  // ECCE_DEBUG_DRAW=1: one line per drawing of the scene, to count them;
  // =2 also prints who asked for each.
  static const bool traceDraw = getenv("ECCE_DEBUG_DRAW") != 0;
  p_drawMs = (wxGetLocalTimeMillis() - started).ToLong();
  if (traceDraw)
    fprintf(stderr, "[DRAW] %p %ld ms\n", (void *)this, p_drawMs);

  // clear this flag now that we have drawn
  p_drawToFrontBuffer = false;

  // load the color map
  //  if (! isRGBMode() && colorMap != 0 && mapColorNum != 0)

  //  glEnable(GL_DEPTH_TEST);

  /*
    glDrawBuffer(GL_FRONT);
    glDisable(GL_CULL_FACE);

    glEnable(GL_DITHER);
    glShadeModel(GL_SMOOTH);
    glHint(GL_PERSPECTIVE_CORRECTION_HINT, GL_FASTEST);
    glHint(GL_POLYGON_SMOOTH_HINT, GL_FASTEST);

    glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
    glEnable(GL_COLOR_MATERIAL);

  */

}


/**
 * Have the scene manager redraw the scene.
 */
void SoWxRenderArea::actualRedraw()
{
#ifdef SOWXDEBUG
  cerr << "Enter SoWxRenderArea::actualRedraw()\n";
#endif

  SoWxViewer * viewer = dynamic_cast<SoWxViewer*>(GetParent());
  if (viewer) {
    viewer->actualRedraw();
  }
  else {
    noteDrawnScene();
    p_sceneMgr->render(p_clearFirst);
  }

#ifdef SOWXDEBUG
  cerr << "Leave SoWxRenderArea::actualRedraw()\n";
#endif
}


/**
 * This routine draws the scene graph for the overlay bit planes (called
 * by the expose event and scene graph sensor).
 */
void SoWxRenderArea::redrawOverlay()
{
  // @todo Need fix.
}


/**
 * Have the scene manager redraw the overlay scene.
 */
void SoWxRenderArea::actualOverlayRedraw()
{
  p_overlaySceneMgr->render(p_clearOverlayFirst);
}


/**
 * Process the passed wx event.
 * Pass to viewer first. Used to go through virtual function.
 */
void SoWxRenderArea::processEvent( wxEvent * event )
{
#ifdef SOWXDEBUG
  cerr << "Enter SoWxRenderArea::processEvent\n";
#endif

  // check if app wants the event...
  if (invokeAppCB(event))
    return;

  // Let the viewer handler it if exist. Otherwise pass to scene
  SoWxViewer * viewer = dynamic_cast<SoWxViewer*>(GetParent());
  if (viewer)
    viewer->processEvent(event);
  else
    processRenderAreaEvent( event );

#ifdef SOWXDEBUG
  cerr << "Leave SoWxRenderArea::processEvent\n";
#endif
}


/**
 * Process the passed wx event.
 */
void SoWxRenderArea::processRenderAreaEvent( wxEvent * event )
{
  // send it to the scene

  // to do this, translate the wx event to an SoEvent
  // by finding a device to perform the translation 

  const SoEvent *soevent = NULL;
  for (int i = 0; (soevent == NULL) && (i < p_deviceList->getLength()); i++) {
    SoWxDevice *device = (SoWxDevice *) (*p_deviceList)[i];
    soevent = device->translateEvent(event);
  }

  // no device found, so return...
  if (! soevent)
    return;
  
  // now send the event first to the overlay scene graph, elses to
  // the regular scene graph.
  SbBool handled = p_overlaySceneMgr->processEvent(soevent);
  if (! handled) {
    p_sceneMgr->processEvent(soevent);
    
    // now check to make sure that we updated the handle event action
    // with the current window the very first time. This is needed
    // because the SoState does not exists until the action is
    // applied, and we only update those during enter/leave notify.
    if (p_firstEvent) {
      SoState *state = p_sceneMgr->getHandleEventAction()->getState();
      if (state) {
        // @todo Not there yet.
        // SoWindowElement::set(state, getNormalWindow(), 
        //  getNormalContext(), getDisplay(), getGLRenderAction());
        p_firstEvent = false;
      }
    }
  }
}


/**
 * Initialize the GLX window for rendering.
 * glXMakeCurrent() should have been called before invoking this routine.
 * @todo Need fix.
 */
void SoWxRenderArea::initGraphic()
{
  p_sceneMgr->reinitialize();
  p_sceneMgr->setRGBMode(isRGBMode());

#ifdef OIV_COIN
  p_sceneMgr->getGLRenderAction()->setCacheContext(p_cacheContext);
#endif

}


/**
 * Initialize the GLX window for rendering.
 * glXMakeCurrent() should have been called before invoking this routine.
 * @todo Need fix.
 */
void SoWxRenderArea::initOverlayGraphic()
{
  p_overlaySceneMgr->reinitialize();
  p_overlaySceneMgr->setRGBMode(false);
#ifdef OIV_COIN
  p_overlaySceneMgr->getGLRenderAction()->setCacheContext(p_cacheContext);
#endif

}


/**
 * Called by the base class (SoWxGLWidget) when the widget has changed size.
 */
void SoWxRenderArea::sizeChanged(const SbVec2s &newSize)
{
  p_sceneMgr->setWindowSize(newSize);
  p_overlaySceneMgr->setWindowSize(newSize);
#ifdef OIV_COIN
  // Coin's setWindowSize sizes only the render action; the handle-event
  // action keeps its 400x400 default, so its ray pick missed every atom.
  syncPickViewport(p_sceneMgr);
  syncPickViewport(p_overlaySceneMgr);
#endif
  
  // tell each device the new window size
  for (int i = 0; i < p_deviceList->getLength(); i++) {
    SoWxDevice *device = (SoWxDevice *) (*p_deviceList)[i];
    device->setWindowSize(newSize);
  }
}


/**
 * Redefine those generic virtual functions
 * @todo Are these from SoWxComponent?
 */
const char * SoWxRenderArea::getDefaultWidgetName() const
{
  return GetName().c_str();
}


const char * SoWxRenderArea::getDefaultTitle() const
{
  return "Wx RenderArea";
}


const char * SoWxRenderArea::getDefaultIconTitle() const
{
  return "Wx RenderArea";
}


/**
 * Invoke the app callback and return what the callback returns.
 */
SbBool SoWxRenderArea::invokeAppCB( wxEvent * event )
{
  // if app wants event, send event to application
  if (p_appEventHandler != NULL)
    return (*p_appEventHandler)(p_appEventHandlerData, event);
  else
    return false;
}


/**
 * Selection change callback. Called by inventor
 */
void SoWxRenderArea::selectionChangeCB(void *p, SoSelection *)
{
  ((SoWxRenderArea *)p)->scheduleRedraw();
}


/**
 * Overlay selection change callback. Called by inventor
 */
void SoWxRenderArea::overlaySelectionChangeCB(void *p, SoSelection *)
{
  ((SoWxRenderArea *)p)->scheduleOverlayRedraw();
}


void SoWxRenderArea::noteDrawnScene()
{
  frametiming::add("renders", 1);   // a count, not a time
  SoNode *scene = p_sceneMgr->getSceneGraph();
  p_drawnNode = scene ? (uint64_t)scene->getNodeId() : 0;
  p_drawnBackground = p_sceneMgr->getBackgroundColor();
}


bool SoWxRenderArea::sceneIsDrawn() const
{
  SoNode *scene = p_sceneMgr->getSceneGraph();
  return scene && p_drawnNode == (uint64_t)scene->getNodeId() &&
         p_drawnBackground == p_sceneMgr->getBackgroundColor();
}


/**
 * Render callback. Called by inventor
 */
void SoWxRenderArea::renderCB(void *p, SoSceneManager *)
{
  // @todo Direct calling render won't work. Need to call refresh instead
#ifdef SOWXDEBUG
  cerr << "Enter SoWxRenderArea::renderCB()\n";
#endif

  SoWxRenderArea * renderArea = (SoWxRenderArea *)(p);
  if (renderArea) {
    // Issue #99 diagnostic, on the same switch as GTStepCmd's own trace
    // (ECCE_DEBUG_GEOMTRACE=1) so one run answers the remaining question.
    // GTStepCmd is known to run with changing coordinates, and
    // SGFragment::getAtomCoordinates() reads TAtm live rather than from a
    // cached copy -- so if this callback does NOT appear on a step, the
    // scene-graph change never reached the scene manager at all and the
    // repaint path is innocent. If it DOES appear, a repaint really
    // happened and the stale picture can only be a render cache.
    static int trace = -1;
    if (trace < 0) trace = (getenv("ECCE_DEBUG_GEOMTRACE") != 0) ? 1 : 0;
    if (trace) {
      std::cerr << "[RENDERCB] inPaint=" << (renderArea->p_inPaint ? 1 : 0)
           << " -> " << (renderArea->p_inPaint ? "deferred" : "refresh")
           << std::endl;
    }

    if (renderArea->sceneIsDrawn() || renderArea->p_settling) return;

    if (!renderArea->p_inPaint) {
      renderArea->Refresh(false);
      renderArea->Update();
    } else {
      // A paint is already in flight (e.g. this callback re-entered from
      // inside OnPaint's own redraw()/Update() call) -- Inventor's sensor
      // has already fired and won't fire again on its own for this
      // change, so simply doing nothing here drops the redraw permanently
      // rather than deferring it. Record that one more redraw is owed;
      // OnPaint() below checks this flag once it's done and retries.
      renderArea->p_redrawPending = true;
    }
  }

#ifdef SOWXDEBUG
  cerr << "Leave SoWxRenderArea::renderCB()\n";
#endif
}


/**
 * Overlay render callback. Called by inventor
 */
void SoWxRenderArea::renderOverlayCB(void *p, SoSceneManager *)
{
  ((SoWxRenderArea *)p)->redrawOverlay();
}


/**
 * Called whenever the component becomes visible or not
 */
void SoWxRenderArea::visibilityChangeCB(void *pt, SbBool visible)
{
  SoWxRenderArea *p = (SoWxRenderArea *)pt;
  
  if (visible)
    p->activate();
  else {
    // we are becoming hidden - so wait for an expose event
    // (which we now will come later) before enabling a redraw to
    // prevent too many redraws (scene graph changes + expose)
    p->p_waitForExpose = true;
    
    p->deactivate();
  }
}


/**
 * Attach the sensor (if necessary).
 */
void SoWxRenderArea::activate()
{
#ifdef SOWXDEBUG
  cerr << "Enter SoWxRenderArea::activate()\n";
#endif

  // if autoRedraw is off, then don't attach the scene sensor
  if (! p_autoRedraw)
    return;
  
  // Activate the scene manager
  p_sceneMgr->activate();
  p_overlaySceneMgr->activate();

#ifdef SOWXDEBUG
  cerr << "Leave SoWxRenderArea::activate()\n";
#endif
}


/**
 *
 */
void SoWxRenderArea::deactivate()
{
  p_sceneMgr->deactivate();
  p_overlaySceneMgr->deactivate();
}


/**
 *
 */
void SoWxRenderArea::constructorCommon(SbBool getMouseInput,
                                       SbBool getKeyboardInput,
                                       SbBool buildNow)
{
  // @todo May not need these two
  //  addVisibilityChangeCallback(visibilityChangeCB, this);
  //  setClassName(thisClassName);

  p_firstEvent = true;

  // set up the device list
  p_deviceList = new SbPList;

  // default devices
  if (getMouseInput) {
    p_mouseDevice = new SoWxMouse();
    p_deviceList->append(p_mouseDevice);
  }
  else
    p_mouseDevice = NULL;

  if (getKeyboardInput) {
    p_keyboardDevice = new SoWxKeyboard();
    p_deviceList->append(p_keyboardDevice);
  }
  else
    p_keyboardDevice = NULL;

  // local vars
  p_clearFirst = true;
  p_clearOverlayFirst = true;
  p_autoRedraw = true;
  p_selection = NULL;
  p_overlaySelection = NULL;
  // @todo What is it?
  //  p_deviceWidget = NULL;

  //  setSize(SbVec2s(400, 400));  // default size
  //  setBorder(TRUE);

  p_appEventHandler = NULL;

  p_sceneMgr = new SoSceneManager();
  p_sceneMgr->setRenderCallback(SoWxRenderArea::renderCB, this);
#ifdef OIV_COIN
  // Coin's render action starts in BLEND, Open Inventor's in SCREEN_DOOR;
  // the Builder relies on the latter (the MO lobes are stippled, not blended).
  p_sceneMgr->getGLRenderAction()->setTransparencyType(SoGLRenderAction::SCREEN_DOOR);
#endif
  p_requestedTransp = SoGLRenderAction::SCREEN_DOOR;
  p_transpRequested = false;
  p_quickTransp = false;
  p_blendNoStipple = false;
  p_noAlpha = false;
  p_alphaChecked = false;
  p_softwareGL = false;
  p_fellBack = false;
  p_recentCount = 0;
  p_fallbackCB = NULL;
  p_fallbackCBData = NULL;

  p_overlaySceneMgr = new SoSceneManager();
  p_overlaySceneMgr->setRenderCallback(SoWxRenderArea::renderOverlayCB, this);

  // @todo color map variables
  //  mapColors = overlayMapColors = NULL;
  //  mapColorNum = overlayMapColorNum = 0;

  //   if (buildNow)
  //     setBaseWidget(buildWidget(getParentWidget()));
}


/**
 *
 */
void SoWxRenderArea::OnMouse( wxMouseEvent& event )
{
  //  A press in the view takes the keyboard (Delete, Ctrl+C) from whatever
  //  panel control had it; wx does not do so for a GL canvas by itself.
  if (event.ButtonDown() && !HasFocus())
    SetFocus();
  processEvent(&event);
}


/**
 *
 */
void SoWxRenderArea::OnKeyboard( wxKeyEvent& event )
{
  processEvent(&event);
}


/**
 *
 */
void SoWxRenderArea::OnFocus( wxFocusEvent& event )
{
  processEvent(&event);
}


/**
 *
 */
void SoWxRenderArea::OnPaint( wxPaintEvent& WXUNUSED(event) )
{
#ifdef SOWXDEBUG
  cerr << "Enter SoWxRenderArea::OnPaint\n";
#endif

  p_inPaint = true;

  //  activate();
  redraw();
  // @todo Should also capture EVT_ICONIZE( FRAME::OnIconize )
  // and do deactive() waitForExpose=true etc.
  p_inPaint = false;

  // If a scene-graph change touched the graph while this paint was still
  // in flight, renderCB() couldn't act on it and set this flag instead of
  // silently dropping it (see renderCB() above) -- act on it now.
  if (p_redrawPending) {
    p_redrawPending = false;
    if (!sceneIsDrawn() && !p_settling) {
      Refresh(false);
      Update();
    }
  }

#ifdef SOWXDEBUG
  cerr << "Leave SoWxRenderArea::OnPaint\n";
#endif
}


/**
 *
 */
void SoWxRenderArea::OnSize(wxSizeEvent& event)
{
#ifdef SOWXDEBUG
  cerr << "Enter SoWxRenderArea::OnSize\n";
#endif

  // wx2.8's wxGLCanvas had a base OnSize() that was necessary to chain up to
  // on some platforms to keep the context valid; wx3.x's wxGLCanvas has no
  // such handler (context validity is handled differently now - see
  // p_glContext / SetCurrent() above), so there's nothing to chain to.
  event.Skip();

  wxSize capped;
  if (exceedsCap(this, &capped)) {
    SetSize(capped);
    return;
  }

  // The viewport is in framebuffer pixels, the client size in logical
  // units; on a Retina display a viewport of the client size filled only
  // the lower-left quarter.  Mouse positions are scaled to match.
  int w, h;
  GetClientSize(&w, &h);
  const double scale = GetContentScaleFactor();
  const SbVec2s before = p_glxSize;
  p_glxSize.setValue((short)std::lround(w * scale), (short)std::lround(h * scale));
  ChemDisplayParam::setLineWidthScale(scale);

  const bool slow = p_drawMs >= SLOW_DRAWING;
  if (!slow || p_glxSize != before) p_windowResized = true;
  debugViewerSize(this, "size", p_glxSize);
  
  //  cerr << "w: " << w << "    h: " << h << "\n";

  //  sizeChanged(p_glxSize);
  //  A layout changes the size several times; a large scene waits for the
  //  last one and shows its old picture until then.
  if (p_holds == 0 && (slow || p_settling)) {
    p_settling = true;
    wxGLCanvas::Refresh(false);
  } else
    requestRedraw();
  //  Under a compositing window manager the GL back buffer can follow the
  //  window only after this first frame, which then stays on screen at the
  //  old size (#275); one more frame once the resize has settled.
  p_resizeRedraw.StartOnce(150);

#ifdef SOWXDEBUG
  cerr << "Leave SoWxRenderArea::OnSize\n";
#endif
}


/**
 *
 */
void SoWxRenderArea::OnEraseBackground(wxEraseEvent& WXUNUSED(event))
{
#ifdef SOWXDEBUG
  cerr << "Enter/Leave SoWxRenderArea::OnEraseBackground\n";
#endif

  /* Do nothing, to avoid flashing on MSW */
}




















//////////////////////////////////////////////////////
// GLWidget stuff

/**
 *
 */
void SoWxRenderArea::setDrawToFrontBufferEnable(SbBool flag)
{
  p_enableDrawToFrontBuffer = flag;

  // clear the flag is disabled
  if (! p_enableDrawToFrontBuffer)
    p_drawToFrontBuffer = false;
}


/**
 *
 */
SbBool SoWxRenderArea::isDrawToFrontBufferEnable() const
{
  return p_enableDrawToFrontBuffer;
}


/**
 *
 */
SbBool SoWxRenderArea::isDrawToFrontBuffer() const
{
  return p_drawToFrontBuffer;
}


/**
 *
 */
void SoWxRenderArea::setDoubleBuffer(SbBool flag)
{
  if (flag == isDoubleBuffer())
    return;
  
}


/**
 *
 */
SbBool SoWxRenderArea::isDoubleBuffer() const
{
  return p_glModes & SO_GLX_DOUBLE;
}


/**
 *
 */
SbBool SoWxRenderArea::isRGBMode() const
{
  return p_glModes & SO_GLX_RGB;
}


/**
 *
 */
const SbVec2s & SoWxRenderArea::getGlxSize() const
{
  return p_glxSize;
}


/**
 *
 */
SbBool SoWxRenderArea::isVisible()
{
  wxTopLevelWindow * topWin = SoWx::getTopLevelWidget(this);
  return topWin != NULL && (!topWin->IsIconized()) && IsShown();
}
