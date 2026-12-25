#ifndef WHEELSCROLLS_H
#define WHEELSCROLLS_H

/// The mouse wheel over a number field, a choice or a slider that sits in a
/// scrolling panel scrolls the panel; it no longer changes the value under
/// the pointer.  Applies to the whole program; a second call does nothing.
/// Fields outside a scrolling panel (the rotation fields) keep the wheel.
void wheelScrollsPanels();

#endif
