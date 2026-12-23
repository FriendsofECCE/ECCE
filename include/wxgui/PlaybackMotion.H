// The one place where the viewers learn that a trajectory is playing (#570).
// Every player (PlaybackControl) reports here; the viewers install the hook.
#ifndef PLAYBACKMOTION_H
#define PLAYBACKMOTION_H

#include <functional>

namespace playbackmotion {

// restAfter > 0: a step is about to be drawn, large systems get fewer facets
//                until that many ms pass without another step.
// restAfter == 0: playing has ended; the caller draws the next frame in full.
// restAfter < 0: playing has ended; redraw in full now.
inline std::function<void(int)>& hook()
{
  static std::function<void(int)> h;
  return h;
}

inline void report(int restAfter)
{
  if (hook()) hook()(restAfter);
}

}

#endif
