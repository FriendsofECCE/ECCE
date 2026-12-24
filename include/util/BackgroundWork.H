#ifndef BACKGROUNDWORK_HH
#define BACKGROUNDWORK_HH

#include <functional>

/**
 * Work on a thread of its own that nobody waits for: a panel can close, and
 * the work runs to its end alone.
 *
 * The work owns everything it uses (copies, a shared result with an atomic
 * "done" flag, set last) and touches no window, no wxWeakRef and not
 * wxTheApp. The panel looks at the flag from a timer of its own.
 */
class BackgroundWork
{
public:
  /** Starts it; an exception it throws is dropped. */
  static void start(std::function<void()> work);

  /** How many have not ended. */
  static int running();

  /** At the end of the program: waits for them at most this long. When it
   *  returns false the program must end with _exit(): the destruction of
   *  static objects would take them from under the work. */
  static bool finish(int milliseconds);
};

#endif
