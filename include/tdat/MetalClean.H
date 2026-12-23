#ifndef METALCLEAN_HH
#define METALCLEAN_HH

#include <set>
#include <string>
#include <vector>

class TAtm;

/**
 * What Clean does for a transition metal with sigma-bonded ligands (#305).
 * A downhill minimisation cannot pull apart ligands that start inside each
 * other, so they are first turned as rigid bodies about their single bonds;
 * the angles at the metal then hold the coordination polyhedron, for which
 * UFF's one angle per element is wrong as often as right.
 */
class MetalClean
{
  public:
    /// mask: the atoms that may move; empty means all of them.
    MetalClean(const std::vector<TAtm*>& atoms, const std::vector<bool>& mask);

    /// False without such a metal: Clean then works as for any molecule.
    bool active() const { return !p_metals.empty(); }

    /// Metals whose polyhedron is held, i.e. whose UFF angles are to go.
    std::set<int> heldMetals() const;

    /// Turns the ligands apart; xyz is changed only when atoms collide.
    void untangle(double* xyz) const;

    double energy(const double* xyz) const;
    /// Adds the angle forces at the metals to force (3 per atom).
    void forces(const double* xyz, std::vector<double>& force) const;

    /// A sentence for the user when the ligands do not fit, else empty.
    std::string crowdedNote(const double* xyz) const;

  private:
    struct Metal { int atom; std::vector<int> donors; bool held; };
    struct Held { int a, metal, b; double theta; };
    struct Turn { int from, to; std::vector<int> moving; };
    struct Pair { int i, j; double reach2; };

    std::vector<std::string>       p_symbol;
    std::vector<double>            p_covalent;
    std::vector<double>            p_radius;     // of contact, 0: ignored
    std::vector<std::vector<int> > p_nb;
    std::vector<Metal>             p_metals;
    std::vector<Held>              p_angles;
    std::vector<Turn>              p_turns;
    std::vector<std::vector<int> > p_rings;
    std::vector<Pair>              p_contacts;   // atoms > 3 bonds apart

    void findPolyhedra(const std::vector<TAtm*>& atoms);
    void findTurns(const std::vector<std::vector<double> >& order,
                   const std::vector<bool>& mask);
    void findRings();
    void findContacts();
    std::vector<int> side(int from, int to) const;
    double clash(const std::vector<double>& sites, const std::vector<Pair>& pairs,
                 double limit) const;
    int threaded(const double* xyz) const;
};

#endif /* METALCLEAN_HH */
