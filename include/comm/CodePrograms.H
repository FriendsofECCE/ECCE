/**
 * @file
 *
 *  The executable names a code is installed under, and the file that must sit
 *  next to it.  One table for Register Machines' Find button and for the
 *  first-start registration of this computer.  No wx.
 */
#ifndef CODEPROGRAMS_HH
#define CODEPROGRAMS_HH

#include <string>
#include <vector>

namespace CodePrograms
{
    /// What a code says of its program in its .edml: <ProgramNames>,
    /// <ProgramSignature> (text in the program file), <ProgramExample>
    /// (paths, best first) and <ProgramCommand> (shown, never run).  For the
    /// hints in Register Machines: <ProgramEnvironmentExample> and
    /// <ProgramCommandExample>; <ProgramVersion>: the option that makes the
    /// program print its version and end (absent: it is never run);
    /// <ProgramRows> are the ids of the rows on the
    /// Codes page that only some codes have (pseudodir, gpuprog, gpumodules).
    struct Description {
        std::vector<std::string> names, examples, rows;
        std::string signature, version, command, environmentExample, commandExample;
        std::string test;   // <ProgramTest>: a stored example calculation, as the Organizer's tree names it
    };
    /// False for a code without <ProgramNames>.  Names go into a shell
    /// script, so one with other characters than letters, digits and ._+- is
    /// left out.
    bool described(const std::string& code, Description& d);
    /// Names to look for, best first; the code's lower-case name if unknown.
    std::vector<std::string> names(const std::string& code);
    /// A file that must be next to the executable (ORCA: orca_2mkl), or "".
    std::string companion(const std::string& code);
    /// First match of names() on the absolute entries of $PATH: an executable
    /// file, and with a companion, one next to it after following links.
    /// Returns the resolved path, or "".
    std::string findOnPath(const std::string& code);
}

#endif
