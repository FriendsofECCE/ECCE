#ifndef WHEELSCROLLS_H
#define WHEELSCROLLS_H

class wxWindow;

/// The mouse wheel never changes the list or number field under the pointer;
/// in a scrolling panel it scrolls the panel, over a slider too.  A list that
/// is dropped down scrolls.  Applies to the whole program (ewxApp installs
/// it); a second call does nothing.
void wheelScrollsPanels();

/// The exception: a number field outside a scrolling panel that the wheel
/// turns like a dial (the rotation fields).
void wheelTurnsField(wxWindow *field);

#endif
