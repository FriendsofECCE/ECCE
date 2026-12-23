#ifndef GEOMCONSTRAINTUSE_HH
#define GEOMCONSTRAINTUSE_HH

#include <cctype>
#include <string>
#include <utility>
#include <vector>

/**
 * What a code does with the Builder's constraints, as its .edml says it:
 *   ConstraintKinds     fixed, bond, angle, torsion; "none"
 *   ConstraintRuntypes  the run types whose input takes them
 *   ConstraintsNotUsed  "run type: text; run type*: text", a reason to show
 *   ScanRuntypes        run types that take a scan but no held coordinate:
 *                       the scan is then rigid, nothing relaxes (#818)
 * An .edml without the first two (an older code pack) takes every kind in
 * Geometry and GeoVib.  For any other run type the constraints are kept with
 * the structure but left out of the input (#306).
 */
class GeomConstraintUse
{
   public:
      GeomConstraintUse(const std::string& kinds = "",
                        const std::string& runtypes = "",
                        const std::string& notUsed = "",
                        const std::string& scanRuntypes = "")
        : p_kinds(split(kinds.empty() ? "fixed, bond, angle, torsion" : kinds, ',')),
          p_runtypes(split(runtypes.empty() ? "Geometry, GeoVib" : runtypes, ',')),
          p_scanRuntypes(split(scanRuntypes, ','))
      {
        const std::vector<std::string> items = split(notUsed, ';');
        for (size_t i = 0; i < items.size(); i++) {
          const size_t colon = items[i].find(':');
          if (colon != std::string::npos)
            p_notUsed.push_back(std::make_pair(trim(items[i].substr(0, colon)),
                                               trim(items[i].substr(colon + 1))));
        }
      }

      /// Whether the input of this run type takes the constraints.
      bool usedBy(const std::string& runtype) const
      { return has(p_runtypes, runtype); }

      /// Whether a scan on this run type is rigid: the run type does not
      /// relax, but the code steps the coordinate.
      bool rigidScan(const std::string& runtype) const
      { return !has(p_runtypes, runtype) && has(p_scanRuntypes, runtype); }

      /// Whether the input of this run type takes a scan (relaxed or rigid).
      bool takesScan(const std::string& runtype) const
      { return usedBy(runtype) || rigidScan(runtype); }

      /// kind: fixed, bond, angle or torsion.
      bool takes(const std::string& kind) const { return has(p_kinds, kind); }

      /// The kinds among n[0..3] (fixed, bond, angle, torsion: how many of
      /// each there are) that the code does not take, "bond, angle"; an
      /// .edml with "none" says so by SupportsConstraints instead.
      std::string leftOut(const int n[4]) const
      {
        static const char *const kinds[4] = {"fixed", "bond", "angle", "torsion"};
        std::string out;
        if (takes("none")) return out;
        for (int i = 0; i < 4; i++)
          if (n[i] > 0 && !takes(kinds[i]))
            out += (out.empty() ? "" : ", ") + std::string(kinds[i]);
        return out;
      }

      /// "not used by an Energy run", or the code's own reason.
      std::string notUsedText(const std::string& runtype) const
      {
        for (size_t i = 0; i < p_notUsed.size(); i++) {
          const std::string& name = p_notUsed[i].first;
          const size_t n = name.size();
          if (name == runtype || (n > 0 && name[n - 1] == '*' &&
                                  runtype.compare(0, n - 1, name, 0, n - 1) == 0))
            return p_notUsed[i].second;
        }
        const bool vowel = !runtype.empty() &&
            std::string("AEIOUaeiou").find(runtype[0]) != std::string::npos;
        return std::string("not used by ") + (vowel ? "an " : "a ") +
               runtype + " run";
      }

   private:
      static std::string trim(const std::string& s)
      {
        size_t a = 0, b = s.size();
        while (a < b && isspace((unsigned char)s[a])) a++;
        while (b > a && isspace((unsigned char)s[b - 1])) b--;
        return s.substr(a, b - a);
      }
      static std::vector<std::string> split(const std::string& s, char sep)
      {
        std::vector<std::string> out;
        for (size_t a = 0; a <= s.size(); ) {
          size_t b = s.find(sep, a);
          if (b == std::string::npos) b = s.size();
          const std::string item = trim(s.substr(a, b - a));
          if (!item.empty()) out.push_back(item);
          a = b + 1;
        }
        return out;
      }
      static bool has(const std::vector<std::string>& v, const std::string& s)
      {
        for (size_t i = 0; i < v.size(); i++) if (v[i] == s) return true;
        return false;
      }

      std::vector<std::string> p_kinds, p_runtypes, p_scanRuntypes;
      std::vector<std::pair<std::string, std::string> > p_notUsed;
};

#endif
