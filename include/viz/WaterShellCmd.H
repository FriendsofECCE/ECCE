#ifndef WATERSHELLCMD_H
#define WATERSHELLCMD_H

#include <string>

#include "viz/FragCloneCmd.H"

/// Build > Complete Shell with Water (#643), geometry by tdat/WaterShell.H.
class WaterShellCmd : public FragCloneCmd
{
   public:
      WaterShellCmd(const string& name, Receiver *receiver, int ion, int waters,
                    double distance);
      virtual bool execute();
      bool tight() const { return p_tight; }

   protected:
      int p_ion, p_waters;
      double p_distance;
      bool p_tight;
};

#endif
