/**
* @file
*
*
*/
#ifndef _TASKJOB_HH
#define _TASKJOB_HH

#include <chrono>
#include <iostream>
 using std::istream;

#include <string>
  using std::string;

#include <vector>
  using std::vector;

#include "util/SFile.H"
#include "util/EcceURL.H"
#include "util/Preferences.H"
#include "util/IOException.H"
#include "util/EcceException.H"
#include "util/InvalidException.H"
#include "util/DavException.H"
#include "util/ParseException.H"
#include "util/Serializer.H"

#include "tdat/ITaskModel.H"

#include "dsm/EDSI.H"
#include "dsm/Job.H"
#include "dsm/JCode.H"
#include "dsm/Resource.H"
#include "dsm/ResourceDescriptor.H"

class VDoc;


/**
 * Structure containing data related to a calculation job.
 */
struct Jobdata {
  string jobid;      /**< Queue id or pid (workstation jobs) of calculation */
  string clienthost; /**< Machine eccejobstore runs on (no domain) */
  string clientid;   /**< Eccejobstore pid */
  string jobpath;    /**< Full path to calculation run directory on compute host */
};



/**
 * Structure containing data used to launch a calulation job. 
 */
struct Launchdata {
  string machine;           /**< Launch machine */
  unsigned long nodes;      /**< Only applies to clusters or mpp */
  unsigned long totalprocs; /**< # processors (ws and/or mpp) */
  unsigned long threads;    /**< OpenMP threads per MPI rank; 0 = not set (1) */
  unsigned long gpus;       /**< GPUs requested from the queue; 0 = none */
  string gpuType;           /**< GPU type for the request ("" = any) */
  string rundir;            /**< Base directory name as entered in launcher gui */
  string scratchdir;        /**< Launcher gui name is same as full scratch path */
  string user;              /**< User account name */
  string queue;             /**< Launch queue name */
  string priority;          /**< Priority setting on job */
  unsigned long maxmemory;  /**< Maximum memory that may be used (Mb) */
  unsigned long minscratch; /**< Minimum available disk space (Mb) */
  string maxwall;           /**< Maximum amount of time for job to finish */
  string remoteShell;       /**< Type of remote communications shell */
  string account;           /**< Allocation account the job was submitted under */
  string profile;           /**< Allocation profile it was launched with ("" = Default) */
  string forceCsh;          /**< read from calculations saved by older versions; never written */

  Launchdata()
  {
    nodes=totalprocs=threads=gpus=maxmemory=minscratch = 0;
    machine=rundir=scratchdir=user=queue=priority=maxwall=remoteShell=forceCsh="";
    gpuType="";
    account=profile="";
  };
};




/**
 * Represents a task that may be submitted/launched to a compute server
 * for processing.   
 */
class TaskJob : public Job,
                public Resource
{
   public:

      virtual ~TaskJob();

      // Resource virtuals
      virtual vector<Resource *> * getChildren(bool refresh = false);
      virtual void getDeleteMessage(bool & canDelete, string & message);

      // Job virtuals
      virtual bool setStartDate(const string& date);
      virtual string getStartDate() const;

      virtual bool setCompletionDate(const string& date);
      virtual string getCompletionDate() const;

      virtual bool canChangeState(string & message) const;
      virtual bool setState(const ResourceDescriptor::RUNSTATE& state);
      virtual ResourceDescriptor::RUNSTATE getState() const;
      virtual bool setRerun(const bool& rerun);
      virtual bool getRerun() const;
      virtual bool resetForRerun(const ResourceDescriptor::RUNSTATE&
                                 toState=ResourceDescriptor::STATE_ILLEGAL);
      virtual void resetReactionTasks();
      virtual void resetCondensedReactionTasks();
      virtual bool resetForRestart();

      // Left-over and/or old TaskJob implementations
      virtual bool startDate(const string& sdate);
      virtual string startDate() const;

      virtual bool completionDate(const string& cdate);
      virtual string completionDate() const;

      virtual bool jobdata(Jobdata jdata);
      virtual Jobdata jobdata() const;

      virtual bool launchdata(const Launchdata& launchinfo);
      virtual Launchdata launchdata(const bool &useInputProvider = false) const;

      /** The user asked for this job to be cancelled.  eccejobstore reads it
          to tell a cancelled job from one that vanished.  Cleared by
          launch and by any reset to created/ready. */
      virtual bool killRequested(bool requested);
      virtual bool killRequested() const;
      /** The reason given with a user's cancel, kept until the job store
          records it as the run status reason once the job has ended. */
      virtual bool killReason(const string& reason);
      virtual string killReason() const;

      virtual bool joblog(const char* log);
      virtual string joblog(void) const;

      virtual bool startJobLog(const char* rootName);
      virtual bool appendJobLog(const char* log);
      bool appendJobLogCreating(const char* rootName, const char* log);
      virtual bool endJobLog(const char* rootName);
      virtual bool removeJobLog(void);

      virtual bool isInputFileNew() const;

      virtual bool removeInputFiles();

      /** DAV property holding the generator warnings that go with the
          deck in Inputs/ (see CalcEd); cleared with the deck. */
      static string inputWarningsProp();
      /** The same for what the generator tells of the run: the code's name,
          then one fact a line. */
      static string inputFactsProp();
      /** The same for its recommendations: the code's name, then
          "key TAB text" a line (see CalcEd::writeHints). */
      static string inputHintsProp();
      // Fingerprint of the input file as ECCE last generated it (#622).
      static string inputFingerprintProp();
      // The second mark of the same file, see InputMark.
      static string inputMarkProp();

      /** Orbitals from an earlier calculation, kept as an input file so
          that this calculation's own regenerated deck does not remove
          them.  The two properties name the calculation they came from
          and its basis set, for the Calculation Editor to show. */
      /** Name of the guess input the code declares (an auxiliary input
          called guess.*), "" for a code without one. */
      string orbitalGuessFile() const;
      /** Every guess input the code declares (Gaussian 16: the checkpoint
          copy and the Guess=Cards orbitals rebuilt from results.h5). */
      vector<string> orbitalGuessFiles() const;
      /** The guess input this calculation carries, "" when none. */
      string attachedOrbitalGuessFile() const;
      static string orbitalGuessSourceProp();
      /// Name of the calculation whose Hessian is this one's initial Hessian.
      static string hessianFromSourceProp();
      static string orbitalGuessBasisProp();
      /** Name of the initial-Hessian input the code declares
          (inhess.*), "" for a code without one; has... says whether
          this calculation carries one. */
      string hessianInputFile() const;
      /** Point-charge input the code declares (pointcharges.*), "" if none. */
      string pointChargeInputFile() const;
      bool hasPointChargeInput() const;
      bool hasHessianInput() const;
      virtual bool hasOrbitalGuess() const;
      virtual bool clearOrbitalGuess();
      virtual bool removeOutputFiles();

      /** Remove the extracted properties, leaving the calculation's
          settings alone. */
      virtual bool removeProperties();
      virtual bool putInputFile(const string& name, istream *istr);
      virtual bool putOutputFile(const string& name, istream *istr);
      virtual bool putAnyFile(const  string& name, istream* istr);

      virtual vector<string> getDataFileNames(JCode::CodeFileType type) const;
      virtual vector<EcceURL> getDataFiles(JCode::CodeFileType type) const;
      virtual vector<string> getAllFileNames() const;

      virtual istream *getAnyFile(const string& name) const;
      virtual SFile *getAnyFile(const string& name, const SFile *dest) const;
      virtual istream *getAnyFile(const EcceURL& url) const;
      virtual SFile *getAnyFile(const EcceURL& url, const SFile *dest) const;
      virtual istream *getDataFile(JCode::CodeFileType type) const;
      virtual SFile *getDataFile(JCode::CodeFileType type, 
            const SFile *dest) const;
      virtual void getDataFile(JCode::CodeFileType type, 
            TypedFile& dataFile) const;
      virtual vector<string> getOutputTypes();
      virtual EcceURL getLatestDataFile(vector<EcceURL> dataFiles) const;

      virtual EcceURL getDataFileUrl(JCode::CodeFileType type, 
            const string& name) const;


      /**
       * Import an output file.
       * This method is called after the registered import script is called
       * so any intermediate files should exist in the directory.
       * @param dir - path to file to import
       * @param file - file name
       * @return message indicating any problems
       * @throw EcceException - lots of possible errors
       */
      virtual string import( const string& dir, 
                          const string& file)=0;

      virtual string getParseScriptArgs() const;


      virtual void setTaskModel(ITaskModel* model)
;
      virtual void getTaskModel(ITaskModel& model)
;
      virtual string serializeModel(ITaskModel* model);

      virtual bool application(const JCode* code);

      virtual const JCode *application() const;

   protected:

      TaskJob();

      // Resource virtuals
      virtual bool setURL(const EcceURL& url);
      virtual void updateProps();

      /**
       * What updateProps() reads, taken from a listing of the calculation and
       * all below it (EDSI::listTree) instead of requests of its own.
       */
      friend class Resource;
      virtual void adoptListing(const ResourceMetaDataResult& own,
                        const vector<const ResourceMetaDataResult*>& below);

      virtual void   processImportParameters(const Preferences& params)
;

      static string reformatDate(const string& dateFromOutputFile);

      Serializer* getSerializer(string& resourceName);

      VDoc *getVDoc() const;
  
      VDoc *p_vdoc;        /**< Ecce Virtual Document */

      // The calculation's own properties from the listing, for the first
      // getVDoc() after it: a folder's table asks for that at once.
      vector<MetaDataResult> p_listed;
      std::chrono::steady_clock::time_point p_listedAt;

};

#endif

