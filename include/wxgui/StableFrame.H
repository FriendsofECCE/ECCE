#ifndef _STABLEFRAME_H
#define _STABLEFRAME_H

#include "wx/frame.h"

/**
 * A top-level window whose client size stays true while it is minimized.
 *
 * wxGTK answers 0x0 for the client area of a minimized window.  A layout done
 * then gives every control no size, and Fit()/SetSizeHints() take the whole
 * window for its border and make it that much larger.  Nothing lays the
 * window out again when it comes back at an unchanged size, so it stayed
 * blank or garbled (#1339, #1453).
 */
template <class Base>
class StableSize : public Base
{
public:
  using Base::Base;
  StableSize() {}

#ifdef __WXGTK__
  bool IsIconized() const override { return !s_measuring && Base::IsIconized(); }

protected:
  void DoGetClientSize(int *w, int *h) const override
  {
    const bool was = s_measuring;
    s_measuring = true;    // wxGTK asks IsIconized() before it answers
    Base::DoGetClientSize(w, h);
    s_measuring = was;
  }

private:
  // GUI thread only.
  inline static bool s_measuring = false;
#endif
};

typedef StableSize<wxFrame> StableFrame;

#endif
