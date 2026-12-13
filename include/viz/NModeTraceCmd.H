#ifndef NMODETRACECMD_H
#define NMODETRACECMD_H

#include "viz/SGCommand.H"
#include "viz/PropCmd.H"


/**
 */
class NModeTraceCmd : public PropCmd
{
   public:
      NModeTraceCmd(const string& name, Receiver *, IPropCalculation *);
      ~NModeTraceCmd();
      void init();
      bool execute();
      bool changesStructure() const override { return false; }

   protected:

};

#endif
