/**
 * @file
 *
 *
 */
#ifndef JOBPARSER_HH
#define JOBPARSER_HH


#include <functional>
#include <string>
#include <utility>
#include <map>
#include <vector>

using std::string;
using std::map;
using std::vector;
using std::less;


#include "dsm/PropertyInterpreter.H"
#include "dsm/IPropCache.H"

class TaskJob;
class PropertyInterpreter;
class EcceURL;
class RCommand;


/**
 * Class for running scripts to parse data from code output files.
 * Also includes method to import an output file since that uses the
 * same mechanism.
 */
class JobParser
{
   public:
      JobParser(const EcceURL& url);
      ~JobParser(void);

      void setURL(const EcceURL& url);

      // How an import reads the output: runs work() and returns true with
      // its result, or false when the user cancelled. A window hands in one
      // that uses another thread, and work() may outlive a cancelled call:
      // it holds copies only, and touches neither wx nor the data store.
      using ReadFn = std::function<bool(const string& what,
                                        const std::function<bool()>& work,
                                        bool& result)>;
      static const char *const IMPORT_CANCELLED;

      static string importCode(const string& path, string& message,
                               const ReadFn& read = nullptr);

      // Makes the calculation an import goes into; 0 when that is refused.
      using MakeTaskFn = std::function<TaskJob*(const string& name)>;

      // task: what makeTask made, or 0. It is made once the output has been
      // read: a cancel, a closed window or an ended program leaves nothing.
      static bool importCalculation(const char* parseFile,
            const MakeTaskFn& makeTask,
            TaskJob*& task,
            const string& importName,
            string& message,
            const ReadFn& read = nullptr);

      // Import the finished run staged in stageDir as the GROMACS MD task
      // `task`: its output files under the names a live run brings back
      // (gromacs.gmxlog, <sys>_<calc>.gro, <sys>.gmxtop, *.itp,
      // ecce-parse-traj.txt) go through the job monitor and store as for a
      // live run.  Used by the GROMACS run importer only.
      static bool importGromacsTask(TaskJob* task,
            const string& stageDir,
            string& message);

      void cacheParseArgs(const string& tmpDir);

      // Whether the script of this parse type reads several blocks at once.
      static bool takesBatch(const string& codeName, const string& propKey);

      // The parse type has Replace=yes and this block is the whole file or the
      // start of a followed one: its steps replace the stored ones.
      void replaceSteps(const string& codeName, const string& propKey,
                        bool fromFile);

      // False when the script failed; nothing is stored then.
      bool storeProperty(RCommand* localconn,
            const string& codeName,
            const string& propKey,
            propertyMapPairToValue&   properties,
            unsigned long callCount,
            const char* strmBuf,
            string& log, 
            bool fromFile = false);

      // See IPropCache::storePending.
      void storePending(propertyMapPairToValue& properties,
            vector<string>& notStored,
            string& log);

   protected:

      IPropCache *p_propcache;
      TaskJob    *p_task;

      string p_parseArgs;
      string p_parseIn;
      string p_parseOut;
      string p_absoluteParseIn;
      string p_absoluteParseOut;

      // Use this to convert output file date format into the format
      // that the TDateTime constructor can use
      static string reformatDate(const string& dateFromOutputFile);

}; // JobParser

#endif // JOBPARSER_HH

