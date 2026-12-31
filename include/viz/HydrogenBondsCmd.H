/**
 * @file
 *
 *
 */
#ifndef  HYDROGENBONDSCMD_H
#define  HYDROGENBONDSCMD_H

#include <map>
  using std::map;
  using std::less;

#include "util/Command.H"
#include "util/Contacts.H"

class SGContainer;


class HydrogenBondsCmd : public Command
{
   public:
      HydrogenBondsCmd(const string& name, Receiver * receiver);
      virtual ~HydrogenBondsCmd();

      virtual bool execute();
      virtual bool isUndoable() const;
      virtual void undo();

      // The rule of util/HBondRule.H: D...A <= dist (Angstrom) and
      // H-D...A <= angle (degrees); shared by every command instance.
      static void setCriteria(double dist, double angle);
      static double maxDistance();
      static double maxAngle();
      // Bonds drawn by the last execute(), for scripts and tests.
      static int lastCount();
      static double lastSearchMs();
      static double lastDrawMs();
      // Cl-/Br- ions as acceptors (default on); off gives the N/O/F count
      // gmx hbond reports.
      static void setHalideAcceptors(bool on);
      static bool halideAcceptors();
      // The atoms and the rule as the view applies them (its bonds, cell,
      // hidden atoms and the settings above): the Contacts table finds its
      // hydrogen bonds with these, so it lists what is drawn.
      static vector<Contacts::Atom> atoms(SGContainer *sg);
      static Contacts::HBondOptions options(SGContainer *sg);
      // (donor, H, acceptor) of each bond the last execute() drew, from 0.
      static const vector<Contacts::HBond>& lastBonds();

   protected:
      virtual void init();

   private:
      static double p_maxDist;
      static double p_maxAngle;
      static int p_lastCount;
      static double p_searchMs;
      static double p_drawMs;
      static bool p_halides;
      static vector<Contacts::HBond> p_lastBonds;
};

#endif
