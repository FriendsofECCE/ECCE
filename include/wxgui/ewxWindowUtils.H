/**
 * @file
 *
 *
 */
#ifndef _EWXWINDOWUTILS_H  
#define _EWXWINDOWUTILS_H  

#include <string>
#include <vector>
using std::string;

class wxWindow;
class wxSizer;
class wxTopLevelWindow;
#include <wx/gdicmn.h>
class Preferences;
class ewxConfig;

// Bring a shown top-level window to the front and ask for keyboard focus.
// GTK on an X11 display uses a fresh server timestamp (Mutter drops
// activation requests with a stale one, #120); other displays and ports use
// the toolkit's own call. ECCE_DEBUG_RAISE=1 logs the path taken to stderr.
void ewxRaiseWindow(wxWindow *win);

/**
 * A timer deleted with its window, for a window's own deferred work: with
 * several windows in one process (#983) a timer that outlived its window
 * would call into a deleted one.
 */
class wxTimer;
wxTimer *ewxWindowTimer(wxWindow *win);

class wxMenu;
class wxMenuBar;
// Pops up a context menu and runs the chosen item after the menu has
// closed, not from inside GTK's menu handling: a name prompt opened from
// there under XWayland received typed text but did not draw it (#311).
// The session's messages wait until the caller's event handler has returned.
// EVT_UPDATE_UI handlers are not asked: call menu.UpdateUI() first if any.
void ewxPopupMenu(wxWindow *win, wxMenu &menu,
                  const wxPoint &at = wxDefaultPosition);
// The menu's choice, for a caller that acts on it itself (wxID_NONE: none).
int ewxPopupMenuChoice(wxWindow *win, wxMenu &menu,
                       const wxPoint &at = wxDefaultPosition);
bool ewxPopupMenuOpen();

/** True while a menu of the bar is down (GTK; false elsewhere). Its items must
    not be deleted then: GTK keeps the grab and no click or Escape ends it. */
bool ewxMenuBarOpen(wxMenuBar *bar);

class wxToolBar;
// A tool's rectangle in its toolbar's client coordinates, empty when it
// cannot be found. wxGTK has no FindToolForPosition, so there the GTK tool
// item's own allocation is read.
wxRect ewxToolRect(wxToolBar *bar, int toolId);

/** Test hook (#1576): one line per window on screen -- the program's mapped
    GTK top-level windows (tooltips and popups included), the native child
    windows of `top` and its shown wx descendants -- so a caller can compare
    the lists before and in the middle of synchronous work. */
std::vector<std::string> ewxShownWindows(wxWindow *top);

/** Test hook (#1576): from now on, at every paint of `top`, appends to `path`
    (once each) a line for every wx window GTK draws while wx has it hidden,
    or at a place or size other than the one wx gave it.  A window drawn
    before a layout has placed it shows as a box at its parent's top left. */
void ewxWatchPaints(wxWindow *top, const std::string& path);

/** Test hook (#1576): from now until called with an empty path, appends to
    `path` every GTK size-allocate, map, unmap, show, hide, realize and draw
    of any widget, with the wx window it belongs to and, once per signal and
    widget type, the call stack.  ewxTraceGtkMark() writes a marker line. */
void ewxTraceGtk(wxWindow *top, const std::string& path);
void ewxTraceGtkMark(const std::string& text);

/** Keeps `top` and the windows inside it from being drawn until destroyed.
    On GTK only the top-level GdkWindow is frozen: wx's recursive Freeze()
    detaches the text buffer of every multi-line wxTextCtrl and puts it
    back on Thaw(), and a later write into such a control crashed in GTK's
    text layout (#1594).  Elsewhere it is Freeze()/Thaw(). */
class ewxDrawHold {
public:
  explicit ewxDrawHold(wxWindow *top);
  ~ewxDrawHold();
private:
  wxWindow *p_win;
  void *p_gdk;
  ewxDrawHold(const ewxDrawHold&) = delete;
  ewxDrawHold& operator=(const ewxDrawHold&) = delete;
};


/**
 * This class contains a set of static utility functions that can be
 * applied to arbitrary windows.  The methods are collected in a class so
 * that we can avoid having to duplicate code for dialogs, frames...
 */
class ewxWindowUtils 
{
public:

  // Set a top-level window's desktop icon from its ResourceDescriptor
  // <Tool> entry, tolerating a missing one.
  //
  // Every app used to do this inline as
  //   SetIcon(wxIcon(ewxBitmap::pixmapFile(rs.getTool(X)->getIcon()), ...))
  // with no check, and getTool() returns NULL whenever that <Tool> is not
  // registered. metadyn SIGSEGV'd on EVERY launch for three weeks because
  // disconnecting MetaDyn from the menus also removed its registration
  // (found by tests/apps). A missing icon is not worth crashing over:
  // this leaves the window's default icon instead, and returns false.
  static bool setToolIcon(wxTopLevelWindow *win,
                          const std::string& toolName);

  static void saveWindowSettings(wxWindow *win,
                                 ewxConfig * config,
                                 bool saveSize);

  static void restoreWindowSettings(wxWindow *win,
                                    ewxConfig * config,
                                    bool restoreSize);

  static void saveWindowSettings(wxWindow *win,
                                 const string& prefix,
                                 Preferences & prefs,
                                 bool saveSize);

  static bool restoreWindowSettings(wxWindow *win,
                                    const string& prefix,
                                    Preferences & prefs,
                                    bool saveSize);

  static wxWindow *getTopWindow(wxWindow *win);

  static void processGlobalPreferenceChange(wxWindow *top);

  static void setUnitFamily(wxWindow *top, const string& family);

  static bool confirmExit(wxWindow *owner);

  static void setCustomDisabledStyle(wxWindow *win, bool enabled);

  // Small screens (#189).  The most client area a top-level window may use
  // so that its frame, including a title bar, stays inside the usable area
  // of its display.
  static wxSize clientCapForDisplay(wxTopLevelWindow *win);

  // Move the window back fully onto its display; never resizes it.  Leaves
  // a maximized, full-screen, tiled or minimized window alone.
  static void keepOnDisplay(wxTopLevelWindow *win);

  // Call before showing a hidden window: keepOnDisplay() once it is mapped,
  // if the map made it larger (GTK applies the minimum size then).
  static void keepOnDisplayOnceMapped(wxTopLevelWindow *win);

  // Cap the window to its display and keep it on screen.  Content whose
  // natural size exceeds the cap is moved into a scrolled window inside
  // the window's own sizer; fixedRow, a sizer inside that sizer (or NULL
  // to take a trailing row of buttons), stays below it and always visible.
  // Safe to call again after the content changes.
  static void fitToDisplay(wxTopLevelWindow *win, wxSizer *fixedRow = NULL);

  // A top-level window the window manager may put behind its parent: on
  // GTK a wxMiniFrame is made transient for its parent whatever its style.
  // Call before the window is first shown.
  static void detachFromParent(wxTopLevelWindow *win);

  // Scroll the scrolled window holding `child` (if any) the least that
  // brings the whole of `child` into view.  No-op when nothing scrolls.
  static void revealInScroller(wxWindow *child);

  // Clipping audit (tests/apps/clip_test.py).  Walks the controls under
  // `top` and returns one line per control that is cut off: smaller than its
  // best size, outside an ancestor's client area, a button with nothing
  // visible on it, a text field narrower than its value.  Lines are
  // "kind<TAB>description<TAB>detail<TAB>x,y,w,h" (screen coordinates).
  static std::vector<std::string> clipFindings(wxWindow *top);

  // With ECCE_CLIP_AUDIT=<file> set: append clipFindings(top) under `tag`
  // to the file, and save a screenshot (and the window rectangle) in
  // ECCE_CLIP_SHOTS if that is set.  Inert otherwise.
  static void clipAuditReport(wxWindow *top, const std::string& tag);

  // Where the toolkit draws `win`, in its parent's coordinates.  On GTK a
  // control a sizer gives no height keeps its old allocation and is still
  // drawn there, while GetRect() says it is empty (#1598).  GetRect()
  // elsewhere.
  static wxRect drawnRect(wxWindow *win);
  // Makes GTK draw `win`'s children (recursively) where the sizer last
  // put them, when their allocation has fallen behind (#1598).  Returns
  // how many windows were stale.  Does nothing elsewhere.
  static int applyChildRects(wxWindow *win);

  // Audit a window once, a few seconds after it is shown (inert unless
  // ECCE_CLIP_AUDIT is set).
  static void scheduleClipAudit(wxTopLevelWindow *win);
};

#endif
