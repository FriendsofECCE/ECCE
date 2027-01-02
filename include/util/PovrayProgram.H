#ifndef POVRAYPROGRAM_HH
#define POVRAYPROGRAM_HH

#include <string>
#include <vector>

// Finds and runs POV-Ray, which ECCE does not ship, for the .pov files the
// Builder and the trajectory export write.  Order: ECCE_POVRAY, then
// Edit > Preferences > External programs, then `povray` on PATH (and the
// Homebrew/MacPorts folders on macOS, which a Finder-started ECCE lacks).
class PovrayProgram
{
  public:
    // The command words, program first; empty when POV-Ray was not found.
    static std::vector<std::string> command();

    // What to install on this system and how to point ECCE at it.
    static std::string notFoundMessage();

    // Renders `pov` to the PNG `png`.  False with the reason, the
    // not-found message included, in `error`.
    static bool render(const std::string& pov, const std::string& png,
                       int width, int height, std::string& error);
};

#endif
