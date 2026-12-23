#include <cctype>
#include <string>

#include <unistd.h>

#include "util/Spawn.H"
#include "util/Ecce.H"
#include "util/ProcessMachine.H"


std::string ProcessMachine::encode(const std::string& text)
{
  static const char hex[] = "0123456789ABCDEF";
  std::string out;
  for (unsigned char c : text) {
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
      out += (char)c;
    } else {
      out += '%';
      out += hex[c >> 4];
      out += hex[c & 15];
    }
  }
  return out;
}


std::string ProcessMachine::field(const std::string& name,
                                  const std::string& value)
{
  return "&" + encode(name) + "=" + encode(value);
}


int ProcessMachine::run(const std::string& form)
{
  std::string script = std::string(Ecce::ecceHome()) + "/scripts/processmachine";
#ifdef _WIN32
  if (access(script.c_str(), 0) != 0)
#else
  if (access(script.c_str(), X_OK) != 0)
#endif
    return -1;

  Spawn::Options o;
  o.env.push_back(std::make_pair("CONTENT_LENGTH", std::to_string(form.size())));
  o.input = form;
  o.noInput = true;       // an empty form is no input, not the terminal
  o.out = Spawn::INHERIT;
  const Spawn::Result r = Spawn::run(Spawn::script(script), o);
  return r.started && r.status < 128 ? r.status : -1;
}
