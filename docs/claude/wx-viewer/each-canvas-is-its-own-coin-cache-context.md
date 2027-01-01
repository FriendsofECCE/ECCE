---
type: pitfall
title: "Each viewer canvas must be its own Coin cache context; one shared id crashed the 30th macOS Viewer"
area: wx-viewer
paths: [src/inv/wxinv/SoWxRenderArea.C, src/inv/moiv/ChemPerPixel.C, tests/apps/many_viewer_tabs_test.py]
issues: []
---
Every `SoWxRenderArea` creates its own, unshared `wxGLContext`, but nothing
called `setCacheContext`, so all of them rendered as Coin cache context 0.
Coin keys per-context state by that id: display lists, texture objects,
`ChemPerPixel`'s shader programs and the `cc_glglue` of id 0, which holds the
`glGetString()` pointers of whichever GL context first drew. On macOS those
strings belong to the context; once its tab was closed the pointer dangled,
and `SoGLDisplayList`'s constructor (`strcmp(glw->versionstr, ...)`) crashed
with SIGSEGV when the freed memory was unmapped: reproducibly at the 30th
Viewer opened (and closed) in one Organizer. Mesa keeps the strings alive, so
Linux never crashed.

Each canvas now takes `SoGLCacheContextElement::getUniqueCacheContext()` for
both scene managers' render actions, and its destructor calls
`SoContextHandler::destructingContext(id)` with the context current (only if
it can be made current; ids are never reused). `redraw()` returns when
`SetCurrent` fails, and a canvas whose `wxGLContext` is not `IsOK()` stays
blank. Test: `apps_many_viewer_tabs`.
