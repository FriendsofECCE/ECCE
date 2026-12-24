/**
 * @file
 *
 *
 */
#ifndef  MEASUREBASECMD_H
#define  MEASUREBASECMD_H

#include <vector>
#include "util/Command.H"

class Fragment;
class SGFragment;

/**
 * Abstract command for adding measures.
 * Supports undo by keeping track of the index of the added measure
 * so it can be remove.
 */
class MeasureBaseCmd : public Command
{
   public:
      MeasureBaseCmd(const string& name, Receiver * receiver);
      virtual ~MeasureBaseCmd();

      virtual void undo();

   protected:

      /** The atoms to measure: those selected at the first execute, so that
          a Redo with another selection measures the same ones. */
      const std::vector<int>& atomsToMeasure(const SGFragment *frag);
      std::vector<int> p_atoms;

      /** undo data.  We will support undo by removing the new measure. */
      int p_addIndex;

};

#endif




