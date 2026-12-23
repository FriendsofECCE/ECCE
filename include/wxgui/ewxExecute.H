#ifndef EWX_EXECUTE_HH
#define EWX_EXECUTE_HH

#include <string>
#include <vector>

#include <wx/process.h>
#include <wx/string.h>
#include <wx/utils.h>

#include "util/Spawn.H"

// wxExecute with a list of UTF-8 arguments: a quote, space or backslash in a
// name reaches the program as it is.  For programs that need a wxProcess;
// Spawn (util/Spawn.H) is for the others.
inline long ewxExecute(const std::vector<std::string>& argv, int flags,
                       wxProcess *process = 0, const wxExecuteEnv *env = 0)
{
#ifdef _WIN32
  std::string line;
  for (const std::string& a : argv)
    line += (line.empty() ? "" : " ") + Spawn::shellWord(a);
  return wxExecute(wxString::FromUTF8(line.c_str()), flags, process, env);
#else
  std::vector<const char*> raw;
  for (const std::string& a : argv) raw.push_back(a.c_str());
  raw.push_back(0);
  return wxExecute(&raw[0], flags, process, env);
#endif
}

#endif
