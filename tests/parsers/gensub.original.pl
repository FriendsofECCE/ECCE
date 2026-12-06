#!/usr/bin/env perl
#
# Filename: gensub
#
# Description
#   Based on command-line arguments and config files, generate an ecce 
#   job submission script.
#
#   See handleOptions() for description of command line args.
#
#   A submit script from ECCE can be considered to consist of the following:
#     .  header section with gen data ... followed by queue mgr keywords if any
#     .  a env setup section
#     .  custom setup stuff
#     .  running the code
#     .  determination of status (ie ECCE RUN_STATE)
#     .  custom wrapup stuff
#     .  cleanup of files (core scratch...whatever)
#
#   The following options are considered mandatory:
#     . -c code
#     . -Q qmanager
#          a value of "Silver" has special implications (meta scheduler)
#     . -H host machine logical key
#     . -r run directory ( it must already exist)
#     . -i input file
#     . -o output file
#
# WARNING
#  On some platforms (unicos), there is a maximum length for shell variable
#  names.  I think it is 16. (eg EXIT_UNCONVERGED_MIN doesn't work)
#
# --------------------------------------------------------------------
# Notes to those who are supporting new codes or queue managers
# --------------------------------------------------------------------
# The key design elements of this script are:
#   . you extend it for new codes and queues by writing the subroutines
#     named like <code>_<queuemanager>.  For example nwchem_maui (lower case).
#     The queue manager name for non-queued workstations is shell.
#     Illegal subroutine name characters are stripped out (eg '-').
#     This subroutine returns a string which is sh code to be added to
#     the generated submit script.  IMPORTANT: The last thing this
#     subroutine should do is run the code since code that gets added
#     after that, gets and evaluates the exit status.
#     These scripts are at the bottom of this file.  However this can
#     be overridden in the config file too.  If the attribute of the
#     same name (ie nwchem_maui) exists in a config file, it will be used
#     instead of the subroutine.
#   . This script reads configuration information out of a series of
#     config files.  This information is put into %config and can be
#     used to configure different machines/platforms differently.
#
# --------------------------------------------------------------------
# TODO List for this whole module - not just this script.
# --------------------------------------------------------------------
# . combine all the machine related stuff.  Currently there is the
#   Queues file, the CONFIG.* files, submit.* files and the Machines file.
#   See getConfigFileNames to see how many different files I look for
#   just to get the right config information.
# . merge the format and content of the CONFIG.* files and submit.*
#   files.  Currently we only use submit.site so there hasn't been
#   to much of an issue.  The readConfig subroutine tries to handle
#   everything.
# . add more logging to the generated script.  There is less now than
#   there was in the old scripts.
# . Add more error handling to the gensub script so that the launcher
#   gui can potentially capture more errors.  Currently you could
#   specify a Queue Manager but not a Queue and this script would
#   generate an incomplete script.  Of course the launcher gui should
#   not allow that so its not a big deal.
# . have the generated submit script detect errors and return a success
#   or fail status.  Might not be useful since I think it gets run in
#   the background on workstations anyway.
# . test use of 'loop hole'.
# . cleanup of nwchem.p file.  This may mean that we need to have the
#   filestoremove stuff be code dependent which I guess makes sense
#   anyway.
#     

{
  use Getopt::Std;
  use Sys::Hostname;
  use Socket;
  use FindBin;
  use lib $FindBin::RealBin;
  use CshToSh;
  #use strict vars;

  # These are all the command line args (optionally) needed for generating input
  local ($host, $qMgr, $queue, $code, $account, $nodes, $totalprocs,
         $cpuTime, $wallTime, $wallHrMin, $runDir, $scratchDir,
         $inFile, $outFile, $memory, $mem_x_1024, $scratchSpace);
  local ($submitFile);  # this is a cmd line arg too
  local ($jobName);     # extracted for $submitFile
  local ($verbose);     # -v option
  local ($mdSystemName);# -S option -- md jobs only
  local ($mdCalcName);  # -C option -- md jobs only
  local ($metascheduler);    # -Q "Silver"
  local ($requestLines);     # -R: the queue's extra header lines, \n joined

  local ($CC);        # comment character(s)
  local ($ecceHome);  # since we use it often
  local (%config);    # stuff from config files
  local (%history);   # per key: the layers that set or cleared it, in order
  local (@msgs);      # error messages

  # -m (memory) and -x (scratch space) USE a value -- handleOptions does
  # "$memory = $opt_m" and multiplies it by 1024 -- but were declared here
  # without the trailing colon, i.e. as booleans. On the command line that
  # made $opt_m the flag value 1, so "gensub -m 4000" produced a submit
  # script requesting 1 unit of memory and left "4000" as a stray argument.
  # Production launches go through the -p param file, which parses these
  # correctly, which is why it never showed up there.
  getopts(':p:f:H:Q:q:c:a:n:N:K:t:T:w:r:s:i:o:S:C:m:x:R:hv');

  # get this from config files
  $CC = "# ";

  $ecceHome = $ENV{'ECCE_HOME'};

  &handleOptions();

  # keep around the lower case version of the code name
  $lccode = lc($code);

  local (@configFiles);
  @configFiles = &getConfigFileNames();

  # $logFile is temporary - the output is concatenated to the actual
  # output file after the job is run.  You cannot just write to the
  # output file from the beginning since the code may overwrite it.
  # The run directory as one shell word for the lines written below: a
  # Windows run directory is under the user's folder, which can hold a space.
  local $qRunDir = &shWord($runDir);
  local $logfile = "$qRunDir/ecce.submit.log";
  local $statusFile = "$qRunDir/.ecce.status";

  # GENSUB_EXPLAIN=1: where each key's value came from, as JSON lines.  Runs
  # the same readConfig as a real run, before the submit file is touched.
  if ($ENV{'GENSUB_EXPLAIN'}) {
    &readConfig();
    &printExplain();
    exit 0;
  }

  open(SUBMIT,"> $submitFile") || die "Unable to open $submitFile for write";
  print SUBMIT &getHeader();
  &readConfig();
  ##&printConfig();
  # Test hook (tests/queues/config_test.py): the merged key/value pairs.
  if ($ENV{'GENSUB_DUMP_CONFIG'}) {
    &printConfig();
    exit 0;
  }

  # HTCondor gives every job a private /tmp and /var/tmp (MOUNT_UNDER_SCRATCH),
  # so a run directory there does not exist for the job and it is held with
  # "Cannot access initial working directory".  Say so now, not from the pool.
  if (lc($qMgr) eq "htcondor" && $runDir =~ m{^/(?:var/)?tmp(?:/|$)} &&
      $::config{"condorallowtmp"} ne "true") {
    die "HTCondor jobs cannot use a run directory under /tmp or /var/tmp " .
        "($runDir): the pool mounts a private /tmp over it.  Choose a run " .
        "directory under your home directory, or set condorAllowTmp: true " .
        "in CONFIG.$host if your pool does not do that.\n";
  }

  # If using a Queued system, you probably have a header to generate
  if ($metascheduler ne "true") {
    print SUBMIT &mark("request", lc($qMgr)), &provideVariables(&getQMgrKeys),
                 &mark("ecce");
  }

  print SUBMIT "\n$CC Handle interrupts\n";
  print SUBMIT "canceljob() {\n";
  print SUBMIT "  echo \$X_INTERRUPTED > $statusFile\n";
  print SUBMIT "  exit 1\n";
  print SUBMIT "}\n";
  # TERM too (scancel, qdel, the Shell cancel): with the trap the shell
  # waits for the program instead of dying at once, so the program stays in
  # its process tree and the scheduler's KILL still finds it (#855).
  print SUBMIT "trap canceljob INT TERM\n";

  # Always run from the run directory.
  print SUBMIT "\n$CC Change to the run directory\n";
  print SUBMIT "cd $qRunDir || exit 1\n";

  print SUBMIT "\n$CC Remove any left-over ecce files from previous runs\n";
  print SUBMIT "rm -f $statusFile core\n";
  # Do this so we don't have to know when to use > vs >>
  print SUBMIT "rm -f $logfile\n";
  print SUBMIT "touch $logfile\n";  

  local ($preFileExpr);
  $preFileExpr = $::config{$lccode . "prelimfilestoremove"};
  if ($preFileExpr ne "") {
    print SUBMIT "\n$::CC Removing files specified by PrelimFilesToRemove\n";
    print SUBMIT "rm -f $preFileExpr >/dev/null 2>&1\n";
  }

  # create back files if configured to do so
  print SUBMIT &backFiles();

  # Define the various exit state checking at might get used
  print SUBMIT "\n$CC Exit status and ECCE states...\n";
  print SUBMIT &defineStatusSymbols();

  # Modules for this code go before its setup, which may use what they provide.
  my $modules = $config{$lccode . "modules"};
  if (defined($modules) && $modules =~ /\S/ && $modules ne "-") {
    $modules =~ s/^\s+|\s+$//g;
    $modules =~ s/\s*\n\s*/ /g;
    print SUBMIT "\n$CC Load the modules registered for this code\n";
    print SUBMIT "module load $modules\n";
  }

  # If there is a specific setup registered, add it
  if (defined($config{$lccode . "_setup"})) {
    $out = &shSnippet($lccode . "_setup", $config{$lccode . "_setup"});
    print SUBMIT &mark("before", $lccode . "_setup"), &provideVariables($out);
    print SUBMIT "\n", &mark("ecce");
  } else {
    if (defined($config{"setup"})) {
      $out = &shSnippet("setup", $config{"setup"});
      print SUBMIT &mark("before", "setup"), &provideVariables($out);
      print SUBMIT "\n", &mark("ecce");
    }
  }

  # Set environment variables per code...
  print SUBMIT "\n$CC Setting environment variables...\n";
  print SUBMIT &mark("environment", $lccode . "environment"),
               &doEnvironment($lccode), &mark("ecce");

  # Hybrid MPI + OpenMP: the Launcher's processors are ranks x threads.
  if ($threads > 1) {
    print SUBMIT "\n$CC Threads per MPI rank\n";
    print SUBMIT "export OMP_NUM_THREADS=$threads\n";
  }

  # Keep Open MPI's shared memory backing files out of /dev/shm, which
  # is RAM.
  #
  # Open MPI writes one 16MB backing file per run into /dev/shm by
  # default and removes it only on a CLEAN shutdown -- so every job that
  # is cancelled, crashes, times out or is killed by the queue leaves
  # one behind for good.  They accumulate silently on the submitting
  # machine and on every compute server, and push real memory into swap.
  # 404 had collected on one development machine before anyone noticed.
  #
  # Written here, once, rather than beside each code's mpirun line: the
  # code that launches mpirun is not always the one that says so.  ORCA
  # runs it from a %pal block in its own input file, so a per-code fix
  # covered NWChem and Quantum ESPRESSO and silently missed ORCA.  Doing
  # it in the preamble covers every code, including ones added later.
  #
  # Harmless where there is no MPI: an unused environment variable.
  print SUBMIT "\n$CC Keep Open MPI shared memory files with the job, not in /dev/shm\n";
  print SUBMIT "export OMPI_MCA_btl_sm_backing_directory=$qRunDir\n";


  # For loadleveler...
  # Some day we'll need to do copies too.
  if (defined($scratchDir) && $qMgr eq "Maui") {
    print SUBMIT "# Make scratch dir on all nodes.\n";
    print SUBMIT "if [ ! -e ~/.rhosts ]; then touch ~/.rhosts; fi\n";
    print SUBMIT "for node in \$LOADL_PROCESSOR_LIST; do\n";
    print SUBMIT "  if [ `grep -c \"\${node} \$USER\" ~/.rhosts` -eq 0 ]; then echo \"\${node} \$USER\" >> ~/.rhosts; fi\n";
    print SUBMIT "done\n";
    # mkdir -p is the same in the remote login shell whichever it is.
    print SUBMIT "for node in \$LOADL_PROCESSOR_LIST; do\n";
    print SUBMIT "  echo rsh \${node} 'mkdir -p $scratchDir'\n";
    print SUBMIT "  rsh \${node} \"mkdir -p $scratchDir\"\n";
    print SUBMIT "done\n";
  }

  print SUBMIT "\n";
  print SUBMIT "printf \"Starting Job: \" >> $::logfile\n";
  print SUBMIT "date >> $::logfile\n";
  print SUBMIT "printf \"Starting Job (UTC): \" >> $::logfile\n";
  print SUBMIT "date -u +%Y-%m-%dT%H:%M:%SZ >> $::logfile\n";

  print SUBMIT "\n$CC - code/queue manager section...\n";
  print SUBMIT &mark("command", $lccode . "_loophole", $lccode . "command");
  $fct = $lccode . "_loophole";
  # Apparently, subroutine names with '-' characters are illegal.
  $fct =~ s/-//g;
  if (defined($config{$fct})) {
    print SUBMIT &shSnippet($fct, $config{$fct}), "\n";
  } else {
    $fct = $lccode;
    $fct =~ s/-//g;
    $out = eval "&$fct()";
    if ($@ ne "") {
      die "Missing function $fct because $@";
    }
  }

  print SUBMIT &provideVariables($out), &mark("ecce");

  ## NOTE##
  # There should NOT be any extra commands betweent the main body
  # and the call to determineStatus or we'll get the wrong status.
  # So the date has to come later...
  #########
  print SUBMIT "\n$CC - determine state...\n";
  print SUBMIT  &determineStatus();


  if ($sendMetrics) {
    print SUBMIT "\n$CC - capture completed job metrics \n\n";
    print SUBMIT '  Mail ecce_tracking@emsl.pnl.gov << EOM >/dev/null 2>&1'."\n";
    print SUBMIT "$completedTag ".
                 '`date +"%T %d-%h-%y"`: $USER job completed, job was started from '.
                 $domainAddress.
                 ", running ".
                 $code.
                 " on ".
                 $hostFull.
                 " using ".
                 $totalprocs.
                 " processors\n";
    print SUBMIT 'EOM'."\n";
    print SUBMIT "\n\n";
  }


  print SUBMIT "\n";
  print SUBMIT "printf \"Completed Job: \" >> $::logfile\n";
  print SUBMIT "date >> $::logfile\n";
  print SUBMIT "printf \"Completed Job (UTC): \" >> $::logfile\n";
  print SUBMIT "date -u +%Y-%m-%dT%H:%M:%SZ >> $::logfile\n\n";

  # If there is a specific wrapup registered, add it
  if (defined($config{$lccode . "_wrapup"})) {
    $out = &shSnippet($lccode . "_wrapup", $config{$lccode . "_wrapup"});
    print SUBMIT &mark("after", $lccode . "_wrapup"), &provideVariables($out),
                 &mark("ecce");
  } else {
    if (defined($config{"wrapup"})) {
      $out = &shSnippet("wrapup", $config{"wrapup"});
      print SUBMIT &mark("after", "wrapup"), &provideVariables($out),
                   &mark("ecce");
    }
  }

  print SUBMIT &cleanup();

  # Now write the $statusFile file for oc_server
  # Its assumed to have been removed at the start of the job
  # but may have been created externally by the kill process.
  print SUBMIT "if [ ! -e $statusFile ]; then\n  echo \$exitStatus > $statusFile\nfi\n";

  # Concatenate log info to output file and remove log file
  print SUBMIT "\n$CC Adding ecce log info to output file for debugging...";
  print SUBMIT "\nif [ ! -e $::outFile ]; then touch $::qRunDir/$::outFile; fi\n";
  print SUBMIT "echo \"\" >> $::qRunDir/$::outFile \n";
  print SUBMIT "echo \"-----ECCE Log Information-----\" >> $qRunDir/$::outFile \n";
  print SUBMIT "cat $logfile >> $qRunDir/$::outFile \n";
  print SUBMIT "rm -f $logfile\n\n";

  # Probably need to have exit status values here
  print SUBMIT "exit 0\n";

  close(SUBMIT);
  &addModulePrologue($submitFile) if (!@shErrors);
  if (@shErrors) {
    unlink($submitFile);
    die &shErrorReport();
  }
  `chmod 744 $submitFile`;
}

##########################################################################
##########################################################################
# A path as one sh word; a leading ~ or ~/ stays bare so the shell expands it,
# and a plain path is left as it is.
sub shWord($)
{
  my ($p) = @_;
  my $pre = "";
  return $p if $p !~ m{[^A-Za-z0-9_./~+\@%:=,-]};
  $pre = "~/", $p = substr($p, 2) if substr($p, 0, 2) eq "~/";
  $p =~ s/'/'\\''/g;
  return "$pre'$p'";
}

sub defineStatusSymbols() 
{
  use strict vars;
  my ($retval);

  $retval .= "X_INTERRUPTED=302       # caught interrupt - kill \n";
  $retval .= "X_FILE_EXIST=211        # in/out file does not exist\n";
  $retval .= "X_UNEXPECTED_CORE=221   # code exit 0 but core exists\n";
  $retval .= "X_NOT_NORMAL=231        # code exit 0 but no normal-termination line\n";
  $retval .= "X_NOT_CONVERGED=241     # code exit 0 but it says it did not converge\n";

  return $retval;
  nouse strict vars;
}

##########################################################################
# Later determine whether to back up files from config files.  For
# example, back up the output file to *.out *.out.1.  For now, just 
# remove them.
##########################################################################
sub backFiles() 
{
  my $retval = "";
#  $retval = "\n$CC Removing old output file if it exists\n";
#  $retval .= "if ( -e $outFile) rm -f $outFile\n";
  return $retval;
}

##########################################################################
# Description
#   Remove any files specified by the filestoremove keyword in any
#   of the config files.  If this keyword is missing, it really doesn't
#   matter.
##########################################################################
sub cleanup() 
{
  my ($retval);
  my ($fileExpr);
  $retval = "";

  $fileExpr = $::config{$lccode . "filestoremove"};
  if ($fileExpr ne "") {
    $retval .= "\n$::CC Removing files specified by FilesToRemove\n";
    $retval .= "rm -f $fileExpr >/dev/null 2>&1\n\n";
  }
  return $retval;
}

##########################################################################
# Description
#  Grab any keys of the form <code>Environment and add them to the 
#  generated script.  Handle any vars with PATH in them as you would
#  any UNIX path.
#
#  Its questionable whether this section is useful or if its better to
#  handle it in sub <code>_<qmgr>.
##########################################################################
sub doEnvironment() 
{
  use strict vars;
  my ($retval);
  my ($code,$key,@vars,$var);
  my ($evar,$rhs);
  ($code) = @_;
  $key = $code . "environment";
  @vars = split(/\n/,$::config{$key});
  foreach $var (@vars) {
    $var =~ s/^\s*//;
    ($evar,$rhs) = split(/ +/,$var);
    # For any path variables, append if defined
    if ($evar =~ /PATH/i) {
      $retval .= "if [ -n \"\${$evar+set}\" ]; then\n";
      $retval .= "  export $evar=\"\$\{${evar}\}:$rhs\"\n";
      $retval .= "else\n";
      $retval .= "  export $evar=\"$rhs\"\n";
      $retval .= "fi\n";
    } else {
      $retval .= "export $evar=\"$rhs\"\n";
    }
  }
  return $retval;
  nouse strict vars;
}

##########################################################################
# Descrition
#   Do replacements on "exposed" variables.  I could not figure out how
#   to do this gracefully.  All variables are globals.
##########################################################################
sub provideVariables()
{
  use strict vars;
  my ($fixedString);
  ($fixedString) = @_;
  $fixedString =~ s/\$account/$::account/gi;
  # This one has to be case sensitive so as not to accidentally
  # replace $HOST which is intended to be the unix env variable.

  # Need for PBS
  my ($ppn, $wallSeconds);
  $ppn = $::totalprocs/$::nodes;
  # Ranks x threads = processors.  The per-node and per-task values stay
  # empty for a plain MPI job so that their directive lines are dropped
  # and the script is what it was before threads existed.
  my ($tasksPerNode, $cpusPerTask) = ("", "");
  if ($::threads > 1) {
    $tasksPerNode = int(($::mpiRanks + $::nodes - 1)/$::nodes);
    $cpusPerTask = $::threads;
  }
  $wallSeconds = "";
  if ($::wallTime =~ /^(\d+):(\d+):(\d+)$/) {
    $wallSeconds = $1*3600 + $2*60 + $3;
  }

  $fixedString =~ s/\$host/$::host/g;
  $fixedString =~ s/\$qMgr/$::qMgr/gi;
  $fixedString =~ s/\$queue/$::queue/gi;
  $fixedString =~ s/\$code/$::code/gi;
  $fixedString =~ s/\$nodes/$::nodes/gi;
  $fixedString =~ s/\$mpiRanks/$::mpiRanks/gi;
  $fixedString =~ s/\$tasksPerNode/$tasksPerNode/gi;
  $fixedString =~ s/\$cpusPerTask/$cpusPerTask/gi;
  $fixedString =~ s/\$totalprocs/$::totalprocs/gi;
  $fixedString =~ s/\$ppn/$ppn/gi;
  $fixedString =~ s/\$cpuTime/$::cpuTime/gi;
  $fixedString =~ s/\$wallTime/$::wallTime/gi;
  $fixedString =~ s/\$wallHrMin/$::wallHrMin/gi;
  $fixedString =~ s/\$wallSeconds/$wallSeconds/gi;
  $fixedString =~ s/\$runDir/$::runDir/gi;
  $fixedString =~ s/\$scratchDir/$::scratchDir/gi;
  $fixedString =~ s/\$inFile/$::inFile/gi;
  $fixedString =~ s/\$outFile/$::outFile/gi;
  $fixedString =~ s/\$memory/$::memory/gi;
  $fixedString =~ s/\$mem_x_1024/$::mem_x_1024/gi;
  $fixedString =~ s/\$scratchSpace/$::scratchSpace/gi;
  $fixedString =~ s/\$submitFile/$::jobName/gi;
  $fixedString =~ s/\$mdSystemName/$::mdSystemName/gi;
  $fixedString =~ s/\$mdCalcName/$::mdCalcName/gi;

  $fixedString .= "\n";

  # Drop batch directives whose value did not resolve.  The queue-manager
  # blocks in submit.site are hand-written per site, and a variable that
  # is simply not set for this job (no memory requested, no allocation
  # account) used to be substituted with the empty string and emitted
  # anyway -- producing a directive like "#SBATCH --mem=" or a bare
  # "#PBS -A", which sbatch/qsub reject outright, so the whole job fails
  # to submit over a field the user deliberately left blank.  The right
  # thing is to omit the directive and let the scheduler apply its own
  # default.
  #
  # The test is made against the ORIGINAL line, by looking up each
  # variable it names: a substituted line cannot be judged afterwards,
  # because "#PBS -A" (an emptied $account) and "#PBS -nr" (a legitimate
  # flag that never had a value) are indistinguishable by then.
  #
  # Only comment-style directive lines are filtered (#SBATCH, #PBS, #BSUB,
  # #MSUB, #CONDOR, and SGE's "#$ ").  The same function
  # also processes real shell code from CONFIG.<machine>'s setup/wrapup
  # blocks, where "$var" is a shell variable the running script resolves
  # for itself and an "X=" assignment is perfectly legal.
  my %vals = (
    'account'     => $::account,     'host'         => $::host,
    'qmgr'        => $::qMgr,        'queue'        => $::queue,
    'code'        => $::code,        'nodes'        => $::nodes,
    'mpiranks'    => $::mpiRanks,    'taskspernode' => $tasksPerNode,
    'cpuspertask' => $cpusPerTask,
    'totalprocs'  => $::totalprocs,  'cputime'      => $::cpuTime,
    'walltime'    => $::wallTime,    'wallhrmin'    => $::wallHrMin,
    'wallseconds' => $wallSeconds,
    'rundir'      => $::runDir,      'scratchdir'   => $::scratchDir,
    'infile'      => $::inFile,      'outfile'      => $::outFile,
    'memory'      => $::memory,      'mem_x_1024'   => $::mem_x_1024,
    'scratchspace'=> $::scratchSpace,'submitfile'   => $::jobName,
    'mdsystemname'=> $::mdSystemName,'mdcalcname'   => $::mdCalcName,
  );

  my @orig = split(/\n/, $_[0], -1);
  my @fixd = split(/\n/, $fixedString, -1);
  my @kept;
  for (my $i = 0; $i < scalar(@fixd); $i++) {
    my $src = ($i < scalar(@orig)) ? $orig[$i] : "";
    if ($src =~ /^\s*\#(?:(?:SBATCH|PBS|BSUB|MSUB|CONDOR)\b|\$\s)/) {
      my $drop = 0;
      # Longest names first, so $mem_x_1024 is not matched as $memory.
      foreach my $name (sort { length($b) <=> length($a) } keys %vals) {
        next unless $src =~ /\$$name/i;
        my $v = $vals{$name};
        if (!defined($v) || $v eq "" || $v eq "0") { $drop = 1; last; }
      }
      next if $drop;
    }
    push @kept, $fixd[$i];
  }
  $fixedString = join("\n", @kept);

  return $fixedString;
  nouse strict vars;
}


##########################################################################
# $? is the code's own exit value.  Checking for a core file could be more
# robust - make sure there is no core to start with - make sure its
# associated with the current run...
##########################################################################
sub determineStatus()
{
  my ($reval);
  $retval = "exitStatus=\$?\n";
  $retval .= "echo \"$lccode exit status = \$exitStatus\" >> $logfile\n";
  $retval .= "\n$CC look for suspicious core\n";
  $retval .= "if [ -e core ]; then\n";
  $retval .= "  echo \"Unexpected core - setting status to X_UNEXPECTED_CORE\" >> $logfile\n";
  $retval .= "  exitStatus=\$X_UNEXPECTED_CORE\n";
  $retval .= "fi\n";

  # If the output file doesn't even exist, something bad happened.
  $retval .= "\n";
  $retval .= "if [ ! -e $qRunDir/$outFile ]; then\n";
  $retval .= "  echo \"Output file $outFile does not exist - setting status to failed\" >> $logfile\n";
  $retval .= "  exitStatus=\$X_FILE_EXIST\n";

  $retval .= "fi\n";

  # Some codes exit 0 after aborting -- ORCA does when its MPI start-up
  # fails ("binding more processes than cpus"), and the job was then
  # reported as completed with no results.  Where a code prints a line
  # only on success, require it.
  my %normalTermination = (
    'orca' => 'ORCA TERMINATED NORMALLY',
    'ecce-qm' => 'end_of_output',
    'xtb' => 'normal termination of xtb',
    'crest' => 'CREST terminated normally',
    'vina' => 'affinity',
    'mlp' => 'ecce-mlp terminated normally',
  );
  if (defined $normalTermination{$lccode}) {
    my $marker = $normalTermination{$lccode};
    $retval .= "\nif [ \"\$exitStatus\" = 0 ]; then\n";
    $retval .= "  if ! grep -q \"$marker\" $qRunDir/$outFile; then\n";
    $retval .= "    echo \"No '$marker' in $outFile - setting status to failed\" >> $logfile\n";
    $retval .= "    exitStatus=\$X_NOT_NORMAL\n";
    $retval .= "  fi\n";
    $retval .= "fi\n";
  }

  # A run that stops at its iteration limit still ends normally, and its
  # unconverged energy or structure would pass as a result (#614).  An entry
  # is a grep pattern, or [pattern, context] when the pattern also ends a
  # converged or intended run and only counts with the context line within
  # two lines after it, or [pattern, undef, family] when only the last line
  # of the family counts: an optimisation or MD run survives early SCF
  # failures if its final SCF converged (#691).
  my %notConverged = (
    'orca' => ['The optimization did not converge'],
    'cp2k' => [['SCF run NOT converged', undef, 'SCF run (NOT )?converged'],
               'MAXIMUM NUMBER OF OPTIMIZATION STEPS REACHED'],
    'mopac' => ['EXCESS NUMBER OF OPTIMIZATION CYCLES'],
    # xtb exits 0 after an optimization that ran out of cycles.
    'xtb' => ['FAILED TO CONVERGE GEOMETRY OPTIMIZATION'],
    # ecce-mlp stops at its step or time limit and keeps the last structure.
    'mlp' => ['ecce-mlp: NOT CONVERGED'],
    # pw.x ends an md run with the same "maximum number of steps" line, so it
    # counts only before the end of a BFGS relax.
    'quantumespresso' => ['convergence NOT achieved',
               ['The maximum number of steps has been reached',
                'End of BFGS Geometry Optimization']],
  );
  if (defined $notConverged{$lccode}) {
    $retval .= "\nif [ \"\$exitStatus\" = 0 ]; then\n";
    foreach my $entry (@{$notConverged{$lccode}}) {
      my ($marker, $context, $family) = ref($entry) ? @$entry : ($entry);
      my $test = "grep -q \"$marker\" $qRunDir/$outFile";
      $test = "grep -A2 \"$marker\" $qRunDir/$outFile | grep -q \"$context\""
        if defined $context;
      if (defined $family) {
        $test = "grep -E \"$family\" $qRunDir/$outFile | tail -1 | grep -q \"$marker\"";
        $retval .= "  n=`grep -c \"$marker\" $qRunDir/$outFile`\n";
        $retval .= "  if [ \"\$n\" -gt 0 ] && ! $test; then\n";
        $retval .= "    echo \"\$n intermediate '$marker' in $outFile; the final one converged\" >> $logfile\n";
        $retval .= "  fi\n";
      }
      $retval .= "  if [ \"\$exitStatus\" = 0 ] && $test; then\n";
      $retval .= "    echo \"'$marker' in $outFile - setting status to not converged\" >> $logfile\n";
      $retval .= "    exitStatus=\$X_NOT_CONVERGED\n";
      $retval .= "  fi\n";
    }
    $retval .= "fi\n";
  }
  $retval .= "echo \"Final exit status = \$exitStatus\" >> $logfile\n";
  return $retval; 
}

##########################################################################
# Description
#  By knowing the Queue Manager and the config file information,
#  we know which Keys to write out.
#
#  Note the strings that we compare to below should match those in the
#  data/client/config/QueueManagers file.
##########################################################################
sub getQMgrKeys() 
{
  my ($header);

  if (lc($qMgr) ne "shell") {
    $header =  $::config{lc($qMgr)} . "\n";
  } else {
    $header =  "";
  }

  # The queue's own request lines (Register Machines, Queues tab) follow the
  # generated ones; the file is one line per value, so \n stands for a break.
  if (lc($qMgr) ne "shell" && defined($requestLines) && $requestLines ne "") {
    (my $extra = $requestLines) =~ s/\\n/\n/g;
    $header .= $extra . "\n";
  }

  return $header;
}

##########################################################################
# Description
#   Returns default header information that we put at the beginning
#   of each script.
##########################################################################
sub getHeader() 
{
  my ($header);
  $header = "#!/bin/sh\n";
  $header .= "$CC ECCE Submit Script\n";
  $date = `date`;
  chop ($date);
  $version = &getVersion();
  $header .= "$CC Generated $date with ECCE Version $version.\n";
  if (defined($verbose)) {

    # echo all the command line args here
    $header .= "$CC\n";
    $header .= &listOptions($CC);

    # echo the config file name(s)
    $header .= "$CC\n";
    $header .= "$CC Config Files Used:\n";
    foreach $f (@configFiles) {
      $header .= "$CC";
      $header .= "$f\n";
    }
  }
  return $header;
}

##########################################################################
# Description
#   Return name(s) of config file name. 
#   The way this works is that multiple config files can be used if
#   they exist.  They will be read in order of most general to most
#   specific (site, hardware type, machine, user).  If the same
#   attribute exists in more than one file, the last one encountered
#   rules.
##########################################################################
sub getConfigFileNames() 
{
  my (@files,@dirs,@siteDirs,$dir);
  my (@machines,$junk1,$junk2,$vendor,$mode,$processor);

  # ECCE_SITECONFIG_DIRS (set by ECCE's own launcher, from
  # Ecce::siteConfigLayers): the directories the configuration is read from,
  # highest priority first, the user's first and the install's last.
  $home = $ENV{"ECCE_REALUSERHOME"};
  if ($ENV{"ECCE_SITECONFIG_DIRS"} ne "") {
    # ";" on Windows, where a directory starts with "C:".
    my $sep = ($^O eq "MSWin32" || $ENV{"ECCE_SITECONFIG_DIRS"} =~ /;/) ? ";" : ":";
    @dirs = split(/\Q$sep\E/, $ENV{"ECCE_SITECONFIG_DIRS"});
    s{/+$}{} for @dirs;
  } else {
    @dirs = ("$home/.ECCE", "$ecceHome/siteconfig");
  }
  $userConfigDir = shift(@dirs);
  @siteDirs = @dirs;

  # The first site directory that has a file; the whole file, never merged.
  my $siteFile = sub {
    my ($name) = @_;
    foreach $dir (@siteDirs) {
      return "$dir/$name" if (-e "$dir/$name");
    }
    return "";
  };

  my $f = &$siteFile("submit.site");
  push(@files,$f) if ($f ne "");

  # Use the platform info in the Machines files to figure out the
  # hardware architecture config file: the user's machine list first, as
  # the C++ side does, then the site's in order.
  my ($line,$machineDir) = ("","");
  foreach $dir ($userConfigDir, @siteDirs) {
    my $list = ($dir eq $userConfigDir) ? "MyMachines" : "Machines";
    if (open(MACHINES,"<$dir/$list")) {
      @machines = <MACHINES>;
      close(MACHINES);
      ($line) = grep(/$host	/,@machines);
      if ($line ne "") {
        $machineDir = $dir if ($dir ne $userConfigDir);
        last;
      }
    }
  }
  die "Unable to open Machines file" if (!grep(-e "$_/Machines", @siteDirs));

  ($junk1,$junk2,$vendor,$model,$processor)= split(/\t+/,$line);
  $vendor = uc($vendor);
  if ($vendor ne "" && $vendor ne "UNSPECIFIED") {
    $f = &$siteFile("CONFIG.$vendor");
    push(@files,$f) if ($f ne "");

    $model = uc($model);
    if ($model ne "" && $model ne "UNSPECIFIED") {
      $f = &$siteFile("CONFIG.$vendor.$model");
      push(@files,$f) if ($f ne "");

      $processor = uc($processor);
      if ($processor ne "" && $processor ne "UNSPECIFIED") {
        $f = &$siteFile("CONFIG.$vendor.$model.$processor");
        push(@files,$f) if ($f ne "");
      }
    }
  }

  # CONFIG.<host>: the site file of the layer whose Machines defines the
  # machine, else the first layer that has one.
  # GENSUB_SITE_CONFIG / GENSUB_USER_CONFIG: a draft file in place of the
  # machine's site or user file (Register Machines' preview of unsaved edits).
  my $siteConfig = $ENV{'GENSUB_SITE_CONFIG'} ne "" ? $ENV{'GENSUB_SITE_CONFIG'}
                 : $machineDir ne "" ? "$machineDir/CONFIG.$host"
                 : &$siteFile("CONFIG.$host");
  my $userConfig = $ENV{'GENSUB_USER_CONFIG'} ne "" ? $ENV{'GENSUB_USER_CONFIG'}
                                                    : "$userConfigDir/CONFIG.$host";
  push(@files,$siteConfig) if ($siteConfig ne "" && -e $siteConfig);
  push(@files,$userConfig) if (-e $userConfig);

  return @files;
}

##########################################################################
# Description
#  Returns version number that generated the script.
##########################################################################
sub getVersion() 
{
  my ($version);
  $version = `cat $ecceHome/data/client/config/Version`;
  chop $version;
  return $version;
}

##########################################################################
# Description
#   Read in site-specified config file to control this script.
#   Later maybe override with user file if it exists.
#   The file format can be one of three things:
#  key: value pairs like the old CONFIG.* files
#  key  value pairs
#  key {...}
#   A value of "-" clears the key (it removes what an earlier file set).
##########################################################################
sub readConfig() 
{
  foreach $file (@configFiles) {
    if (open(CONFIG,"< $file")) {
      while (<CONFIG>) {
        if (/^\s*\/\//) { next };
        if (/^\s*#/) { next };
        if (/^\s*$/) { next };

        if (/^\s*(.*)\s*\{(.*)\}/) {
          $value = $2;
          $key = $1;
        } elsif (/^\s*(.*)\s*\{/) {
         # read block
         $key = $1;
         $key =~ s/\s*$//;
         $value = "";
         while (<CONFIG>) {
           if (/^\}/) { last} ;
           $value .= $_;
         }
        } else {
          # one-liner: "key: value" (old CONFIG.* files) or "key value".
          # A colon form needs the colon right after the first word, so
          # "key value:with:colons" is a space form.
          if (/^\s*([^\s:]+)\s*:\s*(.*)/) {
            $key = $1;
            $value = $2;
          } elsif (/^\s*(\S+)\s+(.*)/) {
            $key = $1;
            $value = $2;
          } else {
            $key = $_;
            $value = "";
          }
        }
        $key =~ s/^\s*//;
        $key =~ s/\s*$//;
        $value =~ s/^\s*//;
        $value =~ s/\s*$//;
        # "key: -" in a later file clears the key; it is never a value.
        if ($value eq "-") {
          delete $config{lc($key)};
          push @{$::history{lc($key)}}, [$file, undef];
        } elsif ($value ne "") {
          $config{lc($key)} = $value;
          push @{$::history{lc($key)}}, [$file, $value];
        }
      }
      close CONFIG;
    } else {
      print "WARNING: Unable to open $file for read.\n";
    }
  }
}


##########################################################################
# Description
#   Print the config file associative array.
##########################################################################
sub printConfig()
{
  foreach $key (sort keys %config) {
    ($v = $config{$key}) =~ s/\n/\\n/g;
    print "$key: $v\n";
  }
}

##########################################################################
# Description
#   Which layer a config file is: submit.site, vendor (CONFIG.VENDOR[.MODEL
#   [.PROC]]), site (CONFIG.<host> in siteconfig) or user (~/.ECCE).
##########################################################################
sub sourceTag($)
{
  my ($f) = @_;
  my $uh = $ENV{"ECCE_REALUSERHOME"};
  return "user" if ($ENV{"GENSUB_USER_CONFIG"} ne "" && $f eq $ENV{"GENSUB_USER_CONFIG"});
  return "site" if ($ENV{"GENSUB_SITE_CONFIG"} ne "" && $f eq $ENV{"GENSUB_SITE_CONFIG"});
  return "user" if ($userConfigDir ne "" && index($f, "$userConfigDir/") == 0);
  return "user" if ($uh ne "" && index($f, "$uh/.ECCE/") == 0);
  return "submit.site" if ($f =~ m{/submit\.site$});
  return "site" if ($f =~ m{/CONFIG\.\Q$host\E$});
  return "vendor";
}

##########################################################################
# Description
#   GENSUB_ANNOTATE=1 (Register Machines' job script preview): a comment line
#   "#@ecce-section <part> <layer>" where a part of the script that a CONFIG
#   key supplies starts, and "ecce" where ECCE's own text resumes.  The layer
#   is the file that last set the first of `keys` that has a value (user,
#   site, vendor or submit.site), else built-in.  Without the variable the
#   script is unchanged.
##########################################################################
sub mark()
{
  return "" unless $ENV{'GENSUB_ANNOTATE'};
  my ($part, @keys) = @_;
  my $layer = "built-in";
  foreach my $k (@keys) {
    my $h = $::history{$k};
    next unless $h && @$h && defined($h->[-1][1]);
    $layer = &sourceTag($h->[-1][0]);
    last;
  }
  $layer = "" if ($part eq "ecce");
  return "#\@ecce-section $part $layer\n";
}

##########################################################################
# Description
#   One JSON object per key that any layer set or cleared.  "value" is null
#   and "source" is "cleared" when the last layer was a "key: -"; "overridden"
#   lists the earlier layers (value null = that layer cleared).  Keys in no
#   layer are absent: the built-in default applies.
##########################################################################
sub printExplain()
{
  require JSON::PP;
  my $json = JSON::PP->new->canonical->ascii;
  foreach my $key (sort keys %::history) {
    my @h = @{$::history{$key}};
    my $last = pop @h;
    my $cleared = !defined($last->[1]);
    my %o = (key => $key,
             value => $cleared ? undef : $last->[1],
             source => $cleared ? "cleared" : &sourceTag($last->[0]),
             file => $last->[0],
             overridden => [map { {source => &sourceTag($_->[0]),
                                   file => $_->[0], value => $_->[1]} } @h]);
    print $json->encode(\%o), "\n";
  }
}

##########################################################################
# Description
#   Assign $opt_* to reasonable variable names  
#   Take arguments either at the command line or from a param file.
#   The latter is necessary to handle problems with shell cmd length
#   overflow.
##########################################################################
sub handleOptions()
{
  # Default where not provided
  $submitFile = "submit__";
  $nodes = 1;
  $totalprocs = 1;
  $threads = 1;

  $host = $opt_H if defined ($opt_H);
  $qMgr = $opt_Q if defined ($opt_Q);
  $queue = $opt_q if defined ($opt_q);
  $code = $opt_c  if defined ($opt_c);
  $account = $opt_a  if defined ($opt_a);
  $nodes = $opt_N  if defined ($opt_N);
  $totalprocs = $opt_n  if defined ($opt_n);
  $threads = $opt_K  if defined ($opt_K);
  $cpuTime = $opt_t  if defined ($opt_t);
  $wallTime = $opt_T  if defined ($opt_T);
  $wallHrMin = $opt_w  if defined ($opt_w);
  $runDir   = $opt_r  if defined ($opt_r);
  $scratchDir   = $opt_s  if defined ($opt_s);
  $inFile   = $opt_i  if defined ($opt_i);
  $outFile   = $opt_o  if defined ($opt_o);
  if (defined ($opt_m)) {
    $memory     = $opt_m;
    $mem_x_1024 = $opt_m * 1024;
  }
  $scratchSpace = $opt_x  if defined ($opt_x);
  $verbose   = "true" if defined ($opt_v);
  $submitFile   = $opt_f if defined ($opt_f);
  $mdSystemName = $opt_S  if defined ($opt_S);
  $mdCalcName = $opt_C  if defined ($opt_C);
  $requestLines = $opt_R if defined ($opt_R);

  # The parameters can be sent in via a param file also.  They
  # override anything specified at the command line.
  if ($opt_p) {
     open (PARAM,"<$opt_p") || die ("Param file specified but not found.");
#open(DEBUG,">/tmp/klsgensub");
     while (<PARAM>) {
#print DEBUG;
      s/\r?\n\z//;
      $_ =~ s/^\s*//;
      # The value is the rest of the line: a path can hold a space.
      ($opt,$value) = split(/ +/,$_,2);
      $value =~ s/\s+\z// if defined($value);

      $host = $value if ($opt =~ /-H/);
      $hostFull = $value if ($opt =~ /-d/);
      $qMgr = $value if ($opt =~ /-Q/);
      $queue = $value if ($opt =~ /-q/);
      $code = $value  if ($opt =~ /-c/);
      $account = $value  if ($opt =~ /-a/);
      $nodes = $value  if ($opt =~ /-N/);
      $totalprocs = $value  if ($opt =~ /-n/);
      $threads = $value  if ($opt =~ /-K/);
      $cpuTime = $value  if ($opt =~ /-t/);
      $wallTime = $value  if ($opt =~ /-T/);
      $wallHrMin = $value  if ($opt =~ /-w/);
      $runDir   = $value  if ($opt =~ /-r/);
      $scratchDir   = $value  if ($opt =~ /-s/);
      $inFile   = $value  if ($opt =~ /-i/);
      $outFile   = $value  if ($opt =~ /-o/);
      if ($opt =~ /-m/) {
        $memory     = $value;
        $mem_x_1024 = $value * 1024;
      }
      $scratchSpace = $value  if ($opt =~ /-x/);
      $verbose   = "true" if ($opt =~ /-v/);
      $submitFile   = $value if ($opt =~ /-f/);
      $mdSystemName = $value  if ($opt =~ /-S/);
      $mdCalcName = $value  if ($opt =~ /-C/);
      $requestLines = $value if ($opt =~ /-R/);
     }
     close(PARAM);
#close(DEBUG);
  }

  # MPI ranks = processors / threads per rank (at least 1).
  $threads = 1 if !defined($threads) || $threads !~ /^\d+$/ || $threads < 1;
  $mpiRanks = int($totalprocs/$threads);
  $mpiRanks = 1 if $mpiRanks < 1;

  # Make the job name the tail of the submit file path
  (@tmp) = split(/\//,$submitFile);
  $size = $tmp;
  $jobName = @tmp[$size-1];
  $jobName =~ s/submit__//;
  $jobName = substr($jobName,0,14);

  $metascheduler   = "true" if ($opt_Q =~ /Silver/i);

  if ($opt_h) {
    &usage();
    exit(-1);
  }

  if ( !defined($qMgr) || !defined($code) || !defined($host) ||
       !defined($runDir) || !defined($inFile) || !defined($outFile)) {
    ##&listOptions();
    die "QueueManager, Code, Machine, Run Dir, Input File, Output File must be specified\n";
  }
}

###########################################################################
# Description
#   Echo the options specified on the command line in comment form.
###########################################################################
sub listOptions()
{
  ($CP) = @_;    # comment prefix - optional 
  my ($info);

  $info = "$CP Machine: $host\n"  if defined($host);
  $info .= "$CP QueueManager: $qMgr\n"  if defined($qMgr);
  $info .= "$CP Queue: $queue\n"  if defined($queue);
  $info .= "$CP Code: $code\n"  if defined($code);
  $info .= "$CP Account: $account\n"  if defined($account);
  $info .= "$CP CPU Time: $cpuTime\n"  if defined($cpuTime);
  $info .= "$CP Wall Time: $wallTime\n"  if defined($wallTime);
  # Decide what to show based on whether its a queued system or not
  $info .= "$CP # Processors: $nodes\n"  if  !defined($queue);
  $info .= "$CP # Nodes: $nodes\n"  if defined($queue);
  $info .= "$CP # TotalProcessors: $totalprocs\n"  if defined($queue);
  $info .= "$CP # Threads per rank: $threads\n"  if defined($queue) && $threads > 1;

  $info .= "$CP Run Directory: $runDir\n"  if defined($runDir);
  $info .= "$CP Scratch Directory: $scratchDir\n"  if defined($scratchDir);
  $info .= "$CP Input File: $inFile\n"  if defined($inFile);
  $info .= "$CP Output File: $outFile\n"  if defined($outFile);
  $info .= "$CP Memory: $memory\n"  if defined($memory);
  $info .= "$CP Scratch Space: $scratchSpace\n"  if defined($scratchSpace);

  return $info;
}

###########################################################################
# TODO
###########################################################################
sub usage()
{
  print "gensub -Q <QueueManager> -c <CodeName> -H <Machine> -r <RunDir>\n";
  print "       -i <In Filename> -o <Out Filename> -e <ECCE Dir>\n";
  print "       -q <QueueName> -N <#Nodes> -n <total_tasks> -s <ScratchDir>\n";
  print "       -a <Account> -t <CPUTime> -T<WallTime> -m <Memory>\n";
  print "       -f <script file name> h -v\n";
  print "\n";
  print "   -v verbose output\n";
  print "   -h this message\n";
}


###########################################################################
# Shell text the generated script is made of.  Everything gensub writes
# itself is POSIX sh; text a site or user supplies in CONFIG.<machine> (setup,
# wrapup, <code>Command, <code>_loophole, ...) is checked by shSnippet().
###########################################################################

# "$var = path", then the path replaced by $ECCE_<CODE> when that is set.
sub pathVar()
{
  my ($var, $path, $envVar) = @_;
  # Quoted when it needs it: "C:/Program Files/..." on Windows.
  if ($path =~ m{[^\w/.,:+@%=-]}) { (my $q = $path) =~ s/'/'\\''/g; $path = "'$q'"; }
  return "$var=$path\n" .
         "if [ -n \"\${$envVar+set}\" ]; then\n  $var=\$$envVar\nfi\n";
}

# A code's custom command from CONFIG, checked and translated.
sub userCmd()
{
  my ($key) = @_;
  return &shSnippet($key, $::config{$key});
}

# Returns the snippet as sh.  Plain `setenv N V`, `set N = V`, csh redirections
# and `exit (n)` are translated; anything else csh is collected in
# @::shErrors and reported once the script is generated, so a site sees every
# offending line in one run.  The rules are CshToSh's, shared with ecce-csh2sh,
# which also rewrites the structured forms (if, foreach, source) on request.
sub shSnippet()
{
  my ($key, $text) = @_;
  return $text if (!defined($text) || $text eq "");
  my $res = CshToSh::snippet($text);
  foreach my $iss (@{$res->{issues}}) {
    push @::shErrors, sprintf("  %s, line %d: %s\n      ECCE job scripts are POSIX sh; write: %s\n",
                              $key, $iss->{line}, $iss->{text}, $iss->{want});
  }
  return $res->{text};
}

# `module` and `ml` are shell functions that Lmod and Environment Modules
# define for interactive and bash shells only, so under /bin/sh (dash) a
# site's "module load" is "not found".  When the script uses either as a
# command, define the module command once, before the first use.  Lmod's
# prefix is found from the environment, then from the LMOD_PKG= line of the
# distribution's profile.d file (grepped, not sourced: those are bash).
sub modulePrologue()
{
  return <<'EOT';
# Make the module command available (job scripts are sh, not bash)
if ! command -v module >/dev/null 2>&1; then
  _ecce_p=$(sed -n 's/^[[:space:]]*\(export[[:space:]]\{1,\}\)\{0,1\}LMOD_PKG=["'"'"']\{0,1\}\([^"'"'"'; ]*\).*/\2/p' /etc/profile.d/*lmod*.sh 2>/dev/null | head -n 1)
  case $_ecce_p in *'$'*) _ecce_p= ;; esac
  for _ecce_m in "${LMOD_PKG:+$LMOD_PKG/init/sh}" "${MODULESHOME:+$MODULESHOME/init/sh}" "${LMOD_CMD:+${LMOD_CMD%/libexec/*}/init/sh}" "${_ecce_p:+$_ecce_p/init/sh}" /etc/profile.d/lmod.sh /usr/share/lmod/lmod/init/sh /etc/profile.d/modules.sh /usr/share/Modules/init/sh /etc/profile.d/z00_lmod.sh; do
    [ -n "$_ecce_m" ] && [ -r "$_ecce_m" ] && . "$_ecce_m" && break
  done
fi
if ! command -v module >/dev/null 2>&1; then
  echo "module command not available in sh; 'module load' will fail (no Lmod or Environment Modules init file found)" >&2
  echo "module command not available in sh; 'module load' will fail (no Lmod or Environment Modules init file found)" >> LOGFILE
fi
EOT
}

sub addModulePrologue()
{
  my ($file) = @_;
  open(my $in, "<", $file) || return;
  my @lines = <$in>;
  close($in);
  my $cmd = qr/(?:^|[;&|(`{]|\b(?:then|do|else|elif|if|while|until)\b)\s*(?:module|ml)(?:\s|;|$)/;
  my $at;
  for (my $i = 0; $i < @lines; $i++) {
    next if $lines[$i] =~ /^\s*#/;
    if ($lines[$i] =~ $cmd) { $at = $i; last; }
  }
  return if !defined($at);
  my $pro = &modulePrologue();
  $pro =~ s/LOGFILE/$logfile/;
  splice(@lines, $at, 0, $pro, "\n");
  open(my $out, ">", $file) || return;
  print $out @lines;
  close($out);
}

sub shErrorReport()
{
  return "The job script would contain csh syntax, which ECCE no longer runs " .
         "(job scripts are POSIX sh, #!/bin/sh).\n" .
         "Fix these entries (line numbers count within the entry) in the config " .
         "file that defines them, one of those listed below; see " .
         "GETTING_STARTED.md, \"Job scripts are POSIX sh\".  " .
         "ecce-csh2sh --check (--user or --siteconfig) lists them with the file " .
         "and line, and ecce-csh2sh --convert rewrites what can be rewritten:\n" .
         join("", @::shErrors) .
         "Config files read: " . join(", ", @configFiles) . "\n";
}

###########################################################################
#         Code/QueueManager Implementation Subroutines
###########################################################################


###########################################################################
# Gaussian 98/03/09/16 differ only in names.  $tag is the variable holding
# the path ("g16"), $envOverride the environment variable that may replace
# it, $cmdKey the config key of a custom command.
###########################################################################
sub gaussianScript()
{
  my ($tag, $label, $envOverride, $cmdKey) = @_;
  my ($retval,$exe,$cmd);
  $retval = "";
  $exe = $config{$lccode};
  if ($exe eq "") { die "Path for $label not found"; }
  $cmd = &userCmd($cmdKey);

  # We still need to check the environment to allow the user
  # to override the path like we did with the previous implementation
  $retval .= &pathVar($tag, $exe, $envOverride);
  # A Windows path (C:\G09W\g09.exe) has no '/' for ${tag%/*} to strip;
  # Windows takes forward slashes as well.
  $retval .= "$tag=\$(printf '%s' \"\$$tag\" | tr '\\\\' '/')\n";
  # Gaussian for Windows separates folders in GAUSS_EXEDIR with ';'.
  $retval .= "case \"\$(uname -s)\" in MINGW*|MSYS*|CYGWIN*) gsep=';' ;; *) gsep=':' ;; esac\n";
  $retval .= "if [ -n \"\${GAUSS_EXEDIR+set}\" ]; then\n";
  $retval .= "  export GAUSS_EXEDIR=\"\${GAUSS_EXEDIR}\${gsep}\${$tag%/*}\"\n";
  $retval .= "else\n";
  $retval .= "  export GAUSS_EXEDIR=\"\${$tag%/*}\"\n";
  $retval .= "fi\n";
  $retval .= "if [ -n \"\${LD_LIBRARY_PATH+set}\" ]; then\n";
  $retval .= "  export LD_LIBRARY_PATH=\"\${$tag%/*}:\${LD_LIBRARY_PATH}\"\n";
  $retval .= "else\n";
  $retval .= "  export LD_LIBRARY_PATH=\"\${$tag%/*}\"\n";
  $retval .= "fi\n";
  $retval .= "echo \"Using $tag path: \$$tag\" >> $::logfile\n";

  # For NQS and NQE systems use the system defined $TMPDIR, if available,
  # otherwise use the user configured scratch directory (if defined)
  if (defined($::scratchDir)) {
    $retval .= "export GAUSS_SCRDIR=$::scratchDir\n";
    $retval .= "echo \"Using $::scratchDir as GAUSS_SCRDIR\" >> $::logfile\n";
  } elsif ($::qMgr eq "NQS" || $::qMgr eq "NQE") {
    $retval .= "if [ -n \"\${TMPDIR+set}\" ]; then\n  export GAUSS_SCRDIR=\$TMPDIR\n";
    $retval .= "  echo \"Using \$TMPDIR as GAUSS_SCRDIR\" >> $::logfile\n";
    $retval .= "fi\n";
  }

  if ($cmd ne "") {
    $retval .= "$cmd\n";
  } else {
    # Gaussian for Windows cannot read its input from standard input
    # ("invalid file name ... stdin"); it takes the file names instead.
    $retval .= "case \"\$(uname -s)\" in\n";
    $retval .= "  MINGW*|MSYS*|CYGWIN*) \"\$$tag\" $::inFile $::outFile > $::outFile.stdout 2>&1 ;;\n";
    $retval .= "  *) \"\$$tag\" < $::inFile > $::outFile 2>&1 ;;\n";
    $retval .= "esac\n";
  }
  return $retval;
}

sub gaussian98() { return &gaussianScript("g98", "G98", "ECCE_GAUSSIAN98", "gaussian-98command"); }
sub gaussian16() { return &gaussianScript("g16", "G16", "ECCE_GAUSSIAN16", "gaussian-16command"); }
sub gaussian09() { return &gaussianScript("g09", "G09", "ECCE_GAUSSIAN09", "gaussian-09command"); }
sub gaussian03() { return &gaussianScript("g03", "G03", "ECCE_GAUSSIAN03", "gaussian-03command"); }

###########################################################################
# Description
#   Use parallel for multiple nodes.
#
#   To Run nwchem under Maui/LL.
#   In the future, run under /scratch and use a poe commands file
#   that uses copyexe to copy nwchem to all the /scratch directories.
#   Heres the nwchem.ll snipet:
#     cp /u/windus/nwchem/bin/SP1/nwchem /scratch/nwchem
#     cat << EOFcat > poe.commands
#     /u1/d3g681/bin/copyexe /scratch/nwchem
#     /scratch/nwchem /u/windus/h2o.2.nw
#     quit
#     EOFcat
#     time poe -procs 1 -newjob yes -cmdfile poe.commands
#
#    Notice that nwchem does not allow the full domain name for
#    the host in the nwchem.p file.  You will get a very confusing
#    "Permission denied" error.
# NWChem finds its solvent boxes (spce.rst ...) only through an nwchemrc in
# the run directory (no leading dot) or $HOME; Debian's nwchem-data ships
# none and aborts silently in solvation. MD decks run through nwchem() as
# well as nwchemmd(), so the input is tested for a prepare/md task. Resolved
# on the compute host; an existing run-directory nwchemrc is the user's.
sub nwchemrcSnippet()
{
  my $guard = "if [ ! -e nwchemrc ] && grep -qiE '^[[:space:]]*task[[:space:]]+(prepare|md)' $::inFile 2>/dev/null; then\n";
  my $body = <<'EONWRC';
  nwsolv=
  for d in /usr/share/nwchem/solvents "$NWCHEM_TOP/src/data/solvents" \
      "$(dirname "$(dirname "$(command -v "$nwchem" 2>/dev/null)")")/share/nwchem/solvents"; do
    if [ -d "$d" ]; then nwsolv=$d; break; fi
  done
  if [ -n "$nwsolv" ]; then
    for s in spce meoh clfm thfs; do
      if [ -f "$nwsolv/$s.rst" ]; then echo "$s $nwsolv/$s.rst" >> nwchemrc; fi
    done
  fi
EONWRC
  return $guard . $body . "fi\n";
}

###########################################################################
sub nwchem() 
{
  use strict vars;
  my ($retval,$nwchem,$parallel,$cmd);
  $retval = "";
  $nwchem = $::config{$::lccode};
  if ($nwchem eq "") { die "Path for nwchem not found"; }
  $cmd = &userCmd("nwchemcommand");

  # We still need to check the environment to allow the user
  # to override the path like we did with the previous implementation
  $retval .= &pathVar("nwchem", "$nwchem", "ECCE_NWCHEM");

  # For running the ECCE distribution of NWChem, set $LD_LIBRARY_PATH to
  # find libgfortran.so.1
  if ($nwchem =~ /3rdparty\/nwchem\/bin/) {
    $retval .= "if [ -n \"\${LD_LIBRARY_PATH+set}\" ]; then\n";
    $retval .= "  export LD_LIBRARY_PATH=\"\${nwchem%/*}/../lib:\${LD_LIBRARY_PATH}\"\n";
    $retval .= "else\n";
    $retval .= "  export LD_LIBRARY_PATH=\"\${nwchem%/*}/../lib\"\n";
    $retval .= "fi\n";
  }

  # For NQS and NQE systems use the system defined $TMPDIR, if available,
  # otherwise use the user configured scratch directory (if defined)
  if (defined($::scratchDir)) {
    $retval .= "export SCRATCH_DIR=$::scratchDir\n";
    $retval .= "echo \"Using $::scratchDir as nwchem SCRATCH_DIR\" >> $::logfile\n";
  } elsif ($::qMgr eq "NQS" || $::qMgr eq "NQE") {
    $retval .= "if [ -n \"\${TMPDIR+set}\" ]; then\n  export SCRATCH_DIR=\$TMPDIR\n";
    $retval .= "  echo \"Using \$TMPDIR as nwchem SCRATCH_DIR\" >> $::logfile\n";
    $retval .= "fi\n";
  }

  $retval .= &nwchemrcSnippet();

  if ($cmd ne "") {
    $retval .= "$cmd\n";
  } elsif ($::totalprocs <= 1) {
    $retval .= "\"\$nwchem\" $::inFile > $::outFile 2>&1\n";
  } elsif ($::totalprocs > 1) {
    $retval .= "\n$::CC - Generating submit file for NWChem built with MPI\n";
    $retval .= "\n$::CC - Path to mpirun if running an ECCE deployed NWChem\n";
    $retval .= "mpibindir=\${nwchem%/*}/../../system/bin\n";
    $retval .= "if [ -d \$mpibindir ]; then\n";
    $retval .= "  PATH=\"\$mpibindir:\$PATH\"; export PATH\n";
    $retval .= "fi\n";
    $retval .= "mpirun -np $::totalprocs \"\$nwchem\" $::qRunDir/$::inFile > $::qRunDir/$::outFile 2>&1 < /dev/null\n";
  }
  return $retval;
  nouse strict vars;
}

sub nwchemmd() 
{
  use strict vars;
  my ($retval,$nwchem,$parallel,$cmd);
  $retval = "";
  # $nwchem = $::config{$::lccode};
  # hardwire the configured code to nwchem so all the machine registration
  # <machine>.CONFIG files don't have to change
  $nwchem = $::config{"nwchem"};
  if ($nwchem eq "") { die "Path for nwchem not found"; }
  $cmd = &userCmd("nwchemcommand");

  # We still need to check the environment to allow the user
  # to override the path like we did with the previous implementation
  $retval .= &pathVar("nwchem", "$nwchem", "ECCE_NWCHEM");

  # For NQS and NQE systems use the system defined $TMPDIR, if available,
  # otherwise use the user configured scratch directory (if defined)
  if (defined($::scratchDir)) {
    $retval .= "export SCRATCH_DIR=$::scratchDir\n";
    $retval .= "echo \"Using $::scratchDir as nwchem SCRATCH_DIR\" >> $::logfile\n";
  } elsif ($::qMgr eq "NQS" || $::qMgr eq "NQE") {
    $retval .= "if [ -n \"\${TMPDIR+set}\" ]; then\n  export SCRATCH_DIR=\$TMPDIR\n";
    $retval .= "  echo \"Using \$TMPDIR as nwchem SCRATCH_DIR\" >> $::logfile\n";
    $retval .= "fi\n";
  }

  $retval .= &nwchemrcSnippet();

  if ($cmd ne "") {
    $retval .= "$cmd\n";
  } elsif ($::totalprocs <= 1) {
    $retval .= "\"\$nwchem\" $::inFile > $::outFile 2>&1\n";
  } elsif ($::totalprocs > 1) {
    # parallel is assumed to be in the same location as nwchem itself.
    $retval .= "\n$::CC - Generating setup file for use with Parallel\n";
    $retval .= "rm -f nwchem.p\n";
    $retval .= "if [ -n \"\${ECCE_NWCHEM_P+set}\" ]; then\n";
    $retval .= "cp \$ECCE_NWCHEM_P nwchem.p\n";
    $retval .= "else\n";
    $retval .= "cat << EOCAT > nwchem.p\n";
    $retval .= "\$USER `hostname` $::totalprocs \"\$nwchem\" $::qRunDir\n";
    $retval .= "EOCAT\n";
    $retval .= "fi\n";
    $retval .= "loc=\${nwchem%/*}\n";
    $retval .= "\$loc/parallel nwchem $::qRunDir/$::inFile > $::qRunDir/$::outFile 2>&1\n";
  }
  return $retval;
  nouse strict vars;
}

###########################################################################
# Description
#   GAMESS-UK
###########################################################################
###########################################################################
# Description
#   ORCA (issue #38)
#
#   Unlike NWChem/GAMESS-UK/etc, ORCA must never be wrapped in an
#   external "mpirun -np N" -- its own driver launches mpirun
#   internally, controlled by a "%pal nprocs N end" block that has to
#   be IN THE INPUT FILE. ai.orca (scripts/parsers/ai.orca) can write
#   that block itself now, from a Processors setting in the theory
#   dialog -- but only if the user explicitly set it above the default
#   of 1, since the real launch-time processor count isn't known yet
#   when the calc editor built the input file. If the user didn't set
#   it explicitly, it's prepended here instead, right before running,
#   now that $::totalprocs is finally known. Confirmed against a real
#   ORCA 6.1.1 install: plain "orca file.inp" with a %pal block (either
#   one) runs a real multi-process MPI job; wrapping it in mpirun
#   yourself is not how ORCA parallelism works and was not tested (nor
#   needed). Also confirmed: ORCA silently uses the LAST %pal block if
#   there happen to be two, so this checks the input file directly
#   rather than risking an explicit edit-time choice getting overridden
#   by (or itself overriding) the queue's actual allocation.
###########################################################################
sub orca()
{
  use strict vars;
  my ($retval,$orca,$cmd,$hasOwnPal,$content);
  $retval = "";
  $orca = $::config{$::lccode};
  if ($orca eq "") { die "Path for ORCA not found"; }
  $cmd = &userCmd("orcacommand");

  $retval .= &pathVar("orca", "$orca", "ECCE_ORCA");
  $retval .= &cpSplit($::inFile);
  $retval .= "echo \"Using ORCA path: \$orca\" >> $::logfile\n";
  # Debian and Ubuntu desktops have the GNOME screen reader at /usr/bin/orca,
  # a Python script that exits 0 without output when given an input file.
  $retval .= "orcafile=\$(command -v \"\$orca\" 2>/dev/null)\n";
  $retval .= "orcabad=\n";
  $retval .= "if [ -n \"\$orcafile\" ] && head -n 1 \"\$orcafile\" 2>/dev/null | grep -q python; then\n";
  $retval .= "  orcabad=\"ORCA: \$orcafile is the GNOME screen reader, not the ORCA quantum chemistry program. Set ORCA's full path for this machine in Tools > Register Machines > Codes.\"\n";
  $retval .= "  echo \"\$orcabad\" >> $::logfile\n";
  $retval .= "fi\n";

  if ($cmd ne "") {
    $retval .= "$cmd\n";
  } else {
    $hasOwnPal = 0;
    if (open(my $fh, "<", $::inFile)) {
      local $/;
      $content = <$fh>;
      close($fh);
      $hasOwnPal = 1 if (defined($content) && $content =~ /%pal\b/i);
    }
    if ($::totalprocs > 1 && !$hasOwnPal) {
      $retval .= "\n$::CC - Prepend %pal so ORCA's own driver launches mpirun itself\n";
      $retval .= "if [ ! -e $::inFile.orig ]; then cp $::inFile $::inFile.orig; fi\n";
      $retval .= "echo '%pal nprocs $::totalprocs end' > $::inFile.tmp\n";
      $retval .= "cat $::inFile.orig >> $::inFile.tmp\n";
      $retval .= "mv $::inFile.tmp $::inFile\n";
    }
    # ORCA starts its parallel part with mpiexec (Windows, Microsoft MPI)
    # or mpirun; without one it stops at once, so run on one core instead.
    $retval .= "case \"\$(uname -s)\" in MINGW*|MSYS*|CYGWIN*) orcampi=mpiexec ;; *) orcampi=mpirun ;; esac\n";
    $retval .= "if grep -qi '^[[:space:]]*%pal' $::inFile && ! command -v \$orcampi >/dev/null 2>&1; then\n";
    $retval .= "  echo \"ORCA: \$orcampi not found, running on 1 core. Parallel ORCA needs Microsoft MPI (Windows) or Open MPI.\" >> $::logfile\n";
    $retval .= "  perl -i -ne 'print unless /^\\s*%pal\\b/i' $::inFile\n";
    $retval .= "fi\n";
    $retval .= "if [ -z \"\$orcabad\" ]; then \"\$orca\" $::inFile > $::outFile 2>&1; else echo \"\$orcabad\" > $::outFile; false; fi\n";
    $retval .= &orcaIrcEnds($::inFile, $::outFile);
  }
  $retval .= &cpRuns($::inFile, $::outFile, "\"\$orca\" CPIN",
                     "grep 'FINAL SINGLE POINT ENERGY' FILE | tail -1 | awk '{print \$NF}'", 1);
  return $retval;
  nouse strict vars;
}

# An IRC's two end points have their own orbitals (<job>_IRC_B.gbw and
# _IRC_F.gbw), which ORCA never prints.  A converter from the binary file
# would have to redo ORCA's AO ordering, so ORCA itself prints them: the
# job's input with the IRC removed, MOREAD NoIter from the end gbw and the
# end geometry.  Each block is appended under a heading orca.desc's PTMO
# entry takes (orca.mo's MO entry does not), so a failure here only means
# no end-point orbitals (#751).
sub orcaIrcEnds
{
  my ($in, $out) = @_;
  my $perl = <<'PERL';
my ($in, $gbw, $xyz, $dst) = @ARGV;
open(my $fh, "<", $in) or exit 1;
my (@o, $skip, $chg, $mult);
while (<$fh>) {
  if ($skip) { $skip = 0 if /^\s*end\b/i; next; }
  if (/^\s*%irc\b/i) { $skip = 1 unless /\bend\s*$/i; next; }
  if (/^\s*\*\s*(?:xyz|xyzfile|int|gzmt)\s+(-?\d+)\s+(\d+)/i) { ($chg, $mult) = ($1, $2); last; }
  s/\bIRC\b/MOREAD NoIter/i if /^\s*!/;
  push(@o, $_);
}
exit 1 unless defined $chg;
open(my $oh, ">", $dst) or exit 1;
print $oh @o, "%moinp \"$gbw\"\n* xyzfile $chg $mult $xyz\n";
PERL
  my $r = "\n$::CC - Orbitals at the end points of an IRC (#751)\n";
  $r .= "orcaStatus=\$?\n";
  $r .= "cat > ecce_ircend.pl <<'ECCE_PERL_END'\n$perl" . "ECCE_PERL_END\n";
  # The TS block is appended again under the same heading, first, so that
  # orca.desc's PTMO entry sees the three blocks in one rule.
  my $awk = "awk 'f==0 && /^MOLECULAR ORBITALS/ {print \"ECCE-IRC-END-ORBITALS\"; f=1; next} f==1 {print; if (/MULLIKEN POPULATION ANALYSIS/) exit}'";
  $r .= "if [ -s ${in}_IRC_Full_trj.xyz ]; then\n";
  $r .= "  $awk $out > ecce_irc_all.blk\n";
  $r .= "  for e in B F; do\n";
  $r .= "    g=${in}_IRC_\$e.gbw; x=${in}_IRC_\$e.xyz\n";
  $r .= "    if [ -s \"\$g\" ] && [ -s \"\$x\" ] && perl ecce_ircend.pl $in \"\$g\" \"\$x\" ecce_irc_\$e.inp; then\n";
  $r .= "      \"\$orca\" ecce_irc_\$e.inp > ecce_irc_\$e.out 2>&1\n";
  $r .= "      $awk ecce_irc_\$e.out >> ecce_irc_all.blk\n";
  $r .= "    fi\n";
  $r .= "    rm -f ecce_irc_\$e.*\n";
  $r .= "  done\n";
  $r .= "  cat ecce_irc_all.blk >> $out\n";
  $r .= "  rm -f ecce_irc_all.blk\n";
  $r .= "fi\n";
  $r .= "rm -f ecce_ircend.pl\n";
  $r .= "(exit \$orcaStatus)\n";
  return $r;
}

#############################################################################
# Counterpoise (#1091).  ai.ecceqm / ai.orca append the monomer decks to the
# one input file after "# ecce-run <name>" lines.  cpSplit leaves the complex
# deck in the input file (so the code runs on it as always) and writes the
# others to ecce-cp-<name>.<ext>; cpRuns, after the main run, runs them in
# sequence and appends the energies to the output as one block, which
# counterpoise.parse turns into properties.  The input file is kept whole as
# <input>.cp-all, so a re-run splits it again.
#############################################################################
sub cpSplit
{
  my ($in) = @_;
  (my $ext = $in) =~ s/.*\.//;
  my $r = "\n$::CC - counterpoise: split the monomer decks off the input\n";
  $r .= "if grep -q '^# ecce-run ' $in || [ -e $in.cp-all ]; then\n";
  $r .= "  [ -e $in.cp-all ] || cp $in $in.cp-all\n";
  $r .= "  awk -v main=$in -v ext=$ext 'BEGIN{o=main} /^# ecce-run /{o=\"ecce-cp-\" \$3 \".\" ext; next} {print > o}' $in.cp-all\n";
  $r .= "fi\n";
  return $r;
}

# $run: the command line for one deck, with CPIN for its file; $energy: a
# shell pipeline printing the energy of the output file named FILE.
sub cpRuns
{
  my ($in, $out, $run, $energy, $pal) = @_;
  (my $ext = $in) =~ s/.*\.//;
  my $r = "\ncpstatus=\$?\n";
  $r .= "if ls ecce-cp-*.$ext >/dev/null 2>&1; then\n";
  $r .= "  cppal=\$(grep -i -m1 '^[[:space:]]*%pal' $in)\n" if ($pal);
  $r .= "  for cpin in ecce-cp-*.$ext; do\n";
  $r .= "    cpname=\${cpin#ecce-cp-}; cpname=\${cpname%.$ext}\n";
  $r .= "    if [ -n \"\$cppal\" ]; then (echo \"\$cppal\"; cat \$cpin) > \$cpin.tmp; mv \$cpin.tmp \$cpin; fi\n" if ($pal);
  (my $cmd = $run) =~ s/CPIN/\$cpin/g;
  $r .= "    $cmd > ecce-cp-\$cpname.out 2>&1 || cpstatus=1\n";
  $r .= "  done\n";
  $r .= "  { echo 'begin counterpoise'\n";
  $r .= "    grep '^# ecce-cp-points ' $in | awk '{print \"points \" \$3}'\n";
  (my $eOut = $energy) =~ s/FILE/$out/;
  (my $eFrag = $energy) =~ s/FILE/\$cpout/;
  $r .= "    echo \"complex \$($eOut)\"\n";
  $r .= "    for cpout in ecce-cp-*.out; do\n";
  $r .= "      cpname=\${cpout#ecce-cp-}; cpname=\${cpname%.out}\n";
  $r .= "      echo \"\$cpname \$($eFrag)\"\n";
  $r .= "    done\n";
  $r .= "    echo 'end counterpoise'; } >> $out\n";
  $r .= "fi\n";
  $r .= "(exit \$cpstatus)\n";
  return $r;
}

#############################################################################
# ECCE-QM, the engine bundled with ECCE (src/qm).  It is not installed
# anywhere a CONFIG file would name, so with no path configured the copy next
# to ECCE's own programs is used; ECCE_ECCEQM in the environment, or an
# "ecce-qm:" line in CONFIG.<machine>, replaces it.  The report goes to the
# declared output file on stdout, errors after it, and the job's thread count
# is the processor count asked for.
#############################################################################
sub ecceqm()
{
  use strict vars;
  my ($retval,$exe,$cmd);
  $retval = "";
  $exe = $::config{$::lccode};
  $exe = "$::ecceHome/bin/ecce-qm" if (!defined($exe) || $exe eq "");
  $cmd = &userCmd("ecce-qmcommand");

  $retval .= &pathVar("ecceqm", "$exe", "ECCE_ECCEQM");
  $retval .= "echo \"Using ecce-qm path: \$ecceqm\" >> $::logfile\n";
  $retval .= "OMP_NUM_THREADS=$::totalprocs\nexport OMP_NUM_THREADS\n";
  $retval .= "ECCE_BASIS_DIR=\"$::ecceHome/data/admin/basissets\"\nexport ECCE_BASIS_DIR\n";
  $retval .= &cpSplit($::inFile);
  if ($cmd ne "") {
    $retval .= "$cmd\n";
  } else {
    # results.h5 at full precision; the job store keeps it when it passes
    # its checks (#690).
    $retval .= "\"\$ecceqm\" --results results.h5 $::inFile > $::outFile 2>&1\n";
  }
  $retval .= &cpRuns($::inFile, $::outFile, "\"\$ecceqm\" CPIN",
                     "grep '^energy_total' FILE | tail -1 | awk '{print \$2}'", 0);
  return $retval;
  nouse strict vars;
}

###########################################################################
# MOPAC.
#
# Two things make this different from every other code's sub here:
#
#   1. MOPAC takes its data set as a plain argument and writes almost
#      nothing to stdout (just a one-line "Job ... ended normally"), so
#      the usual "$code $inFile > $outFile" shape produces an empty
#      output file.  The real output goes to a file MOPAC names itself.
#
#   2. MOPAC names that file by stripping a known extension out of the
#      INPUT file name -- by substring, which is why MOPAC.edml has to
#      call the input "mopac.mop" and nothing more inventive (feeding it
#      "mopac.mopin" makes it write "mopac    in.out"; verified against
#      the real MOPAC 23.1.2 binary).  So the output is always
#      "<basename>.out", a generic extension Apache has no MIME mapping
#      for, which is exactly the failure mode the ORCA .in/.out episode
#      documented.
#
# Both are handled by symlinking the distinctive name MOPAC.edml
# declares (mopac.mopout) onto the file MOPAC will write (mopac.out),
# BEFORE running -- not by moving the file afterwards, because
# eccejobmonitor tails the declared output file live while the job runs
# and would have nothing to read until the very end.
#
# THREADS=n is MOPAC's only parallelism control and it is shared-memory
# threading, so there is no mpirun wrapper here; the thread count is
# injected into the input file's keyword line by mopac.launchpp
# (<LaunchPreprocessor>) before this script ever runs.
###########################################################################
# A Prepare task (input gromacs.gmxprep, written by md.gmxprep): builds the
# solvated, neutral system the later tasks start from.  Four steps, each
# announced in the output file with its tool output below it; the first
# failure puts that tool's words in the output file and ends the script
# false.  Step 1 depends on SOURCE; the rest are shared.  A later SOURCE
# (MINFF files staged from the client, a ligand through acpype) is another
# arm of the case in step 1 and must leave step1.gro and topol.top.
# Written for sh: no arrays, no [[ ]].
sub gromacsPrepare()
{
  my ($t, $restart);
  $restart = $::mdSystemName . "_" . $::mdCalcName . ".gro";
  $t = <<'PREPEOF';

@@CC@@ - Read the recipe; md.gmxprep has checked every value.
SOURCE=protein FF=amber99sb-ildn WATER=tip3p HIS=auto IGNH=1 MERGE=1 NEUT=1
BOX=dodecahedron DIST=1.0 CENTER= SIZE= CONC=0.15 RMIN=0.6 PNAME=NA NNAME=CL PQ=1
while IFS='=' read -r k v; do
  case "$k" in
    SOURCE) SOURCE=$v;; FF) FF=$v;; WATER) WATER=$v;; HIS) HIS=$v;;
    IGNH) IGNH=$v;; NEUT) NEUT=$v;; MERGE) MERGE=$v;; BOX) BOX=$v;; DIST) DIST=$v;; CENTER) CENTER=$v;; SIZE) SIZE=$v;;
    CONC) CONC=$v;; RMIN) RMIN=$v;; PNAME) PNAME=$v;; NNAME) NNAME=$v;; PQ) PQ=$v;;
  esac
done < @@IN@@
rm -f @@OUT@@
: > @@OUT@@

@@IONAWK@@
prepStep() {
  echo "ECCE-PREPARE step $1/4 $2" >> @@OUT@@
  echo "ECCE-PREPARE step $1/4 $2" >> @@LOG@@
}
# Runs the command with its output kept; a failure ends the step.
prepRun() {
  "$@" > prep.step 2>&1 < /dev/null
  prepRc=$?
  cat prep.step >> @@LOG@@
  cat prep.step >> @@OUT@@
  if [ $prepRc -ne 0 ]; then
    echo "$1 $2 failed with status $prepRc" >> @@LOG@@
    return 1
  fi
}
genionRun() {
  echo SOL | "$gmx" genion -s ions.tpr -o ion.gro -p topol.top \
      -pname "$PNAME" -pq "$PQ" -nname "$NNAME" $GENION_NEUT $GENION_CONC $GENION_RMIN
}

case "$WATER" in
  tip3p|spc|spce|opc3|tip3p-fb) WBOX=spc216.gro;;
  tip4p|tip4pew|opc|tip4p-fb)   WBOX=tip4p.gro;;
  tip5p)          WBOX=tip5p.gro;;
  *) echo "No water box is known for the water model $WATER" >> @@OUT@@; WBOX="";;
esac
GENION_CONC=""
GENION_NEUT="-neutral"
[ "$NEUT" = 0 ] && GENION_NEUT=""
if [ "`echo "$CONC" | awk '{print ($1 > 0)}'`" = 1 ]; then GENION_CONC="-conc $CONC"; fi
# genion's own default is 0.6 nm; it is passed only when it differs
GENION_RMIN=""
[ "`echo "$RMIN" | awk '{print ($1 != 0.6)}'`" = 1 ] && GENION_RMIN="-rmin $RMIN"

(
  [ -n "$WBOX" ] || exit 1

  # The mineral keeps its own cell: DIST (nm) is a water layer added on top
  # of it, 0 adds none.  Without water there is nothing for genion to
  # replace, so a charged mineral stays charged and the summary says so.
  MINFF_WATER=0
  if [ "$SOURCE" = minff ] && [ "`echo "$DIST" | awk '{print ($1 > 0)}'`" = 1 ]; then
    MINFF_WATER=1
  fi
  if [ "$SOURCE" = minff ]; then prepStep 1 minff; else prepStep 1 pdb2gmx; fi
  case "$SOURCE" in
    minff)
      # staged by Launch from what the editor built on the client; includes
      # in folders (min.ff/) arrive flat
      if [ ! -f topol.gmxmin ] || [ ! -f conf.gmxmin ]; then
        echo "The mineral topology and structure (topol.gmxmin, conf.gmxmin) were not staged." >> @@OUT@@
        exit 1
      fi
      for f in *__SLASH__*; do
        [ -f "$f" ] || continue
        d=`echo "$f" | sed 's#__SLASH__#/#g;s#\.gmxff$##'`
        mkdir -p "`dirname "$d"`" && mv "$f" "$d"
      done
      cp topol.gmxmin topol.top
      cp conf.gmxmin step1.gro
      : > prep.pdb2gmx
      ;;
    protein)
      # an imported force field arrives flat as <name>.ff__SLASH__<file>;
      # pdb2gmx searches the current directory first
      for f in *__SLASH__*; do
        [ -f "$f" ] || continue
        d=`echo "$f" | sed 's#__SLASH__#/#g;s#\.gmxff$##'`
        mkdir -p "`dirname "$d"`" && mv "$f" "$d"
      done
      set -- *.gmxpdb
      pdb=$1
      [ -f "$pdb" ] || pdb=@@SYS@@.pdb
      # pdb2gmx goes by the extension, and a staged name may not end in .pdb;
      # a lone UNK atom that is an ion gets the force field's name for it
      awk -v ff="$FF" -f ecce_ions.awk "$pdb" > prep_in.pdb 2> prep.ions
      cat prep.ions >> @@OUT@@
      pdb=prep_in.pdb
      opts=""
      [ "$IGNH" = 1 ] && opts="$opts -ignh"
      [ "$MERGE" = 1 ] && opts="$opts -merge all"
      prepRun "$gmx" pdb2gmx -f "$pdb" -ff "$FF" -water "$WATER" $opts \
          -o step1.gro -p topol.top -i posre.itp || exit 1
      cp prep.step prep.pdb2gmx
      # Unmerged chains all restrain under the one name POSRES; give each its
      # own POSRES_<chain id> too, so a run can restrain some chains only.
      for f in topol_*_chain_*.itp; do
        [ -f "$f" ] || continue
        cid=${f##*_chain_}; cid=${cid%.itp}
        [ -f "posre_${f#topol_}" ] || continue
        printf '\n; Position restraints for this chain alone\n#ifdef POSRES_%s\n#include "posre_%s"\n#endif\n' \
          "$cid" "${f#topol_}" >> "$f"
      done
      ;;
    *) echo "Unknown SOURCE $SOURCE" >> @@OUT@@; exit 1;;
  esac

  # Solvent placed in the Builder (#1118): its waters came through pdb2gmx
  # as SOL; keep them and the structure's cell, and add no more.
  PRESOLV=`awk 'NR > 2 && substr($0, 6, 5) ~ /^(SOL|HOH|WAT) *$/ && substr($0, 11, 5) ~ /^ *O/ { n++ } END { print n + 0 }' step1.gro`
  PREBOX=`tail -n 1 step1.gro | awk '{ print ($1 > 0 && $2 > 0 && $3 > 0) }'`
  # A mineral typed with its water and ions (from the Builder, #1140): the
  # structure is the system; no water layer, and ions only to neutralise.
  MINFF_SYSTEM=0
  if [ "$SOURCE" = minff ] && [ "$PRESOLV" -gt 0 ]; then
    MINFF_SYSTEM=1
    [ $MINFF_WATER = 1 ] && echo "The structure has its own water; the water layer of $DIST nm is not added." >> @@OUT@@
    MINFF_WATER=0
    awk '/\[ *molecules *\]/ { f = 1; next } f && NF == 2 && $1 !~ /^;/ { s = s (s ? ", " : "") $1 " " $2 }
         END { print "Molecules in the structure: " s }' topol.top >> @@OUT@@
  fi
  prepStep 2 editconf
  if [ "$SOURCE" != minff ] && [ "$PRESOLV" -gt 0 ] && [ "$PREBOX" = 1 ]; then
    cp step1.gro step2.gro
    # the box in editconf's wording, which the summary below reads
    tail -n 1 step2.gro | awk '
      function acosd(x) { return atan2(sqrt(1 - x * x), x) * 180 / 3.14159265358979 }
      { for (i = NF + 1; i <= 9; i++) $i = 0
        la = sqrt($1 * $1 + $4 * $4 + $5 * $5); lb = sqrt($6 * $6 + $2 * $2 + $7 * $7)
        lc = sqrt($8 * $8 + $9 * $9 + $3 * $3)
        print "Solvent already present in the structure; its cell is kept."
        printf "new box vectors : %.3f %.3f %.3f (nm)\n", la, lb, lc
        printf "new box angles  : %.2f %.2f %.2f (degrees)\n",
          acosd(($6 * $8 + $2 * $9 + $7 * $3) / (lb * lc)),
          acosd(($1 * $8 + $4 * $9 + $5 * $3) / (la * lc)),
          acosd(($1 * $6 + $4 * $2 + $5 * $7) / (la * lb)) }' > prep.step
    cat prep.step >> @@OUT@@
    BOX=cell
  elif [ "$SOURCE" = minff ]; then
    # z is the stacking direction: lengthen its component of the cell vector
    # and keep the tilt, which editconf -box would drop
    n=`wc -l < step1.gro | tr -d ' '`
    head -n `expr $n - 1` step1.gro > step2.gro
    tail -n 1 step1.gro | awk -v d="$DIST" -v add=$MINFF_WATER '
      { for (i = NF + 1; i <= 9; i++) $i = 0
        if (add) $3 = $3 + d
        printf "%10.5f%10.5f%10.5f%10.5f%10.5f%10.5f%10.5f%10.5f%10.5f\n", $1,$2,$3,$4,$5,$6,$7,$8,$9 }' >> step2.gro
    # no editconf here (it prints no box when it changes none): lengths and
    # angles from the vectors, in editconf's own wording
    tail -n 1 step2.gro | awk '
      function acosd(x) { return atan2(sqrt(1 - x * x), x) * 180 / 3.14159265358979 }
      { a = $1; b = $2; c = $3; v1y = $4; v1z = $5; v2x = $6; v2z = $7; v3x = $8; v3y = $9
        # v1 = (a, v1y, v1z), v2 = (v2x, b, v2z), v3 = (v3x, v3y, c)
        la = sqrt(a * a + v1y * v1y + v1z * v1z); lb = sqrt(v2x * v2x + b * b + v2z * v2z)
        lc = sqrt(v3x * v3x + v3y * v3y + c * c)
        printf "new box vectors : %.3f %.3f %.3f (nm)\n", la, lb, lc
        printf "new box angles  : %.2f %.2f %.2f (degrees)\n",
          acosd((v2x * v3x + b * v3y + v2z * c) / (lb * lc)),
          acosd((a * v3x + v1y * v3y + v1z * c) / (la * lc)),
          acosd((a * v2x + v1y * b + v1z * v2z) / (la * lb)) }' > prep.step
    BOX=cell
  else
    # the box is sized round the solute, which is then placed at CENTER
    CENTERARG=""
    [ -n "$CENTER" ] && CENTERARG="-center $CENTER"
    if [ -n "$SIZE" ]; then
      # a box of the user's size (an off-centre solute with room to pull);
      # three lengths make it rectangular, whatever BOX says
      prepRun "$gmx" editconf -f step1.gro -o step2.gro -c $CENTERARG -bt triclinic -box $SIZE || exit 1
    else
      prepRun "$gmx" editconf -f step1.gro -o step2.gro -c $CENTERARG -bt "$BOX" -d "$DIST" || exit 1
    fi
  fi
  cp prep.step prep.editconf

  prepStep 3 solvate
  if [ "$SOURCE" != minff ] && [ "$PRESOLV" -gt 0 ]; then
    echo "Solvent already present in the structure ($PRESOLV water molecules); gmx solvate skipped." >> @@OUT@@
    echo "Solvent already present in the structure; gmx solvate skipped." >> @@LOG@@
    cp step2.gro step3.gro
  elif [ $MINFF_SYSTEM = 1 ]; then
    echo "Solvent already present in the structure ($PRESOLV water molecules); no water layer added, gmx solvate skipped." >> @@OUT@@
    cp step2.gro step3.gro
  elif [ "$SOURCE" = minff ] && [ $MINFF_WATER = 0 ]; then
    echo "No water layer requested; the mineral keeps its cell and no water is added." >> @@OUT@@
    cp step2.gro step3.gro
  else
    prepRun "$gmx" solvate -cp step2.gro -cs "$WBOX" -o step3.gro -p topol.top || exit 1
  fi

  prepStep 4 genion
  RC=1.0
  PERIODIC=""
  RCCAP=1.0
  if [ "$SOURCE" = minff ]; then RCCAP=0.5; PERIODIC="periodic-molecules = yes"; fi
  # genion only reads charges from the .tpr, but grompp still wants the pair
  # list (5% longer than the cut-off) inside half the shortest box vector: a
  # small box (one ion in water) or a mineral cell needs a shorter cut-off
  {
    RC=`tail -n 1 step3.gro | awk -v cap=$RCCAP '
      { for (i = NF + 1; i <= 9; i++) $i = 0
        v[0,0] = $1; v[0,1] = $4; v[0,2] = $5; v[1,0] = $6; v[1,1] = $2; v[1,2] = $7
        v[2,0] = $8; v[2,1] = $9; v[2,2] = $3; m = cap
        for (k = 0; k < 3; k++) {
          l = 0.5 * sqrt(v[k,0] ^ 2 + v[k,1] ^ 2 + v[k,2] ^ 2)
          if (l < m) m = l
          if (v[k,k] < m) m = v[k,k]
        }
        printf "%.3f\n", int(m / 1.05 * 980) / 1000 }'`
    [ -n "$RC" ] || RC=0.5
  }
  cat > ions.mdp <<MDPEOF
integrator = steep
nsteps = 0
cutoff-scheme = Verlet
coulombtype = cutoff
rcoulomb = $RC
rvdw = $RC
pbc = xyz
$PERIODIC
MDPEOF
  # A net charge is only a note.  Every GROMOS force field draws one
  # warning (its twin-range parametrisation), which is the one allowed here.
  maxwarn=0
  case "$FF" in gromos*) maxwarn=1;; esac
  prepRun "$gmx" grompp -f ions.mdp -c step3.gro -p topol.top -o ions.tpr -maxwarn $maxwarn || exit 1
  cp prep.step prep.grompp
  QSYS=`sed -n 's/.*System has non-zero total charge: *\([-0-9.eE+]*\).*/\1/p' prep.grompp | head -1`
  QSYS=${QSYS:-0}
  if [ $MINFF_SYSTEM = 1 ] && [ -z "$GENION_CONC" ] &&
     { [ "$NEUT" = 0 ] || [ "`echo "$QSYS" | awk '{ print ($1 < 0.01 && $1 > -0.01) }'`" = 1 ]; }; then
    echo "The structure's ions are kept (total charge $QSYS); genion adds none." >> @@OUT@@
    cp step3.gro ion.gro
  elif [ "$SOURCE" = minff ] && [ $MINFF_WATER = 0 ] && [ $MINFF_SYSTEM = 0 ]; then
    echo "No solvent to replace with ions; the charge of the mineral is left as it is." >> @@OUT@@
    cp step3.gro ion.gro
  elif [ "$NEUT" = 0 ] && [ -z "$GENION_CONC" ]; then
    echo "Neutralising is off and the salt concentration is 0: no ions are added." >> @@OUT@@
    cp step3.gro ion.gro
  else
    [ $MINFF_SYSTEM = 1 ] && echo "The structure's total charge is $QSYS: genion replaces water by $PNAME/$NNAME to neutralise it." >> @@OUT@@
    if ! prepRun genionRun; then
      # gmx's own text names neither the cause nor the editor's fields.
      if grep -q 'No more replaceable solvent' prep.step; then
        if [ "$SOURCE" = minff ]; then WFIELD="Water layer above the mineral"; else WFIELD="Distance to edge"; fi
        echo "genion could not place every ion: too few waters lie at least $RMIN nm (Minimum ion distance) from the structure and from the ions already placed. Make \"$WFIELD\" larger or \"Minimum ion distance\" smaller." >> @@OUT@@
      fi
      exit 1
    fi
    if [ "$SOURCE" = minff ]; then
      # genion names the ion atom after the molecule (Na), but min.ff's
      # ions.itp calls the atom Na+; grompp warns about the mismatch and the
      # tasks after this one would need -maxwarn.  Write the topology's name.
      "$gmx" grompp -f ions.mdp -c ion.gro -p topol.top -pp processed.top -o fix.tpr -maxwarn 9 > prep.fix 2>&1 < /dev/null
      for ion in "$PNAME" "$NNAME"; do
        an=`awk -v m="$ion" '
          /^\[ *moleculetype *\]/ { st = 1; next }
          /^\[ *atoms *\]/ { if (cur == m) st = 3; else st = 0; next }
          /^\[/ { st = 0; next }
          /^;/ || NF == 0 { next }
          st == 1 { cur = $1; st = 2; next }
          st == 3 { print $5; exit }' processed.top`
        [ -n "$an" ] || continue
        awk -v ion="$ion" -v an="$an" '
          NR > 2 { r = substr($0, 6, 5); gsub(/ /, "", r)
                   if (r == ion) $0 = substr($0, 1, 10) sprintf("%-5s", an) substr($0, 16) }
          { print }' ion.gro > ion.fixed && mv ion.fixed ion.gro
      done
    fi
  fi
  cp ion.gro @@RESTART@@ || exit 1
  # An unticked "Neutralise" is a decision; the MD tasks' grompp reads the
  # marker and lets the net-charge warning through instead of stopping.
  [ "$NEUT" = 0 ] && echo "; ECCE-NETCHARGE-INTENDED" >> topol.top
  cp topol.top @@SYS@@.gmxtop || exit 1

  # The summary the Organizer and the Viewer show.  The numbers are gmx's
  # own: the structure and topology it wrote, and what pdb2gmx, editconf
  # and grompp said; a charge grompp does not mention is zero.
  atoms=`sed -n 2p @@RESTART@@ | tr -d ' \r'`
  resid=`sed -n 's/^Now there are \([0-9]*\) residues.*/\1/p' prep.pdb2gmx | tail -1`
  [ -n "$resid" ] || resid=`sed -n 's/^.* and \([0-9]*\) residues with.*/\1/p' prep.pdb2gmx | tail -1`
  molcount() { awk -v m="$1" '/\[ *molecules *\]/{f=1;next} f && $1==m {n+=$2} END{print n+0}' topol.top; }
  waters=`molcount SOL`
  npos=`molcount "$PNAME"`
  nneg=`molcount "$NNAME"`
  chargeOf() { q=`sed -n 's/.*System has non-zero total charge: *\([-0-9.eE+]*\).*/\1/p' "$1" | head -1`; echo "${q:-0}"; }
  q0=`chargeOf prep.grompp`
  if "$gmx" grompp -f ions.mdp -c @@RESTART@@ -p topol.top -o after.tpr -maxwarn $maxwarn > prep.after 2>&1 < /dev/null; then
    q1=`chargeOf prep.after`
  else
    q1="?"
  fi
  # The structure the Viewer shows: in a dodecahedron or octahedron box the
  # molecules are wrapped into that shape (solvate leaves a brick); the
  # restart file the MD tasks use is not touched.
  view=@@RESTART@@
  case "$BOX" in
    dodecahedron|octahedron)
      if [ -s after.tpr ] && echo System | "$gmx" trjconv -s after.tpr -f @@RESTART@@ \
           -o view.gro -pbc mol -ur compact > prep.view 2>&1; then
        view=view.gro
      fi;;
  esac
  prepRun "$gmx" editconf -f "$view" -o chemsys.pdb || exit 1
  boxv=`sed -n 's/^new box vectors : *\([0-9.]*\) *\([0-9.]*\) *\([0-9.]*\).*/\1 \2 \3/p' prep.editconf | tail -1`
  boxa=`sed -n 's/^new box angles  : *\([0-9.]*\) *\([0-9.]*\) *\([0-9.]*\).*/\1 \2 \3/p' prep.editconf | tail -1`
  set -- $boxv; ba=$1; bb=$2; bc=$3
  set -- $boxa; aa=$1; ab=$2; ag=$3
  {
    echo "ECCE-PREPARE system atoms=$atoms residues=$resid waters=$waters pos=$npos neg=$nneg posname=$PNAME negname=$NNAME"
    echo "ECCE-PREPARE box charge0=$q0 charge1=$q1 box=$BOX a=$ba b=$bb c=$bc alpha=$aa beta=$ab gamma=$ag"
    echo "ECCE-PREPARE done"
  } | tee -a @@LOG@@ >> @@OUT@@
)
prepStatus=$?
( exit $prepStatus )
PREPEOF
  require "$FindBin::RealBin/parsers/GmxIons.pm";
  my $ionawk = "cat > ecce_ions.awk << 'ECCE_AWK_END'\n" . GmxIons::awkProgram() . "ECCE_AWK_END\n";
  $t =~ s/\@\@IONAWK\@\@\n/$ionawk/;
  $t =~ s/\@\@CC\@\@/$::CC/g;
  $t =~ s/\@\@IN\@\@/$::inFile/g;
  $t =~ s/\@\@OUT\@\@/$::outFile/g;
  $t =~ s/\@\@LOG\@\@/$::logfile/g;
  $t =~ s/\@\@SYS\@\@/$::mdSystemName/g;
  $t =~ s/\@\@RESTART\@\@/$restart/g;
  return $t;
}

###########################################################################
# GROMACS, run as a task of a GROMACS MD study (docs/GROMACS.md).
#
# GROMACS is not one binary reading one deck: grompp turns the .mdp (written
# by md.gmxtask), the topology and the starting structure into a binary .tpr,
# and mdrun runs the .tpr.  Both steps run here, on the machine that runs
# the job, because that is where gmx is known to exist; gromacs.launchpp
# has already tried grompp on the launching machine when it could, so
# a mistake in the inputs normally never gets this far.
#
# Launch stages the inputs under fixed names: gromacs.mdp (the declared
# input), topol.top, conf.gro, and any .itp/.ndx files the topology
# includes (one in a folder is staged as <folder>__SLASH__<file>).
# The final structure is written under the name the MD task
# code looks it up by (<system>_<calc>.gro, MdTask::getRestartName) and as
# chemsys.pdb (the output fragment name, which is VDoc's constant) for the
# Builder.
#
# If grompp fails its output is copied into the declared output file, so
# the reason is in the output the user opens, not only in the job log.
#
# The processor count goes on mdrun's command line, not into the .mdp:
# -ntmpi 1 -ntomp N for gmx, whose thread-MPI would otherwise try a domain
# decomposition a small box cannot have.  A program called gmx_mpi is an
# MPI build and is started with mpirun instead.
sub gromacs()
{
  use strict vars;
  my ($retval,$gmx,$cmd,$restart,$run,$mpi,$log);
  $retval = "";
  $gmx = $::config{$::lccode};
  if ($gmx eq "") { die "Path for GROMACS not found"; }
  $cmd = &userCmd("gromacscommand");

  $retval .= &pathVar("gmx", "$gmx", "ECCE_GROMACS");
  $retval .= "echo \"Using GROMACS path: \$gmx\" >> $::logfile\n";

  if ($cmd ne "") {
    $retval .= "$cmd\n";
  } elsif ($::inFile =~ /\.gmxprep$/) {
    $retval .= &gromacsPrepare();
  } else {
    $restart = $::mdSystemName . "_" . $::mdCalcName . ".gro";
    $mpi = ($gmx =~ /gmx_mpi[^\/]*$/) ? 1 : 0;

    #  Include files that live in a folder (min.ff/forcefield.itp) are staged
    #  under flat names with the separator spelled out; put the folders back
    #  where the topology's #include lines expect them.
    $retval .= "\n$::CC - Recreate the include sub-folders of the topology.\n";
    $retval .= "for f in *__SLASH__*; do\n";
    $retval .= "  [ -f \"\$f\" ] || continue\n";
    $retval .= "  d=`echo \"\$f\" | sed 's#__SLASH__#/#g;s#\\.gmxff\$##'`\n";
    $retval .= "  mkdir -p \"`dirname \"\$d\"`\" && mv \"\$f\" \"\$d\"\n";
    $retval .= "done\n";

    #  What follows is one if/else so that the status the script goes on
    #  to read as "the code's exit status" is grompp's when it failed and
    #  mdrun's when it ran, not that of the editconf after it.
    $retval .= "\n$::CC - grompp builds the .tpr; its complaints, which are\n";
    $retval .= "$::CC - mostly about the topology, go where the user will look.\n";
    #  -r: position restraints are held to the starting structure; grompp
    #  refuses a restrained topology without it and ignores it otherwise.
    #  grompp runs once with a -maxwarn no real run reaches; the warnings are
    #  sorted by the table in parsers/GromppWarn.pm and the harmless ones
    #  counted.  With any other warning grompp is run again with that count,
    #  so that it stops with its own message.
    require "$FindBin::RealBin/parsers/GromppWarn.pm";
    $retval .= "cat > ecce_gromppwarn.awk << 'ECCE_AWK_END'\n" . GromppWarn::awkProgram() . "ECCE_AWK_END\n";
    #  An index file the user attached is used as it is; otherwise the one
    #  gromacs.launchpp wrote from the groups in the .mdp (gromacs.mkndx),
    #  which Launch shipped with the other inputs.
    $retval .= "ndx=\n";
    $retval .= "for f in *.ndx; do\n";
    $retval .= "  [ -f \"\$f\" ] && [ \"\$f\" != ecce_groups.ndx ] && { ndx=\$f; break; }\n";
    $retval .= "done\n";
    $retval .= "[ -z \"\$ndx\" ] && [ -f ecce_groups.ndx ] && ndx=ecce_groups.ndx\n";
    #  -pp: the topology with every #include and #ifdef resolved, which
    #  mdanalysis reads after the run (it has no GROMACS library search).
    $retval .= "grompp_args=\"-f $::inFile -c conf.gro -r conf.gro -p topol.top \${ndx:+-n \$ndx} -o topol.tpr -pp ecce_pp.top\"\n";
    #  A run made from a ready .tpr (run.gmxtpr) has nothing to grompp.
    $retval .= "if [ -f run.gmxtpr ]; then\n";
    $retval .= "  cp run.gmxtpr topol.tpr\n";
    $retval .= "  grompp_rc=\$?\n";
    $retval .= "else\n";
    $retval .= "marked=0\ngrep -q ECCE-NETCHARGE-INTENDED topol.top && marked=1\n";
    $retval .= "\"\$gmx\" grompp \$grompp_args -maxwarn 999 > grompp.out 2>&1\n";
    $retval .= "grompp_rc=\$?\n";
    $retval .= "if [ \$grompp_rc -eq 0 ]; then\n";
    $retval .= "  awk -v marked=\$marked -f ecce_gromppwarn.awk grompp.out > grompp.warn\n";
    $retval .= "  grep -E '^(harmless|stopping):' grompp.warn >> $::logfile\n";
    $retval .= "  if [ \"`sed -n 's/^stopping //p' grompp.warn`\" != 0 ]; then\n";
    $retval .= "    rm -f topol.tpr\n";
    $retval .= "    \"\$gmx\" grompp \$grompp_args -maxwarn `sed -n 's/^harmless //p' grompp.warn` > grompp.out 2>&1\n";
    $retval .= "    grompp_rc=\$?\n";
    $retval .= "  fi\n";
    $retval .= "fi\n";
    $retval .= "fi\n";
    $retval .= "if [ \$grompp_rc -ne 0 ]; then\n";
    $retval .= "  cat grompp.out >> $::logfile\n";
    $retval .= "  cp grompp.out $::outFile\n";
    $retval .= "  echo \"grompp failed; see $::outFile\" >> $::logfile\n";
    $retval .= "  false\n";
    $retval .= "else\n";

    #  mdrun insists on a .log name for its log (given another extension
    #  it adds .log), so it writes <base>.log and the declared output name
    #  is a symlink to it for the length of the run, so that the monitor
    #  can follow it live; afterwards the symlink is replaced by a copy,
    #  because a symlink does not survive being uploaded.
    $log = $::outFile;
    $log =~ s/\.[^.]*$//;
    $log .= ".log";
    #  A rerun reuses the directory: the last run's log and frames must go
    #  before the symlink is made, or the monitor opens the old log and keeps
    #  reading it after mdrun moves it aside.
    $retval .= "  rm -f $::outFile $log ecce-parse-traj.txt ecce_traj.pdb ecce-parse-pull.txt ecce-parse-md.txt\n";
    $retval .= "  ln -s $log $::outFile\n";
    #  A minimiser prints Epot and Fmax per step only with -v; the monitor
    #  plots them (gromacs.desc).  Dynamics gets no -v: it would only add
    #  a line per step to the job's output.
    $retval .= "  verbose=\n";
    $retval .= "  grep -qiE '^[[:space:]]*integrator[[:space:]]*=[[:space:]]*(steep|cg|l-bfgs)' $::inFile && verbose=-v\n";
    $retval .= "  [ -n \"\$verbose\" ] && echo \"ECCE-EMTOL `sed -n 's/^[[:space:]]*emtol[[:space:]]*=[[:space:]]*\\([^[:space:];]*\\).*/\\1/p' $::inFile | tail -1`\" >> $::logfile\n";
    #  The log has no density (the box is in the run averages only), so with
    #  pressure coupling a helper reads it from a copy of the energy file
    #  every 20 s and echoes the new points to the job output, where the
    #  monitor reads them; it ends with the script, however that ends.
    #  The count lives in a file: the 20 s loop is a subshell, and a shell
    #  variable it updates is not seen by the final call in the main shell,
    #  which would echo every point a second time.
    $retval .= "  echo 0 > dens_n.txt\n";
    $retval .= "  ecceDensity() {\n";
    $retval .= "    [ -s ener.edr ] && cp ener.edr dens_tmp.edr && echo Density | \"\$gmx\" energy -f dens_tmp.edr -o dens_tmp.xvg > /dev/null 2>&1 || return 0\n";
    $retval .= "    grep -v '^[#@]' dens_tmp.xvg | awk -v n=\`cat dens_n.txt\` 'NR>n{print \"ECCE-DENSITY\", \$1, \$2}' >> $::logfile\n";
    $retval .= "    grep -vc '^[#@]' dens_tmp.xvg > dens_n.txt\n";
    $retval .= "  }\n";
    $retval .= "  densPid=\n";
    $retval .= "  if grep -qiE '^[[:space:]]*pcoupl[[:space:]]*=[[:space:]]*(berendsen|c-rescale|parrinello-rahman|mttk)' $::inFile; then\n";
    $retval .= "    me=\$\$\n";
    $retval .= "    ( while kill -0 \$me 2>/dev/null; do sleep 20; ecceDensity; done ) &\n";
    $retval .= "    densPid=\$!\n";
    $retval .= "  fi\n";
    #  The frames go to ecce-parse-traj.txt, which gromacs.desc parses as a File=
    #  of its own, so they are not part of the log.  The function also runs
    #  every 30 s while mdrun writes traj.xtc, on a copy and moved into place
    #  whole, so the Geometry Trace can be played on the frames so far.  Whole
    #  molecules (-pbc mol) so the chain does not tear at the box edge; at
    #  most 100 frames are kept (every k-th plus the last).  Each frame keeps
    #  its box (CRYST1, Angstrom and degrees), so the cell follows the
    #  pressure coupling when the trace plays.
    $retval .= "  ecceTraj() {\n";
    $retval .= "    [ -s traj.xtc ] && [ -s topol.tpr ] || return 1\n";
    $retval .= "    cp traj.xtc ecce_traj_new.xtc && echo 0 | \"\$gmx\" trjconv -s topol.tpr -f ecce_traj_new.xtc -pbc mol -ur compact -o ecce_traj_new.pdb || { rm -f ecce_traj_new.xtc ecce_traj_new.pdb; return 1; }\n";
    $retval .= "    nfr=`grep -c '^ENDMDL' ecce_traj_new.pdb`\n";
    $retval .= "    awk -v nfr=\"\$nfr\" 'BEGIN{n=0; k=int((nfr+99)/100); if(k<1)k=1} /^(ATOM|HETATM)/{ if(n==0){f++} n++; e=substr(\$0,77,2); gsub(/ /,\"\",e); if(e==\"\"){e=substr(\$0,13,2); gsub(/[^A-Za-z]/,\"\",e); e=substr(e,1,1)} buf=buf sprintf(\"%s %.3f %.3f %.3f\\n\",e,substr(\$0,31,8)+0,substr(\$0,39,8)+0,substr(\$0,47,8)+0)} /^CRYST1/{box=sprintf(\"ECCE-TRAJ box %.3f %.3f %.3f %.2f %.2f %.2f\\n\",substr(\$0,7,9)+0,substr(\$0,16,9)+0,substr(\$0,25,9)+0,substr(\$0,34,7)+0,substr(\$0,41,7)+0,substr(\$0,48,7)+0)} /^ENDMDL/{ if((f-1)%k==0||f==nfr) printf \"ECCE-TRAJ frame %d atoms %d\\n%s%sECCE-TRAJ end\\n\",f,n,box,buf; n=0; buf=\"\"; box=\"\"}' ecce_traj_new.pdb > ecce-parse-traj.new\n";
    $retval .= "    mv ecce-parse-traj.new ecce-parse-traj.txt && mv ecce_traj_new.pdb ecce_traj.pdb\n";
    $retval .= "    rm -f ecce_traj_new.xtc ecce_traj_new.pdb\n";
    $retval .= "  }\n";
    $retval .= "  trajPid=\n";
    $retval .= "  me=\$\$\n";
    $retval .= "  ( while kill -0 \$me 2>/dev/null; do sleep 30; ecceTraj > /dev/null 2>&1; done ) &\n";
    $retval .= "  trajPid=\$!\n";
    $run = "mdrun \$verbose -s topol.tpr -g $log -c $restart -e ener.edr -x traj.xtc";
    #  mdrun refuses to start when OMP_NUM_THREADS differs from -ntomp, and
    #  cluster environments often preset it (Kebnekaise sets 1).
    if ($mpi) {
      $retval .= "  OMP_NUM_THREADS=1; export OMP_NUM_THREADS\n";
      $retval .= "  mpirun -np $::totalprocs \"\$gmx\" $run -ntomp 1 >> $::logfile 2>&1\n";
    } else {
      $retval .= "  OMP_NUM_THREADS=$::totalprocs; export OMP_NUM_THREADS\n";
      $retval .= "  \"\$gmx\" $run -ntmpi 1 -ntomp $::totalprocs >> $::logfile 2>&1\n";
    }
    $retval .= "  mdrunStatus=\$?\n";
    $retval .= "  kill \$trajPid 2>/dev/null; wait \$trajPid 2>/dev/null\n";
    $retval .= "  [ -n \"\$densPid\" ] && { kill \$densPid 2>/dev/null; wait \$densPid 2>/dev/null; ecceDensity; }\n";
    $retval .= "  rm -f $::outFile\n";
    $retval .= "  cp $log $::outFile\n";
    #  Final frames, from the whole trajectory (ecceTraj is defined above).
    $retval .= "  ecceTraj >> $::logfile 2>&1\n";
    $retval .= &gromacsMdAnalysis();
    #  A pulling run: coordinate and force joined, for gromacs.pull.
    $retval .= "  if [ -s pullx.xvg ] && [ -s pullf.xvg ]; then\n";
    $retval .= "    grep -v '^[#@]' pullx.xvg | awk '{print \$1, \$2}' > ecce_pullx.tmp\n";
    $retval .= "    grep -v '^[#@]' pullf.xvg | awk '{print \$2}' > ecce_pullf.tmp\n";
    $retval .= "    paste -d' ' ecce_pullx.tmp ecce_pullf.tmp | awk '{print \"ECCE-PULL \" \$0}' > ecce-parse-pull.txt\n";
    $retval .= "    rm -f ecce_pullx.tmp ecce_pullf.tmp\n";
    $retval .= "  fi\n";
    $retval .= "  $::CC - The final structure as PDB: what the Builder shows.\n";
    #  In a triclinic box mdrun leaves the brick; the Builder draws the compact
    #  cell, so show the molecules wrapped into it.  The restart file is kept.
    $retval .= "  view=$restart\n";
    $retval .= "  if [ \"`sed -n '\$p' $restart | wc -w`\" -ge 9 ] && [ -s topol.tpr ] && echo System | \"\$gmx\" trjconv -s topol.tpr -f $restart -o view.gro -pbc mol -ur compact >> $::logfile 2>&1; then\n";
    $retval .= "    view=view.gro\n";
    $retval .= "  fi\n";
    #  Without a final structure mdrun failed; an editconf error would only
    #  bury mdrun's own message in the output.
    $retval .= "  [ -s \"\$view\" ] && \"\$gmx\" editconf -f \"\$view\" -o chemsys.pdb >> $::logfile 2>&1\n";
    $retval .= "  ( exit \$mdrunStatus )\n";
    $retval .= "fi\n";
  }
  return $retval;
  nouse strict vars;
}

#  The Speed Distribution and Displacement panels read ecce-parse-md.txt
#  (gromacs.md), which ECCE's mdanalysis program writes from the topology,
#  the .xtc (displacements) and, when nstvout saved velocities, the .trr
#  (speeds).  A run without velocities gets the record "none", so that its
#  Speed panel says why it is empty.  The program is ECCE's own: on a host
#  without ECCE (ECCE_MDANALYSIS, then ecce-mdanalysis on PATH) the step
#  only logs a line.  Nothing here changes the job's exit status.
sub gromacsMdAnalysis()
{
  my $t = &pathVar("mda", "$::ecceHome/bin/mdanalysis", "ECCE_MDANALYSIS");
  $t .= <<'MDAEOF';
  ecceMdAnalysis() {
    [ -s traj.xtc ] || return 0
    grep -qiE '^[[:space:]]*integrator[[:space:]]*=[[:space:]]*(steep|cg|l-bfgs|nm|tpi|tpic)' @@IN@@ && return 0
    [ -x "$mda" ] || mda=`command -v ecce-mdanalysis 2>/dev/null`
    if [ -z "$mda" ] || [ ! -x "$mda" ]; then
      echo "MD analysis skipped: ECCE's mdanalysis is not installed on this host" >> @@LOG@@
      return 0
    fi
    top=topol.top
    [ -s ecce_pp.top ] && top=ecce_pp.top
    rm -f ecce_md_msd.txt ecce_md_speed.txt
    if ! "$mda" --top "$top" --mdp @@IN@@ --traj traj.xtc --out ecce_md_msd.txt > ecce_md.out 2>&1; then
      echo "MD analysis (displacement) failed: `tail -1 ecce_md.out`" >> @@LOG@@
      rm -f ecce_md_msd.txt
    fi
    nstv=`sed -n 's/^[[:space:]]*nstvout[[:space:]]*=[[:space:]]*\([0-9]*\).*/\1/p' @@IN@@ | tail -1`
    if [ "${nstv:-0}" -gt 0 ] 2>/dev/null && [ -s traj.trr ]; then
      if ! "$mda" --top "$top" --mdp @@IN@@ --vel traj.trr --out ecce_md_speed.txt >> ecce_md.out 2>&1; then
        echo "MD analysis (speeds) failed: `tail -1 ecce_md.out`" >> @@LOG@@
        rm -f ecce_md_speed.txt
      fi
    elif [ -s ecce_md_msd.txt ]; then
      echo "ECCE-MDSPEED none" > ecce_md_speed.txt
    fi
    if [ -s ecce_md_msd.txt ] || [ -s ecce_md_speed.txt ]; then
      cat ecce_md_msd.txt ecce_md_speed.txt > ecce-parse-md.txt 2>/dev/null
      echo "MD analysis: ecce-parse-md.txt written" >> @@LOG@@
    fi
    rm -f ecce_md_msd.txt ecce_md_speed.txt
    return 0
  }
  [ $mdrunStatus -eq 0 ] && ecceMdAnalysis
MDAEOF
  $t =~ s/\@\@IN\@\@/$::inFile/g;
  $t =~ s/\@\@LOG\@\@/$::logfile/g;
  return $t;
}

sub mopac()
{
  use strict vars;
  my ($retval,$mopac,$cmd,$base);
  $retval = "";
  $mopac = $::config{$::lccode};
  if ($mopac eq "") { die "Path for MOPAC not found"; }
  $cmd = &userCmd("mopaccommand");

  $retval .= &pathVar("mopac", "$mopac", "ECCE_MOPAC");
  $retval .= "echo \"Using MOPAC path: \$mopac\" >> $::logfile\n";

  if ($cmd ne "") {
    $retval .= "$cmd\n";
  } else {
    $base = $::inFile;
    $base =~ s/\.[^.]*$//;
    $retval .= "\n$::CC - MOPAC writes $base.out itself; expose it under the\n";
    $retval .= "$::CC - declared output name so live monitoring can follow it.\n";
    $retval .= "if [ \"$base.out\" != \"$::outFile\" ]; then\n";
    $retval .= "  rm -f $::outFile\n";
    $retval .= "  ln -s $base.out $::outFile 2>/dev/null || :\n";
    $retval .= "fi\n";
    $retval .= "\"\$mopac\" $::inFile >> $::logfile 2>&1\n";
    $retval .= "\n$::CC - Now the run is finished, replace that symlink with a\n";
    $retval .= "$::CC - real copy. The symlink is only needed DURING the run,\n";
    $retval .= "$::CC - so live monitoring has the declared name to follow;\n";
    $retval .= "$::CC - afterwards ECCE uploads the declared output file to the\n";
    $retval .= "$::CC - data server, and a symlink does not survive that -- the\n";
    $retval .= "$::CC - job's Outputs/ collection came back with only\n";
    $retval .= "$::CC - eccejobstorelog in it while every regular file (the\n";
    $retval .= "$::CC - input) and all 12 parsed properties uploaded fine.\n";
    $retval .= "if [ \"$base.out\" != \"$::outFile\" ] && [ -e $base.out ]; then\n";
    $retval .= "  rm -f $::outFile\n";
    $retval .= "  cp $base.out $::outFile\n";
    $retval .= "fi\n";
  }
  return $retval;
  nouse strict vars;
}

###########################################################################
# xtb.  The sub name is lc(applicationType) of xtb_es; the CONFIG key is
# "xtb" for the path of the xtb binary.
#
# The input file (xtb.xtbin, written by ai.xtb) is line 1 = the options for
# xtb, the rest an xyz file; xtb takes the geometry as a file argument, so
# the file is split here.  xtb prints no coordinates, so after the run the
# trajectory (xtbopt.log for an optimization, else the input geometry) is
# appended to the output between ECCE-XTB-FRAME markers for xtb.desc.  The
# script's status is xtb's own, kept across the appending.
###########################################################################
sub xtb()
{
  use strict vars;
  my ($retval,$xtb,$cmd);
  $retval = "";
  $xtb = $::config{$::lccode};
  if ($xtb eq "") { die "Path for xtb not found"; }
  $cmd = &userCmd("xtbcommand");

  $retval .= &pathVar("xtb", "$xtb", "ECCE_XTB");
  $retval .= "echo \"Using xtb path: \$xtb\" >> $::logfile\n";

  $retval .= "\n$::CC - Split the deck: options on line 1, xyz geometry below.\n";
  $retval .= "xtbopts=`sed -n '1s/^[[:space:]]*xtb[[:space:]]*//p' $::inFile`\n";
  # An MD deck has an xtb control block ($md ... $end) below line 1.
  $retval .= "rm -f xtb.md xtb.xyz\n";
  $retval .= "awk 'NR==1 {next} inmd {print > \"xtb.md\"; if (/^[\$]end/) inmd=0; next}\n";
  $retval .= "  NR==2 && /^[\$]md/ {inmd=1; print > \"xtb.md\"; next} {print > \"xtb.xyz\"}' $::inFile\n";
  $retval .= "OMP_NUM_THREADS=$::totalprocs,1; export OMP_NUM_THREADS\n";
  $retval .= "MKL_NUM_THREADS=$::totalprocs; export MKL_NUM_THREADS\n";
  $retval .= "OMP_STACKSIZE=\${OMP_STACKSIZE:-1G}; export OMP_STACKSIZE\n";
  $retval .= "ulimit -s unlimited 2>/dev/null || :\n";
  # Docking (aISS): the deck is blocks, receptor and ligand go to files of their
  # own, and the poses (receptor atoms then ligand atoms) are put back in the
  # calculation's atom order from the $order block.  Everything else is below.
  $retval .= "case \" \$xtbopts\" in *\" dock \"*) xtbDock=1 ;; *) xtbDock= ;; esac\n";
  $retval .= "if [ -n \"\$xtbDock\" ]; then\n";
  $retval .= "  xtbopts=\${xtbopts#dock}\n";
  $retval .= "  rm -f dock.order receptor.xyz ligand.xyz best_after_gen.xyz optimized_structures.xyz final_structures.xyz final_opt.xyz dock.eint\n";
  $retval .= "  awk 'NR==1 {next} /^[\$]order/ {o=1; next} /^[\$]receptor/ {f=\"receptor.xyz\"; next}\n";
  $retval .= "    /^[\$]ligand/ {f=\"ligand.xyz\"; next} /^[\$]end/ {o=0; f=\"\"; next}\n";
  $retval .= "    o {print > \"dock.order\"; next} f {print > f}' $::inFile\n";
  $retval .= "  \"\$xtb\" dock receptor.xyz ligand.xyz \$xtbopts > $::outFile 2>&1\n";
  $retval .= "  xtbStatus=\$?\n";
  # final_structures.xyz holds the poses in ranked order, with the total energy
  # (Hartree) as the comment line; the interaction energies (kcal/mol) are only
  # in xtb's stdout table, one row per pose in the same order.  Older xtb wrote
  # optimized_structures.xyz or only best_after_gen.xyz.
  $retval .= "  dockPoses=final_structures.xyz\n";
  $retval .= "  if [ ! -s \$dockPoses ]; then dockPoses=optimized_structures.xyz; fi\n";
  $retval .= "  if [ ! -s \$dockPoses ]; then dockPoses=best_after_gen.xyz; fi\n";
  $retval .= "  awk '/E_int [(]kcal/ {t=1; next} t && \$1 ~ /^[0-9]+\$/ && NF>=2 {print \$2}' $::outFile > dock.eint\n";
  $retval .= "  if [ -s \$dockPoses ] && [ -s dock.order ]; then\n";
  $retval .= "    awk 'FILENAME==\"dock.order\" {for (i=1;i<=NF;i++) ord[++m]=\$i; next}\n";
  $retval .= "      FILENAME==\"dock.eint\" {ei[++q]=\$1; next}\n";
  $retval .= "      left==0 && NF==0 {next}\n";
  $retval .= "      left==0 {n=\$1+0; left=n+2; f++; k=0; delete a; next}\n";
  $retval .= "      left==n+2 {e=\"\"; if (match(\$0, /-?[0-9]+[.][0-9]+/)) e=substr(\$0, RSTART, RLENGTH)\n";
  $retval .= "        print \"ECCE-XTB-FRAME \" f \" \" n; if (f in ei) print \"score: \" ei[f] \" energy: \" e; left--; next}\n";
  $retval .= "      {a[ord[++k]]=\$0; left--; if (left==1) {left=0; for (i=1;i<=n;i++) print a[i]; print \"ECCE-XTB-ENDFRAME\"}}' dock.order dock.eint \$dockPoses >> $::outFile\n";
  $retval .= "  fi\n";
  $retval .= "else\n";
  # GFN-FF has no orbitals, so it gets no --molden.
  $retval .= "rm -f molden.input charges vibspectrum g98.out xtbopt.log xtb.trj\n";
  # "Conformer search (simple)": ai.xtb leaves --ecce-confsearch <settings> on
  # line 1; it is not an xtb option, so it goes to ecce-confsearch instead.
  $retval .= "confopts=`echo \"\$xtbopts\" | sed -n 's/.*--ecce-confsearch \\([^ ]*\\).*/\\1/p'`\n";
  $retval .= "xtbopts=`echo \"\$xtbopts\" | sed 's/--ecce-confsearch [^ ]*//'`\n";
  $retval .= "case \" \$xtbopts \" in *\" --gfnff \"*) ;; *) [ -n \"\$confopts\" ] || xtbopts=\"\$xtbopts --molden\" ;; esac\n";

  if ($cmd ne "") {
    $retval .= "$cmd\n";
  } else {
    $retval .= "if [ -n \"\$confopts\" ]; then\n";
    # The runner is written from here, so a cluster needs no ECCE installation.
    my $runner = "$::ecceHome/scripts/ecce-confsearch";
    open(my $fh, "<", $runner) || die "Cannot read $runner: $!";
    my $source = do { local $/; <$fh> };
    close($fh);
    $source .= "\n" if ($source !~ /\n$/);
    $retval .= "cat > ecce-confsearch.py <<'ECCE_CONFSEARCH_EOF'\n$source" . "ECCE_CONFSEARCH_EOF\n";
    $retval .= "  rm -rf confsearch_*\n";
    $retval .= "  csamples=; cseed=; cewin=; crmsd=\n";
    $retval .= "  eval `echo \"\$confopts\" | sed 's/,/ /g; s/\\([a-z]*\\)=\\([0-9.]*\\)/c\\1=\\2;/g'`\n";
    $retval .= "  python3 ecce-confsearch.py xtb.xyz --xtb \"\$xtb\" --opts \"\$xtbopts\" --samples \$csamples --seed \$cseed --ewin \$cewin --rmsd \$crmsd --procs $::totalprocs > $::outFile 2>&1\n";
    $retval .= "else\n";
    $retval .= "\"\$xtb\" xtb.xyz \$xtbopts > $::outFile 2>&1\n";
    $retval .= "fi\n";
  }
  $retval .= "xtbStatus=\$?\n";
  $retval .= "\n$::CC - Append the geometries for the parser.\n";
  # An MD run's trajectory is xtb.trj; its frames are dump fs apart, the
  # first being the start geometry, so each gets its time (ps) in the comment.
  $retval .= "xtbDump=\n";
  $retval .= "if [ -s xtb.trj ]; then xtbTraj=xtb.trj; xtbDump=`sed -n 's/^[[:space:]]*dump=\\([0-9.]*\\).*/\\1/p' xtb.md`;\n";
  $retval .= "elif [ -n \"\$confopts\" ]; then xtbTraj=/dev/null;\n";
  $retval .= "elif [ -s xtbopt.log ]; then xtbTraj=xtbopt.log; else xtbTraj=xtb.xyz; fi\n";
  $retval .= "awk -v dump=\"\$xtbDump\" 'BEGIN{left=0;f=0} left==0 && NF==0 {next}\n";
  $retval .= "  left==0 {n=\$1; left=n+1; f++; print \"ECCE-XTB-FRAME \" f \" \" n; next}\n";
  $retval .= "  {if (dump != \"\" && left==n+1) printf \"time: %.6f \", (f-1)*dump/1000; print; left--; if (left==0) print \"ECCE-XTB-ENDFRAME\"}' \$xtbTraj >> $::outFile\n";
  $retval .= "if [ -s molden.input ]; then\n";
  $retval .= "  echo ECCE-XTB-MOLDEN >> $::outFile\n";
  $retval .= "  cat molden.input >> $::outFile\n";
  $retval .= "  echo ECCE-XTB-ENDMOLDEN >> $::outFile\n";
  $retval .= "fi\n";
  # Atomic charges, and for a frequency run the spectrum and normal modes.
  $retval .= "for f in charges:CHARGES vibspectrum:VIBSPECTRUM g98.out:G98; do\n";
  $retval .= "  if [ -s \${f%%:*} ]; then\n";
  $retval .= "    echo ECCE-XTB-\${f##*:} >> $::outFile\n";
  $retval .= "    cat \${f%%:*} >> $::outFile\n";
  $retval .= "    echo ECCE-XTB-END\${f##*:} >> $::outFile\n";
  $retval .= "  fi\n";
  $retval .= "done\n";
  $retval .= "fi\n";
  $retval .= "(exit \$xtbStatus)\n";
  return $retval;
  nouse strict vars;
}

###########################################################################
# CREST.  The CONFIG key "crest" is the program; it runs xtb itself, so the
# xtb path comes from the same machine's "xtb" key (CREST --xnam).
#
# Like xtb, the input file (crest.crestin, from ai.crest) is line 1 = the
# options, the rest an xyz file, split here.  CREST's ensemble is a file
# (crest_conformers.xyz), not output, so after the run its frames are
# appended to the output between ECCE-CREST-FRAME markers with each frame's
# energy relative to the lowest (kcal/mol) in the comment line, followed by
# crest_best.xyz, for crest.desc.  The status is CREST's own.
###########################################################################
sub crest()
{
  use strict vars;
  my ($retval,$crest,$xtb,$cmd);
  $retval = "";
  $crest = $::config{$::lccode};
  if ($crest eq "") { die "Path for crest not found"; }
  $xtb = $::config{"xtb"};
  if ($xtb eq "") { die "CREST needs the xTB program: register xTB on this machine too"; }
  $cmd = &userCmd("crestcommand");

  $retval .= &pathVar("crest", "$crest", "ECCE_CREST");
  $retval .= &pathVar("xtb", "$xtb", "ECCE_XTB");
  $retval .= "echo \"Using crest path: \$crest, xtb path: \$xtb\" >> $::logfile\n";

  $retval .= "\n$::CC - Split the deck: options on line 1, xyz geometry below.\n";
  $retval .= "crestopts=`sed -n '1s/^[[:space:]]*crest[[:space:]]*//p' $::inFile`\n";
  # A solvation-shell deck has the solvent molecule ($solvent ... $end) below line 1.
  $retval .= "rm -f crest.xyz solvent.xyz\n";
  $retval .= "awk 'NR==1 {next} insolv {if (/^[\$]end/) {insolv=0} else {sx[++ns]=\$0}; next}\n";
  $retval .= "  NR==2 && /^[\$]solvent/ {insolv=1; next} {print > \"crest.xyz\"}\n";
  $retval .= "  END {if (ns) {print ns > \"solvent.xyz\"; print \"solvent\" > \"solvent.xyz\"; for (i=1;i<=ns;i++) print sx[i] > \"solvent.xyz\"}}' $::inFile\n";
  $retval .= "OMP_NUM_THREADS=$::totalprocs,1; export OMP_NUM_THREADS\n";
  $retval .= "MKL_NUM_THREADS=$::totalprocs; export MKL_NUM_THREADS\n";
  $retval .= "OMP_STACKSIZE=\${OMP_STACKSIZE:-1G}; export OMP_STACKSIZE\n";
  $retval .= "ulimit -s unlimited 2>/dev/null || :\n";
  $retval .= "rm -rf crest_conformers.xyz crest_best.xyz protonated.xyz tautomers.xyz cluster.xyz ecce_cluster.xyz final_ensemble.xyz ensemble grow\n";

  if ($cmd ne "") {
    $retval .= "$cmd\n";
  } else {
    $retval .= "\"\$crest\" crest.xyz \$crestopts --xnam \"\$xtb\" -T $::totalprocs > $::outFile 2>&1\n";
  }
  $retval .= "crestStatus=\$?\n";
  $retval .= "\n$::CC - Append the ensemble for the parser.\n";
  # Which file holds the result depends on the run type.  The QCG names are
  # CREST's own (checked on a real run).
  $retval .= "case \" \$crestopts \" in\n";
  $retval .= "  *\" --protonate \"*) crestEns=protonated.xyz ;;\n";
  $retval .= "  *\" --tautomerize \"*) crestEns=tautomers.xyz ;;\n";
  $retval .= "  *\" --qcg \"*) crestEns=\n";
  $retval .= "    for f in ensemble/final_ensemble.xyz final_ensemble.xyz cluster.xyz grow/cluster.xyz; do\n";
  $retval .= "      if [ -z \"\$crestEns\" ] && [ -s \$f ]; then crestEns=\$f; fi; done\n";
  # Without --ensemble the result is the grown cluster, whose comment line is
  # empty; its energy is the last row of grow/qcg_energy.dat (column 2, Eh).
  $retval .= "    case \"\$crestEns\" in *cluster.xyz)\n";
  $retval .= "      qe=`awk 'NF>=2 {e=\$2} END {print e}' grow/qcg_energy.dat 2>/dev/null`\n";
  $retval .= "      if [ -n \"\$qe\" ]; then\n";
  $retval .= "        awk -v e=\"\$qe\" 'NR==2 {print e; next} {print}' \"\$crestEns\" > ecce_cluster.xyz && crestEns=ecce_cluster.xyz\n";
  $retval .= "      fi ;; esac ;;\n";
  $retval .= "  *) crestEns=crest_conformers.xyz ;;\n";
  $retval .= "esac\n";
  $retval .= "if [ -n \"\$crestEns\" ] && [ -s \"\$crestEns\" ]; then\n";
  $retval .= "  awk 'NF==0 {next}\n";
  $retval .= "    left==0 {n=\$1; left=n+1; f++; nat[f]=n; e[f]=\$0; next}\n";
  $retval .= "    left==n+1 {en[f]=\$1; left--; next}\n";
  $retval .= "    {a[f]=a[f] \$0 \"\\n\"; left--}\n";
  $retval .= "    END {m=en[1]; for (i=2;i<=f;i++) if (en[i]<m) m=en[i];\n";
  $retval .= "      for (i=1;i<=f;i++) {print \"ECCE-CREST-FRAME \" i \" \" nat[i];\n";
  $retval .= "        printf \"energy: %s relative: %.4f\\n\", en[i], (en[i]-m)*627.5094740631;\n";
  $retval .= "        printf \"%s\", a[i]; print \"ECCE-CREST-ENDFRAME\"}}' \"\$crestEns\" >> $::outFile\n";
  $retval .= "fi\n";
  # The input molecule, for the parser's comparison of its bonding with the result's (#831).
  $retval .= "if [ -s crest.xyz ]; then\n";
  $retval .= "  echo ECCE-CREST-INPUT >> $::outFile\n";
  $retval .= "  cat crest.xyz >> $::outFile\n";
  $retval .= "  echo ECCE-CREST-ENDINPUT >> $::outFile\n";
  $retval .= "fi\n";
  $retval .= "if [ -s crest_best.xyz ]; then\n";
  $retval .= "  echo ECCE-CREST-BEST >> $::outFile\n";
  $retval .= "  cat crest_best.xyz >> $::outFile\n";
  $retval .= "  echo ECCE-CREST-ENDBEST >> $::outFile\n";
  $retval .= "fi\n";
  $retval .= "(exit \$crestStatus)\n";
  return $retval;
  nouse strict vars;
}

###########################################################################
# AutoDock Vina (#455).  The CONFIG key "vina" is the program.
#
# The input file (vina.vinain, from ai.vina) is Vina's configuration plus the
# structure as "#|" comment lines, because only the input file reaches the run
# directory.  ecce-pdbqt (the ECCE_PDBQT path, else the one of this ECCE
# installation) makes receptor.pdbqt and ligand.pdbqt from it; ligand.map
# says which atom of the structure each written ligand atom is.  Vina writes
# only the ligand, with nonpolar hydrogens merged, so each pose is put back
# into the whole system in the calculation's atom order: receptor atoms at
# their input coordinates, ligand atoms from the pose, and the merged
# hydrogens placed from the ligand's own geometry around the nearest atoms
# Vina kept.  The frames follow Vina's output for dock.poses.
###########################################################################
sub vina()
{
  use strict vars;
  my ($retval,$vina,$cmd);
  $retval = "";
  $vina = $::config{$::lccode};
  if ($vina eq "") { die "Path for vina not found"; }
  $cmd = &userCmd("vinacommand");

  $retval .= &pathVar("vina", "$vina", "ECCE_VINA");
  $retval .= &pathVar("pdbqt", "$::ecceHome/bin/ecce-pdbqt", "ECCE_PDBQT");
  $retval .= "echo \"Using vina path: \$vina, ecce-pdbqt path: \$pdbqt\" >> $::logfile\n";

  $retval .= "\n$::CC - The structure (auxiliary input vina.vinafrag; a deck made before it\n";
  $retval .= "$::CC - existed carries it between #| BEGIN-FRAG/END-FRAG) and the atom lists.\n";
  $retval .= "rm -f vina.frag vina.ecceprep receptor.pdbqt ligand.pdbqt ligand.map poses.pdbqt vina.prep.log\n";
  $retval .= "if [ -s vina.vinafrag ]; then cp vina.vinafrag vina.frag; else\n";
  $retval .= "awk '/^#\\| END-FRAG/ {f=0} f {sub(/^#\\| ?/, \"\"); print} /^#\\| BEGIN-FRAG/ {f=1}' $::inFile > vina.frag\n";
  $retval .= "fi\n";
  $retval .= "awk '/^#\\| (LIGAND_ATOMS|RECEPTOR_ATOMS|FLEXIBLE_AMIDES)=/ {sub(/^#\\| /, \"\"); print}' $::inFile > vina.ecceprep\n";
  $retval .= "LIGAND_ATOMS=`sed -n 's/^LIGAND_ATOMS=//p' vina.ecceprep`\n";
  $retval .= "RECEPTOR_ATOMS=`sed -n 's/^RECEPTOR_ATOMS=//p' vina.ecceprep`\n";
  $retval .= "FLEXIBLE_AMIDES=`sed -n 's/^FLEXIBLE_AMIDES=//p' vina.ecceprep`\n";
  $retval .= "flexopt=\n";
  $retval .= "if [ \"\$FLEXIBLE_AMIDES\" = 1 ]; then flexopt=--flexible-amides; fi\n";

  $retval .= "\n$::CC - PDBQT preparation.\n";
  $retval .= "vinaStatus=0\n";
  $retval .= "\"\$pdbqt\" --frag vina.frag --atoms \"\$RECEPTOR_ATOMS\" --as receptor -o receptor.pdbqt > vina.prep.log 2>&1 || vinaStatus=1\n";
  $retval .= "if [ \$vinaStatus = 0 ]; then\n";
  $retval .= "  \"\$pdbqt\" --frag vina.frag --atoms \"\$LIGAND_ATOMS\" --as ligand \$flexopt --map ligand.map -o ligand.pdbqt >> vina.prep.log 2>&1 || vinaStatus=1\n";
  $retval .= "fi\n";
  $retval .= "cat vina.prep.log > $::outFile\n";
  $retval .= "if [ \$vinaStatus != 0 ]; then\n";
  $retval .= "  echo \"ecce-pdbqt failed: the receptor or ligand could not be prepared\" >> $::outFile\n";
  $retval .= "else\n";

  # Vina 1.1 rejects an unknown config key: warn and fall back to its only
  # scoring function rather than fail the job.
  $retval .= "  if grep -q '^scoring' $::inFile && ! \"\$vina\" --help 2>&1 | grep -q -- '--scoring'; then\n";
  $retval .= "    echo \"ECCE warning: this Vina has no --scoring option (Vina 1.2 or later); scoring with vina\" >> $::outFile\n";
  $retval .= "    grep -v '^scoring' $::inFile > $::inFile.tmp && mv $::inFile.tmp $::inFile\n";
  $retval .= "  fi\n";
  if ($cmd ne "") {
    $retval .= "$cmd\n";
  } else {
    $retval .= "\"\$vina\" --config $::inFile --cpu $::totalprocs --out poses.pdbqt >> $::outFile 2>&1\n";
  }
  $retval .= "vinaStatus=\$?\n";
  $retval .= "fi\n";

  # Vina prints neither num_modes nor energy_range; the plain "key = value"
  # lines (not the #| structure) let vina.expt recover the run's settings.
  $retval .= "\n$::CC - Echo the run's settings for the importer.\n";
  $retval .= "echo ECCE-VINA-CONFIG >> $::outFile\n";
  $retval .= "grep -E '^[a-z_]+ *=' $::inFile >> $::outFile\n";
  $retval .= "echo ECCE-VINA-ENDCONFIG >> $::outFile\n";

  $retval .= "\n$::CC - Append the poses for the parser.\n";
  $retval .= "if [ \$vinaStatus = 0 ] && [ -s poses.pdbqt ] && [ -s ligand.map ]; then\n";
  $retval .= "cat > vina-frames.awk <<'ECCE_VINA_AWK_EOF'\n";
  $retval .= <<'AWKEOF';
# vina.ligatoms: the ligand atoms of the calculation, one per line
BEGIN { while ((getline l < ligfile) > 0) if (l + 0 > 0) islig[l + 0] = 1 }
FNR == 1 { f++ }
# 1: vina.frag, the whole system as the calculation has it
f == 1 {
  if (inatoms) { if (n < natoms) { n++; sym[n] = $1; x0[n] = $2; y0[n] = $3; z0[n] = $4 } }
  else if ($1 == "num_atoms:") natoms = $2
  else if ($1 == "atom_list:") inatoms = 1
  next
}
# 2: ligand.map, line k = atom of the frag that PDBQT atom k is (0: unknown)
f == 2 { m[++nm] = $1 + 0; mapped[$1 + 0] = 1; next }
# 3: poses.pdbqt, one MODEL per pose; atoms by their serial (= ligand.map line)
f == 3 {
  if ($0 ~ /^MODEL/) { delete px; delete py; delete pz; delete has; score = ""; next }
  if ($0 ~ /^REMARK VINA RESULT:/) { score = $4; next }
  if ($0 ~ /^(ATOM|HETATM)/) {
    k = m[$2 + 0]
    if (k > 0) { px[k] = $(NF - 6); py[k] = $(NF - 5); pz[k] = $(NF - 4); has[k] = 1 }
    next
  }
  if ($0 ~ /^ENDMDL/) { frame++; emit(); }
}
function emit(   i, h, nl, l) {
  print "ECCE-DOCK-FRAME " frame " " natoms
  print "score: " score
  for (i = 1; i <= natoms; i++) {
    if (islig[i] && has[i]) printf "%s %.6f %.6f %.6f\n", sym[i], px[i], py[i], pz[i]
    else if (islig[i]) { place(i); printf "%s %.6f %.6f %.6f\n", sym[i], qx, qy, qz }
    else printf "%s %.6f %.6f %.6f\n", sym[i], x0[i], y0[i], z0[i]
  }
  print "ECCE-DOCK-ENDFRAME"
}
# A hydrogen Vina merged: keep its position in the frame of its nearest kept
# atom P and the two kept atoms next to P, in the original structure and in the
# pose.  Without three non-collinear atoms it moves with P.
function place(h,   p, a, b, i, d, dp, da, db, ax, ay, az, bx, by, bz, c1, c2, c3, t) {
  p = 0; dp = 1e30
  for (i = 1; i <= natoms; i++) if (islig[i] && has[i]) {
    d = dist(i, h); if (d < dp) { dp = d; p = i }
  }
  if (!p) { qx = x0[h]; qy = y0[h]; qz = z0[h]; return }
  a = 0; da = 1e30
  for (i = 1; i <= natoms; i++) if (islig[i] && has[i] && i != p) {
    d = dist(i, p); if (d < da) { da = d; a = i }
  }
  if (!a) { qx = px[p] + x0[h] - x0[p]; qy = py[p] + y0[h] - y0[p]; qz = pz[p] + z0[h] - z0[p]; return }
  # frame from the original coordinates
  ax = x0[a] - x0[p]; ay = y0[a] - y0[p]; az = z0[a] - z0[p]
  t = sqrt(ax*ax + ay*ay + az*az); o1x = ax/t; o1y = ay/t; o1z = az/t
  b = 0; db = 1e30
  for (i = 1; i <= natoms; i++) if (islig[i] && has[i] && i != p && i != a) {
    bx = x0[i] - x0[p]; by = y0[i] - y0[p]; bz = z0[i] - z0[p]
    t = bx*o1x + by*o1y + bz*o1z
    bx -= t*o1x; by -= t*o1y; bz -= t*o1z
    d = sqrt(bx*bx + by*by + bz*bz)
    if (d > 0.3) { d = dist(i, p); if (d < db) { db = d; b = i } }
  }
  if (!b) { qx = px[p] + x0[h] - x0[p]; qy = py[p] + y0[h] - y0[p]; qz = pz[p] + z0[h] - z0[p]; return }
  frameOf(x0, y0, z0, p, a, b); c1 = (x0[h]-x0[p])*o1x + (y0[h]-y0[p])*o1y + (z0[h]-z0[p])*o1z
  c2 = (x0[h]-x0[p])*o2x + (y0[h]-y0[p])*o2y + (z0[h]-z0[p])*o2z
  c3 = (x0[h]-x0[p])*o3x + (y0[h]-y0[p])*o3y + (z0[h]-z0[p])*o3z
  frameOf(px, py, pz, p, a, b)
  qx = px[p] + c1*o1x + c2*o2x + c3*o3x
  qy = py[p] + c1*o1y + c2*o2y + c3*o3y
  qz = pz[p] + c1*o1z + c2*o2z + c3*o3z
}
# Orthonormal o1 (towards a), o2 (towards b, made orthogonal), o3 = o1 x o2.
function frameOf(X, Y, Z, p, a, b,   ax, ay, az, bx, by, bz, t) {
  ax = X[a] - X[p]; ay = Y[a] - Y[p]; az = Z[a] - Z[p]
  t = sqrt(ax*ax + ay*ay + az*az); o1x = ax/t; o1y = ay/t; o1z = az/t
  bx = X[b] - X[p]; by = Y[b] - Y[p]; bz = Z[b] - Z[p]
  t = bx*o1x + by*o1y + bz*o1z
  bx -= t*o1x; by -= t*o1y; bz -= t*o1z
  t = sqrt(bx*bx + by*by + bz*bz); o2x = bx/t; o2y = by/t; o2z = bz/t
  o3x = o1y*o2z - o1z*o2y; o3y = o1z*o2x - o1x*o2z; o3z = o1x*o2y - o1y*o2x
}
function dist(i, j) { return sqrt((x0[i]-x0[j])^2 + (y0[i]-y0[j])^2 + (z0[i]-z0[j])^2) }
AWKEOF
  $retval .= "ECCE_VINA_AWK_EOF\n";
  $retval .= "echo \"\$LIGAND_ATOMS\" | tr ',' '\\n' | awk -F- 'NF == 2 { for (i = \$1; i <= \$2; i++) print i; next } { print }' > vina.ligatoms\n";
  $retval .= "awk -v ligfile=vina.ligatoms -f vina-frames.awk vina.frag ligand.map poses.pdbqt >> $::outFile\n";
  $retval .= "fi\n";
  $retval .= "(exit \$vinaStatus)\n";
  return $retval;
  nouse strict vars;
}

###########################################################################
# ML potential (#728).  The CONFIG key "mlp" is the Python interpreter of the
# environment that has ASE and the potential (mace-torch).  The runner,
# scripts/ecce-mlp, is written into the run directory from here, so a cluster
# needs no ECCE installation; the deck is the input file itself.
###########################################################################
sub mlp()
{
  use strict vars;
  my ($retval,$python,$cmd,$runner);
  $retval = "";
  $python = $::config{$::lccode};
  if ($python eq "") { die "Path for the ML Potential Python not found"; }
  $cmd = &userCmd("mlpcommand");

  $runner = "$::ecceHome/scripts/ecce-mlp";
  open(my $fh, "<", $runner) || die "Cannot read $runner: $!";
  my $source = do { local $/; <$fh> };
  close($fh);
  $source .= "\n" if ($source !~ /\n$/);

  $retval .= &pathVar("mlp", "$python", "ECCE_MLP");
  $retval .= "echo \"Using python path: \$mlp\" >> $::logfile\n";
  $retval .= "\n$::CC - The runner, so a remote machine needs no ECCE installation.\n";
  $retval .= "cat > ecce-mlp.py <<'ECCE_MLP_RUNNER_EOF'\n$source" . "ECCE_MLP_RUNNER_EOF\n";
  $retval .= "OMP_NUM_THREADS=$::totalprocs; export OMP_NUM_THREADS\n";
  $retval .= "MKL_NUM_THREADS=$::totalprocs; export MKL_NUM_THREADS\n";
  $retval .= "rm -f ecce-mlp.extxyz\n";
  # ECCE's optimiser/dynamics driver, when this machine has it here; on a
  # cluster ecce-mlp-setup builds it into the environment instead.
  $retval .= "ECCE_MLP_DRIVER=$::ecceHome/bin/ecce-mlp-driver; export ECCE_MLP_DRIVER\n";
  if ($cmd ne "") {
    $retval .= "$cmd\n";
  } else {
    $retval .= "\"\$mlp\" ecce-mlp.py $::inFile > $::outFile 2>&1\n";
  }
  return $retval;
  nouse strict vars;
}

###########################################################################
# Quantum ESPRESSO (pw.x), phase 1 -- see docs/QE_ROADMAP.md.
#
# The sub name is not a free choice: the dispatcher above does
#   $fct = $lccode; $fct =~ s/-//g; eval "&$fct()"
# with $lccode = lc($applicationType), so this sub's name has to be
# exactly lc("QuantumESPRESSO") = "quantumespresso".  Both
# data/client/config/ResourceDescriptor.xml and ...Rxn.xml declare
# applicationType="QuantumESPRESSO" for qe_es, and $::config{$::lccode}
# (the machine-registration path key) is "quantumespresso" as a
# consequence, so the spelling is deliberately unhyphenated in all three
# places.  A hyphenated "Quantum-ESPRESSO" would reach this same sub (the
# dispatcher strips hyphens) but would look the binary path up under a
# DIFFERENT config key, which is exactly the kind of mismatch that fails
# only once a real machine is registered.
#
# Two notes on how pw.x is run:
#
#   * "-in <file>" (its own flag), not "< file" and not a bare argument.
#     pw.x writes its whole report to stdout, so the output redirect is
#     what produces the file QuantumESPRESSO.edml declares.  This is why
#     no symlink dance like MOPAC's is needed here.
#
#   * MPI: pw.x is a plain MPI program (unlike ORCA, which launches
#     mpirun itself from a %pal block in the input file), so wrapping it
#     in "mpirun -np N" is the correct and only way to parallelize it.
#     No "-nk" pool count is emitted: -nk must divide the process count
#     exactly or pw.x aborts at startup, and choosing it well needs the
#     k-point count, which is not known here.  Serial and plain-MPI both
#     verified against the real Quantum ESPRESSO 6.7 at /usr/bin/pw.x.
###########################################################################
sub quantumespresso()
{
  use strict vars;
  my ($retval,$pw,$cmd);
  $retval = "";
  $pw = $::config{$::lccode};
  if ($pw eq "") { die "Path for Quantum ESPRESSO not found"; }
  $cmd = &userCmd("quantumespressocommand");

  $retval .= &pathVar("pw", "$pw", "ECCE_PWSCF");
  $retval .= "echo \"Using Quantum ESPRESSO path: \$pw\" >> $::logfile\n";

  #  ai.qe writes the client's pseudopotential folder into pseudo_dir; on a
  #  cluster the same files live elsewhere, named by the code's
  #  ESPRESSO_PSEUDO setting, which then wins.
  $retval .= 'if [ -n "${ESPRESSO_PSEUDO:-}" ]; then' . "\n" .
    "  sed \"s|^[[:space:]]*pseudo_dir[[:space:]]*=.*|  pseudo_dir = '\$ESPRESSO_PSEUDO/'|\" " .
    "$::inFile > $::inFile.ecce && mv $::inFile.ecce $::inFile\n" .
    "  echo \"pseudo_dir set to \$ESPRESSO_PSEUDO\" >> $::logfile\n" .
    "fi\n";

  # Read the staged deck after launchpp has resolved its scratch directory.
  # Archive members have fixed names: never extract paths supplied by a tar.
  $retval .= "qeInput=" . &shWord($::inFile) . "\n";
  $retval .= q{
qePrefix=$(sed -n "s/^[[:space:]]*prefix[[:space:]]*=[[:space:]]*['\"]\([^'\"]*\)['\"].*/\1/p" "$qeInput" | head -n 1)
qeOutdir=$(sed -n "s/^[[:space:]]*outdir[[:space:]]*=[[:space:]]*['\"]\([^'\"]*\)['\"].*/\1/p" "$qeInput" | head -n 1)
qeSave="$qeOutdir/$qePrefix.save"
rm -f qe.qesave
if [ -f guess.qesavein ] && grep -qi "startingpot[[:space:]]*=[[:space:]]*['\"]file['\"]" "$qeInput"; then
  mkdir -p "$qeSave" || exit 1
  for qeMember in charge-density.dat data-file-schema.xml; do
    if ! tar -xOf guess.qesavein "$qeMember" > "$qeSave/$qeMember"; then
      echo "Cannot unpack Quantum ESPRESSO starting density" >&2
      exit 1
    fi
  done
  # PAW pseudopotentials restart from paw.txt (the becsum) as well.
  if tar -tf guess.qesavein 2>/dev/null | grep -qx "paw.txt"; then
    tar -xOf guess.qesavein paw.txt > "$qeSave/paw.txt" || exit 1
  fi
fi
};

  if ($cmd ne "") {
    $retval .= "$cmd\n";
  } elsif ($::totalprocs <= 1) {
    $retval .= "\"\$pw\" -in $::inFile > $::outFile 2>&1\n";
  } else {
    $retval .= "\n$::CC - pw.x is a plain MPI program; mpirun wraps it.\n";
    $retval .= "mpirun -np $::totalprocs \"\$pw\" -in $::inFile > $::outFile 2>&1 < /dev/null\n";
  }
  $retval .= q{
qeStatus=$?
if [ "$qeStatus" -eq 0 ] && [ -s "$qeSave/charge-density.dat" ] && [ -s "$qeSave/data-file-schema.xml" ]; then
  qeMembers="charge-density.dat data-file-schema.xml"
  [ -s "$qeSave/paw.txt" ] && qeMembers="$qeMembers paw.txt"
  tar -cf qe.qesave -C "$qeSave" $qeMembers || rm -f qe.qesave
fi
(exit "$qeStatus")
};
  return $retval;
  nouse strict vars;
}

###########################################################################
# CP2K.  The sub name is lc(applicationType) of cp2k_es; the CONFIG key is
# "cp2k" for the path of cp2k.psmp (MPI + OpenMP), cp2k.popt (MPI) or
# cp2k.ssmp / cp2k.sopt (one process, threads).
#
# cp2k writes its report to stdout and its restart, wavefunction and
# trajectory files (<project>-pos-1.xyz, ...) into the run directory.  An MPI
# build gets one rank per process and one OpenMP thread each unless the
# user's CONFIG or environment says otherwise; a threads-only build gets
# the process count as threads, since mpirun would start it N times.
###########################################################################
sub cp2k()
{
  use strict vars;
  my ($retval,$cp2k,$cmd);
  $retval = "";
  $cp2k = $::config{$::lccode};
  if ($cp2k eq "") { die "Path for CP2K not found"; }
  $cmd = &userCmd("cp2kcommand");

  # Threads need the OpenMP build; swap the MPI-only suffix.
  $cp2k =~ s/\.popt$/.psmp/ if $::threads > 1;
  $retval .= &pathVar("cp2k", "$cp2k", "ECCE_CP2K");
  $retval .= "echo \"Using CP2K path: \$cp2k\" >> $::logfile\n";

  if ($cmd ne "") {
    $retval .= "$cmd\n";
  } elsif ($::mpiRanks <= 1 && $::threads <= 1) {
    $retval .= "\"\$cp2k\" -i $::inFile > $::outFile 2>&1\n";
  } else {
    $retval .= "\n$::CC - a threads-only build (ssmp, sopt) runs once with\n";
    $retval .= "$::CC - $::totalprocs threads; an MPI build is wrapped in mpirun.\n";
    $retval .= "case \"\$cp2k\" in\n";
    $retval .= "  *.ssmp|*.sopt)\n";
    $retval .= "    OMP_NUM_THREADS=$::totalprocs; export OMP_NUM_THREADS\n";
    $retval .= "    \"\$cp2k\" -i $::inFile > $::outFile 2>&1 ;;\n";
    $retval .= "  *)\n";
    $retval .= "    OMP_NUM_THREADS=\${OMP_NUM_THREADS:-1}; export OMP_NUM_THREADS\n";
    $retval .= "    mpirun -np $::mpiRanks \"\$cp2k\" -i $::inFile > $::outFile 2>&1 < /dev/null ;;\n";
    $retval .= "esac\n";
  }
  return $retval;
  nouse strict vars;
}

sub gamessuk()
{
  use strict vars;
  my ($retval,$gamessuk,$cmd);
  $retval = "";
  $gamessuk = $::config{$::lccode};
  if ($gamessuk eq "") { die "Path for GAMESS-UK not found"; }
  $cmd = &userCmd("gamess-ukcommand");

  # We still need to check the environment to allow the user
  # to override the path like we did with the previous implementation
  $retval .= &pathVar("gamessuk", "$gamessuk", "ECCE_GAMESSUK");
  $retval .= "echo \"Using GAMESS-UK path: \$gamessuk\" >> $::logfile\n";
  if ($cmd ne "") {
    $retval .= "$cmd\n";
  } elsif ($::totalprocs <= 1) {
    $retval .= "\"\$gamessuk\" $::inFile > $::outFile 2>&1\n";
  }
  return $retval;
  nouse strict vars;
}

###########################################################################
# Description
#   GAMESS
###########################################################################
sub gamessus() 
{
  use strict vars;
  my ($retval,$gamess,$cmd);
  $retval = "";
  $gamess = $::config{$::lccode};
  if ($gamess eq "") { die "Path for GAMESS not found"; }
  $cmd = &userCmd("gamess-uscommand");

  # We still need to check the environment to allow the user
  # to override the path like we did with the previous implementation
  $retval .= &pathVar("gamess", "$gamess", "ECCE_GAMESS");
  $retval .= "echo \"Using gamess path: \$gamess\" >> $::logfile\n";
  if ($cmd ne "") {
    $retval .= "$cmd\n";
  } elsif ($::totalprocs <= 1) {
    $retval .= "\"\$gamess\" $::inFile > $::outFile 2>&1\n";
  }
  return $retval;
  nouse strict vars;
}

