#ifndef SECUREWIPE_HH
#define SECUREWIPE_HH

#include <cstddef>
#include <string>

// Overwrites a secret before its memory is given back.  volatile, because a
// compiler may leave out writes to something that is not read again.
inline void secureWipe(char* p, size_t n)
{
  volatile char* v = p;
  while (n--) *v++ = 0;
}

inline void secureWipe(std::string& s)
{
  if (!s.empty()) secureWipe(&s[0], s.size());
  s.clear();
}

#endif
