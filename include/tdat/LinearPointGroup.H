#ifndef LINEARPOINTGROUP_H
#define LINEARPOINTGROUP_H

#include <algorithm>
#include <string>
#include <cctype>

// A fragment's point group is the one ECCE works in, and it must be finite:
// genmol cannot expand an infinite group, and no code takes one as input
// (Gaussian's PG=C*V is a route-card syntax error).  Yet the job parser
// stores each code's own report of the group -- Gaussian "C*V", ORCA
// "C(inf)v" -- back onto the molecule, so it has to be folded here to the
// largest finite subgroup autosym itself chooses for a linear molecule.
inline std::string finitePointGroup(const std::string& group)
{
   std::string key;
   for (size_t i = 0; i < group.size(); i++) {
      unsigned char c = group[i];
      if (std::isspace(c) || c == '(' || c == ')') continue;
      key += (char)std::toupper(c);
   }
   const std::string inf[] = { "*", "INF", "OO", "\xe2\x88\x9e" };
   for (const std::string& s : inf) {
      if (key == "C" + s + "V") return "C4v";
      if (key == "D" + s + "H") return "D4h";
   }
   return group;
}

// Whether a molecule of point group `full` also has the group `sub`: the
// subgroups of the Schoenflies groups, whatever the position and the axes.
inline bool groupContains(const std::string& full, const std::string& sub)
{
   struct Name { std::string family; int n; };
   auto parse = [](const std::string& group) {
      Name g = {"", 0};
      for (char c : finitePointGroup(group)) {
         if (std::isdigit((unsigned char)c)) g.n = 10*g.n + (c - '0');
         else if (!std::isspace((unsigned char)c))
            g.family += (char)std::toupper((unsigned char)c);
      }
      return g;
   };
   Name g = parse(full), h = parse(sub);
   if (h.family.empty() || g.family.empty()) return false;
   if (h.family == g.family && h.n == g.n) return true;
   const std::string H = h.family;
   const int m = h.n;
   if (H == "C" && m == 1) return true;

   if (g.n == 0 && g.family != "CS" && g.family != "CI") {   // cubic
      static const char* const table[][2] = {
         {"T",  " C2 C3 D2 "},
         {"TD", " CS C2 C3 D2 C2V C3V S4 D2D T "},
         {"TH", " CS CI C2 C3 D2 C2V C2H D2H S6 T "},
         {"O",  " C2 C3 C4 D2 D3 D4 T "},
         {"OH", " CS CI C2 C3 C4 D2 D3 D4 C2V C3V C4V C2H C4H D2H D4H D2D D3D"
                " S4 S6 T TD TH O "},
         {"I",  " C2 C3 C5 D2 D3 D5 T "},
         {"IH", " CS CI C2 C3 C5 D2 D3 D5 C2V C3V C5V C2H D2H D3D D5D S6 S10"
                " T TH I "}};
      const std::string name = " " + H.substr(0, 1) +
         (m ? std::to_string(m) : "") + H.substr(1) + " ";
      for (const auto& row : table)
         if (g.family == row[0])
            return std::string(row[1]).find(name) != std::string::npos;
      return false;
   }

   // Stored as C4v and D4h, a linear molecule has an axis of any order.
   std::string raw;
   for (char c : full)
      if (!std::isspace((unsigned char)c)) raw += (char)std::toupper((unsigned char)c);
   int n = g.n;
   if (raw.find_first_of("0123456789") == std::string::npos && n > 0)
      n = 4*std::max(1, m);
   const bool even = n % 2 == 0, divides = m > 0 && n % m == 0;
   const bool c = H == "C", d = H == "D", s = H == "S";
   const std::string G = g.family;
   if (G == "C")  return c && divides;
   if (G == "CV") return H == "CS" || ((c || H == "CV") && divides);
   if (G == "CH") return H == "CS" || (H == "CI" && even) ||
                         ((c || H == "CH" || s) && divides);
   if (G == "D")  return (c && m == 2) || ((c || d) && divides);
   if (G == "DH") return H == "CS" || (H == "CI" && even) ||
                         ((c || H == "CV") && m == 2) ||
                         (H == "DD" ? m > 0 && n % (2*m) == 0 : divides);
   if (G == "DD") return H == "CS" || (c && m == 2) ||
                         ((c || d || H == "CV") && divides) ||
                         ((H == "CI" || (H == "CH" && m == 2)) && !even) ||
                         (H == "DD" && divides && (n/m) % 2 == 1) ||
                         (s && m > 0 && 2*n % m == 0 && (2*n/m) % 2 == 1);
   if (G == "S")  return (c && m > 0 && n % (2*m) == 0) ||
                         (H == "CI" && n % 4 == 2) ||
                         (s && divides && (n/m) % 2 == 1);
   return false;
}

#endif
