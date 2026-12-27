///////////////////////////////////////////////////////////////////////////////
// HEADER FILENAME: RefMachine.H
//
//
// CLASS SYNOPSIS:
//    Reference Class for Tracking Registered Machines
//
// EXPORTED TYPES:
//    Class RefMachine
//
// LOCAL TYPES:
//    <None>
//
// SEE ALSO:
//    Class Machine
//      
// DESCRIPTION:
//    RefMachine objects are reference objects containing name-type
//    information about various computational machines (computers).
//
// EXAMPLES:
//    testRefMachine.C
//
///////////////////////////////////////////////////////////////////////////////
#ifndef REFMACHINE_HH
#define REFMACHINE_HH

#include <iostream>
  using std::ostream;
#include <fstream>
  using std::ifstream;

#include <map>
#include <string>
#include <vector>
  using std::map;
  using std::string;
  using std::vector;

class RefMachine
{

public:

    enum machineContextEnum { allMachines, siteMachines, userMachines };

  // Constructors
    // This is A Reference Data Class - No Public Constructors!
    RefMachine(void);
    RefMachine(const string& refname);
    RefMachine(const RefMachine& refMachine);

  // Virtual Destructor
    virtual ~RefMachine(void);
    static void finalize(void);

  // Operators
    RefMachine& operator=(const RefMachine& refMachine);
    bool operator==(const RefMachine& refMachine) const;
    bool operator!=(const RefMachine& refMachine) const;

  // Accessors
    string        refname(void) const;
    string        fullname(void) const;
    string        vendor(void) const;
    string        model(void) const;
    string        proctype(void) const;
    unsigned int  nodes(void) const;
    unsigned int  proccount(void) const;
    string        remshellsString(void) const;
    string        codesString(void) const;
    string        launchOptions(void) const;
    string        shellPath(void) const;
    string        libPath(void) const;
    string        sourceFile(void) const;
    string        shell(void) const;
    string        frontendMachine(void) const;
    string        frontendBypass(void) const;
    // The machine's own allocation query ("" = use the queue manager's)
    string        allocationCommand(void) const;
    bool          singleConnect(void) const;
    bool          checkScratch(void) const;
    bool          isSameDomain(void) const;
    bool          userSubmit(void) const;

    // True when ECCE must not run anything on this machine at all -- no
    // ssh, no file transfer, no job monitoring. Set by the "noRemoteAccess"
    // key in the machine's config file.
    //
    // This is the two-factor-authentication case (issue #94): an
    // interactive 2FA prompt cannot be satisfied by ECCE's automated
    // remote-shell layer, so every remote operation fails and the user
    // loses input generation and output analysis too, neither of which
    // needs the remote machine. With this set, Launch stops after
    // generating the input deck and the submit script locally and tells
    // the user where they are; the user moves, submits and retrieves the
    // job themselves.
    //
    // Distinct from userSubmit(), which still transfers files over ssh and
    // only leaves the final submit command to the user.
    bool          noRemoteAccess(void) const;
    static string exePath(const string& code, const string& refname,
                          const string& vendor="", const string& model="");

    vector<string*>* queues(void) const;
    vector<string>*  remshells(void) const;
    vector<string>*  codes(void) const;

  // Query Operations
    bool hasRemShell(const string& remShell) const;
    static string sshFamilyName(const string& shell);
    bool hasQueue(const string& queue) const;
    bool hasCode(const string& code) const;
    // What the Launcher offers: the Machines line lists the code, or the
    // site or user CONFIG.<refname> gives it a path.
    bool offersCode(const string& code) const;
    /// True for a code ECCE ships (ECCE-QM) on the machine named localhost.
    static bool bundledCode(const string& code, const string& refname);
    /// A bundled code that can also run a registered program: the setting that
    /// chooses ECCE's own ("KEY=VALUE") and its name in $ECCE_HOME/bin.  False
    /// for the other codes.
    static bool ownProgramWhen(const string& code, string& setting, string& program);
    /// The option with which that program, given the input file, says what this
    /// machine lacks for the run (exit status 1); "" for a code without one.
    static string ownProgramCheck(const string& code);

    static RefMachine* refLookup(const string& refname);
    static RefMachine* fullLookup(const string& fullname);
    static RefMachine* abbrevLookup(const string& abbrevname);
    static vector<string>* referenceNames(
                               const machineContextEnum& context = allMachines);

    // Effective CONFIG.<refname> settings: site file, then user file, per key
    // the last non-empty value wins, keys lower-cased, "key: -" in a later
    // file removes the key.  scripts/gensub applies the same rule.
    static map<string,string> config(const string& refname);

    // The memory one core may use on this machine's nodes, in MB, from an
    // effective config (a job script header line "#SBATCH --mem-per-cpu=")
    // or else a queue's memory limit (MB, 0 or INT_MAX = none) shared by
    // procs cores; 0 when neither says.  from says which, for a message.
    static unsigned long memoryPerCoreMB(const map<string,string>& config,
                                         unsigned long queueMemMB,
                                         unsigned long procs, string& from);

    // The PATH shellPath() returns, from an effective config (lower-case
    // keys): xappsPath, perlPath and qmgrPath in front of the system path.
    // Register Machines uses it on its unsaved form.
    static string shellPathFor(const map<string,string>& config);

    // Name with path of the first CONFIG.<refname> that exists (site, then
    // user), "" if none.  For existence checks only; read values with
    // config().
    static string configFile(const string& refname);

    static void markUpdateUserPrefs(void);

    // Modification time and size of a file, "-|" when there is none.
    static string fileStamp(const string& path);
    // The same for every file that lists machines; differs once one changed.
    static string tablesStamp();

protected:

  // Derived Class Accessors
    static bool initialize(const machineContextEnum& context = allMachines);
    static void parseFile(ifstream& inFile, bool skipLocalhost = false);
    bool validate_and_assign(const string& refname);

private:

  // State
    string       p_refname;          // Reference name - unique
    string       p_fullname;         // Including Domain - columbo.emsl.pnl.gov
    string       p_vendor;           // Vendor name
    string       p_model;            // Model name
    string       p_proctype;         // Processor type name
    string       p_remshells;        // Remote Shell commands supported
    string       p_codes;            // Registered Codes with delimiters
    unsigned int p_nodes;            // Number of Physical Nodes
    unsigned int p_proccount;        // Total Number of Processors
    string       p_options;          // Applicable launch options

  // Lazy Update Flag For User Registered Machine Preferences
    static bool  p_markUpdateFlag;

    /**
     * The context the tables were last loaded for.
     *
     * They are loaded ONCE, so whichever caller asks first decides
     * what the whole process can see -- and asking for the user's
     * own machines loads only those. On a fresh install there are
     * none, which left the tables empty and every later lookup
     * failing, including the one for "localhost" (issue #149).
     */
    static machineContextEnum p_loadedContext;


  // Modifiers
    void refname(const char* refname);
    void fullname(const char* fullname);
    void vendor(const char* vendor);
    void model(const char* model);
    void proctype(const char* proctype);
    void nodes(unsigned int nodes);
    void proccount(unsigned int value);
    void remshells(const char* remshells);
    void codes(const char* codes);

  // Encapsulated Behavior
    static void enforce_initialization(
                        const machineContextEnum& context = allMachines);

  // Friends
    friend ostream& operator<< (ostream& os, const RefMachine& refMachine);

}; // RefMachine

#endif /* REFMACHINE_HH */
