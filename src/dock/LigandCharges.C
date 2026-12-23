// Split from ResidueContacts.C so ecce-pdbqt can derive charges without linking the
// tdat/util libraries the contact code needs (ecceutil aborts without ECCE_HOME).
#include "dock/ResidueContacts.H"
#include "dock/DockMol.H"
#include "dock/DockPrep.H"

#include <cmath>
#include <cstdlib>
#include <functional>
#include <map>

namespace ResidueContacts {

bool ligandFormalCharges(const std::vector<int>& el, const std::vector<int>& ligand,
                         const std::vector<LigandBond>& bonds, std::vector<int>& formal,
                         std::string& why)
{
  const int n = (int)el.size();
  formal.assign(n, 0);
  std::vector<char> isLig(n, 0);
  bool anyH = false;
  for (int i : ligand)
    if (i >= 0 && i < n) { isLig[i] = 1; anyH = anyH || el[i] == 1; }
  auto label = [&](int i) { return DockMol::symbolFromElement(el[i]) + std::to_string(i + 1); };
  if (!anyH) {
    why = "the ligand has no hydrogens (a crystal ligand usually has none), so its charges "
          "cannot be told from its bonding";
    return false;
  }
  for (int i = 0; i < n; i++)
    if (isLig[i] && DockProtonator::allowedValences(el[i]).empty()) {
      why = "ligand atom " + label(i) + " has no valence rule for its element";
      return false;
    }

  // A terminal O/S on a single bond is -1 only as part of a resonance group (carboxylate,
  // sulfonate, phosphate, nitro), where its neighbour has a double bond to another O/S.
  // A structure drawn with every bond single (a PDB import) gives S, P and N the wrong
  // valence and so wrong charges, so it is refused rather than guessed.
  {
    std::vector< std::vector<std::pair<int, double> > > adj(n);
    for (const LigandBond& b : bonds) {
      if (b.order < 0.2 || b.i < 0 || b.j < 0 || b.i >= n || b.j >= n) continue;
      adj[b.i].push_back(std::make_pair(b.j, b.order));
      adj[b.j].push_back(std::make_pair(b.i, b.order));
    }
    for (int i = 0; i < n; i++) {
      if (!isLig[i] || (el[i] != 8 && el[i] != 16) || adj[i].size() != 1) continue;
      if (std::fabs(adj[i][0].second - 1.0) > 0.01) continue;
      const int nb = adj[i][0].first;
      bool resonant = false;
      for (const std::pair<int, double>& e : adj[nb])
        if (e.first != i && (el[e.first] == 8 || el[e.first] == 16) && std::fabs(e.second - 2.0) < 0.01)
          resonant = true;
      if (!resonant) {
        why = "bond orders missing at " + label(i);
        return false;
      }
      //  A correctly drawn sulfonate or phosphate leaves its hypervalent centre
      //  neutral: S(=O)(=O)(O-) sums to 6, P(=O)(O-)(O-) to 5.  A sulfone drawn
      //  with one S=O and one S-O sums to 5, which is no valence of sulfur, and
      //  the resonance rule above would read the single-bonded O as a real -1
      //  (#1371).  Refuse the group instead of answering from a bad drawing.
      if (el[nb] == 15 || el[nb] == 16) {
        double total = 0;
        for (const std::pair<int, double>& e : adj[nb]) total += e.second;
        const int sum = (int)std::lround(total);
        bool fits = std::fabs(total - sum) < 0.01;
        if (fits) {
          fits = false;
          for (int v : DockProtonator::allowedValences(el[nb])) if (v == sum) fits = true;
        }
        if (!fits) {
          why = "the bonds at ligand atom " + label(nb) + " do not add up to a "
                "valence it has (a sulfonyl drawn with one double and one single "
                "bond to oxygen, most often)";
          return false;
        }
      }
    }
  }

  // Bond-order sum from integer bonds; 1.5 bonds are resolved below.
  std::vector<int> fixedV(n, 0), nArom(n, 0);
  std::vector< std::vector<int> > arom(n);
  for (const LigandBond& b : bonds) {
    if (b.order < 0.2 || b.i < 0 || b.j < 0 || b.i >= n || b.j >= n) continue;   // non-covalent
    const int ends[2] = {b.i, b.j};
    const bool isArom = std::fabs(b.order - 1.5) < 0.01;
    const int whole = (int)std::lround(b.order);
    if (!isArom && (std::fabs(b.order - whole) > 0.01 || whole < 1 || whole > 3)) {
      const int e = isLig[b.i] ? b.i : b.j;
      if (isLig[e]) { why = "ligand atom " + label(e) + " has a bond of order " + std::to_string(b.order); return false; }
      continue;
    }
    for (int k = 0; k < 2; k++) {
      if (!isLig[ends[k]]) continue;
      if (isArom) { nArom[ends[k]]++; if (isLig[ends[1 - k]]) arom[ends[k]].push_back(ends[1 - k]); }
      else fixedV[ends[k]] += whole;
    }
  }

  // Lowest allowed valence that holds the bond-order sum (hypervalent S, P); above the
  // highest, the excess shows as a charge too large to be allowed.
  auto charge = [&](int z, int sum) {
    const std::vector<int> v = DockProtonator::allowedValences(z);
    for (int x : v) if (x >= sum) return sum - x;
    return sum - v.back();
  };
  auto allowed = [&](int z, int q) { return (z == 7 || z == 8 || z == 15 || z == 16) ? (q >= -1 && q <= 1) : q == 0; };
  std::vector<char> seen(n, 0);
  for (int start = 0; start < n; start++) {
    if (!isLig[start] || seen[start]) continue;
    std::vector<int> comp;
    comp.push_back(start); seen[start] = 1;
    for (size_t k = 0; k < comp.size(); k++)
      for (int j : arom[comp[k]]) if (!seen[j]) { seen[j] = 1; comp.push_back(j); }
    const int m = (int)comp.size();
    std::map<int, int> loc;
    for (int k = 0; k < m; k++) loc[comp[k]] = k;

    // Every Kekule form of the 1.5 bonds (a double bond on a matched pair); keep the
    // cheapest by charge, with a violation counting 100.  Forms of equal cost are the
    // resonance forms of one group.
    std::vector<int> d(m, -1), firstQ, varies(m, 0);
    int best = 1 << 30, firstSum = 0, sumsDiffer = 0;
    long nodes = 0;
    bool tooBig = false;
    std::function<void(int)> rec = [&](int k) {
      if (tooBig) return;
      if (++nodes > 300000) { tooBig = true; return; }
      while (k < m && d[k] != -1) k++;
      if (k == m) {
        std::vector<int> q(m);
        int cost = 0, sum = 0;
        for (int a = 0; a < m; a++) {
          const int at = comp[a];
          q[a] = charge(el[at], fixedV[at] + nArom[at] + d[a]);
          cost += allowed(el[at], q[a]) ? std::abs(q[a]) : 100;
          sum += q[a];
        }
        if (cost < best) { best = cost; firstQ = q; firstSum = sum; sumsDiffer = 0; varies.assign(m, 0); }
        else if (cost == best) {
          for (int a = 0; a < m; a++) if (q[a] != firstQ[a]) varies[a] = 1;
          if (sum != firstSum) sumsDiffer = 1;
        }
        return;
      }
      d[k] = 0; rec(k + 1); d[k] = -1;
      for (int j : arom[comp[k]]) {
        const int l = loc[j];
        if (d[l] != -1) continue;
        d[k] = d[l] = 1; rec(k + 1); d[k] = d[l] = -1;
      }
    };
    rec(0);
    if (tooBig) { why = "the ring system at ligand atom " + label(start) + " is too large to resolve"; return false; }
    for (int a = 0; a < m; a++)
      if (!allowed(el[comp[a]], firstQ[a])) {
        const int at = comp[a];
        why = "ligand atom " + label(at) + " does not fit a normal valence (bonds sum to " +
              std::to_string(fixedV[at] + nArom[at] + (nArom[at] ? 1 : 0)) + ")";
        return false;
      }
    if (sumsDiffer) {
      why = "the aromatic bonds at ligand atom " + label(start) + " have no unique Kekule form";
      return false;
    }
    int constSum = 0, nVar = 0;
    for (int a = 0; a < m; a++) { if (varies[a]) nVar++; else constSum += firstQ[a]; }
    const int group = firstSum - constSum;
    if (nVar && std::abs(group) > 1) {
      why = "the charge of the resonance group at ligand atom " + label(start) + " is ambiguous";
      return false;
    }
    for (int a = 0; a < m; a++) formal[comp[a]] = varies[a] ? group : firstQ[a];
  }
  return true;
}

}
