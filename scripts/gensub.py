#!/usr/bin/env python3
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

"""Staged job script generator; production still uses scripts/gensub."""
import collections
import json
import math
import os
import re
import subprocess
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.realpath(__file__)), 'parsers'))
from xtb_parse import number as parsed_number, options
sys.path.insert(0, os.path.dirname(os.path.realpath(__file__)))
from ecce_cshtosh import snippet

WS = ' \t\r\n\f\v'
# Perl's byte strings change case only for ASCII letters.
LOWER = str.maketrans('ABCDEFGHIJKLMNOPQRSTUVWXYZ', 'abcdefghijklmnopqrstuvwxyz')
UPPER = str.maketrans('abcdefghijklmnopqrstuvwxyz', 'ABCDEFGHIJKLMNOPQRSTUVWXYZ')
# `module` and `ml` are shell functions defined for interactive/bash shells.
# Define them once before their first use under sh. Lmod's prefix comes from
# the environment, then its profile.d file (grepped, not sourced: it is bash).
MODULE_PROLOGUE = r"""# Make the module command available (job scripts are sh, not bash)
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
"""
NWCHEM_RC = r"""  nwsolv=
  for d in /usr/share/nwchem/solvents "$NWCHEM_TOP/src/data/solvents" \
      "$(dirname "$(dirname "$(command -v "$nwchem" 2>/dev/null)")")/share/nwchem/solvents"; do
    if [ -d "$d" ]; then nwsolv=$d; break; fi
  done
  if [ -n "$nwsolv" ]; then
    for s in spce meoh clfm thfs; do
      if [ -f "$nwsolv/$s.rst" ]; then echo "$s $nwsolv/$s.rst" >> nwchemrc; fi
    done
  fi
"""
IRC_PERL = r"""my ($in, $gbw, $xyz, $dst) = @ARGV;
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
"""


def read(path):
    # Latin-1 is a reversible byte view for the shared shell-snippet helper.
    with open(path.encode('latin-1'), 'rb') as stream:
        return stream.read().decode('latin-1')


def write(path, value):
    with open(path.encode('latin-1'), 'wb') as stream:
        stream.write(value.encode('latin-1'))


def number(value):
    match = re.match(r'^\s*([+-]?(?:inf(?:inity)?|nan))', value or '', re.I | re.ASCII)
    return float(match[1]) if match else parsed_number(value)


def pint(value):
    # Perl retains an NV when the truncated number cannot fit its signed IV.
    return int(value) if math.isfinite(value) and -(2**63) <= value < 2**63 else value


def pstr(value):
    if isinstance(value, float) and not math.isfinite(value):
        return 'NaN' if math.isnan(value) else ('Inf' if value > 0 else '-Inf')
    return format(value, '.15g') if isinstance(value, float) else str(value)


class Values(dict):
    def __missing__(self, key):
        return ''


def records(text):
    parts = text.split('\n')
    return [p+'\n' for p in parts[:-1]] + ([parts[-1]] if parts[-1] else [])


class Gensub:
    def __init__(self):
        self.v = Values()
        self.config = Values()
        self.history = collections.defaultdict(list)
        self.errors = []
        self.env = {k: os.fsencode(v).decode('latin-1') for k, v in os.environ.items()}
        self.v.update(CC='# ', ecceHome=self.env.get('ECCE_HOME', ''))

    def t(self, text, **values):
        values = dict(self.v, **values)
        return re.sub(r'@(\w+)@', lambda m: pstr(values.get(m[1], '')), text)

    def fail(self, text, line=None, paramline=None, rc=255):
        # Perl appends its source location only to diagnostics without LF.
        if not text.endswith('\n'):
            text += ' at %s line %d' % (os.fsencode(sys.argv[0]).decode('latin-1'), line)
            if paramline is not None:
                text += ', <PARAM> line %d' % paramline
            text += '.\n'
        if getattr(self, 'code_function', ''):
            text = 'Missing function '+self.code_function+' because '+text
        sys.stderr.buffer.write(text.encode('latin-1'))
        raise SystemExit(rc)

    def handleOptions(self, argv):
        #   Assign $opt_* to reasonable variable names  
        #   Take arguments either at the command line or from a param file.
        #   The latter is necessary to handle problems with shell cmd length
        #   overflow.
        # Default where not provided
        # The parameters can be sent in via a param file also.  They
        # override anything specified at the command line.
        # The value is the rest of the line: a path can hold a space.
        # MPI ranks = processors / threads per rank (at least 1).
        # Make the job name the tail of the submit file path
        ##&listOptions();
        opts = {}
        flags, _ = options(':p:f:H:Q:q:c:a:n:N:K:t:T:w:r:s:i:o:S:C:m:x:R:hv', argv, opts)
        self.v.update(submitFile='submit__', nodes=1, totalprocs=1, threads=1)
        mapping = dict(H='host', Q='qMgr', q='queue', c='code', a='account',
                       N='nodes', n='totalprocs', K='threads', t='cpuTime',
                       T='wallTime', w='wallHrMin', r='runDir', s='scratchDir',
                       i='inFile', o='outFile', m='memory', x='scratchSpace',
                       f='submitFile', S='mdSystemName', C='mdCalcName', R='requestLines')
        for opt, name in mapping.items():
            if opts.get(opt) is not None:
                self.v[name] = os.fsencode(opts[opt]).decode('latin-1')
        if 'v' in flags:
            self.v['verbose'] = 'true'
        if 'm' in opts:
            self.v['mem_x_1024'] = number(self.v['memory']) * 1024
        # Parameter-file values override the command line; paths may hold spaces.
        if opts.get('p') and opts['p'] != '0':
            try:
                params = read(os.fsencode(opts['p']).decode('latin-1'))
            except OSError:
                self.fail('Param file specified but not found.', 1035, rc=2)
            for line in records(params):
                line = re.sub(r'\r?\n\Z', '', line).lstrip(WS)
                fields = re.split(' +', line, maxsplit=1)
                opt = fields[0]
                value = fields[1].rstrip(WS) if len(fields) > 1 else None
                for key, name in dict(mapping, d='hostFull').items():
                    if '-'+key in opt:
                        if value is None:
                            self.v.pop(name, None)
                        else:
                            self.v[name] = value
                if '-v' in opt:
                    self.v['verbose'] = 'true'
                if '-m' in opt:
                    self.v['mem_x_1024'] = number(value)*1024
        v = self.v
        if not re.match(r'^\d+$', pstr(v['threads']), re.ASCII) or number(pstr(v['threads'])) < 1:
            v['threads'] = 1
        v['mpiRanks'] = pint(number(pstr(v['totalprocs']))/number(pstr(v['threads'])))
        if v['mpiRanks'] < 1:
            v['mpiRanks'] = 1
        # The original selects the final component and removes one submit__ prefix.
        v['jobName'] = re.sub('submit__', '', v['submitFile'].split('/')[-1], count=1)[:14]
        v['metascheduler'] = bool(re.search('Silver', opts.get('Q') or '', re.I | re.ASCII))
        if 'h' in flags:
            sys.stdout.buffer.write(b'gensub -Q <QueueManager> -c <CodeName> -H <Machine> -r <RunDir>\n'
                b'       -i <In Filename> -o <Out Filename> -e <ECCE Dir>\n'
                b'       -q <QueueName> -N <#Nodes> -n <total_tasks> -s <ScratchDir>\n'
                b'       -a <Account> -t <CPUTime> -T<WallTime> -m <Memory>\n'
                b'       -f <script file name> h -v\n\n   -v verbose output\n   -h this message\n')
            raise SystemExit(255)
        if any(name not in v for name in ('qMgr', 'code', 'host', 'runDir', 'inFile', 'outFile')):
            self.fail('QueueManager, Code, Machine, Run Dir, Input File, Output File must be specified\n')
        v['lccode'] = v['code'].translate(LOWER)
        v['qRunDir'] = self.shWord(v['runDir'])
        v['logfile'] = v['qRunDir']+'/ecce.submit.log'
        v['statusFile'] = v['qRunDir']+'/.ecce.status'

    @staticmethod
    def shWord(path):
        # A path as one sh word; a leading ~ or ~/ stays bare so the shell expands it,
        # and a plain path is left as it is.
        # A leading ~/ stays bare so the remote shell expands it.
        if not re.search(r'[^A-Za-z0-9_./~+@%:=,\-]', path):
            return path
        prefix = '~/' if path.startswith('~/') else ''
        return prefix + "'" + path[len(prefix):].replace("'", "'\\''") + "'"

    def getConfigFileNames(self):
        #   Return name(s) of config file name. 
        #   The way this works is that multiple config files can be used if
        #   they exist.  They will be read in order of most general to most
        #   specific (site, hardware type, machine, user).  If the same
        #   attribute exists in more than one file, the last one encountered
        #   rules.
        # ECCE_SITECONFIG_DIRS (set by ECCE's own launcher, from
        # Ecce::siteConfigLayers): the directories the configuration is read from,
        # highest priority first, the user's first and the install's last.
        # ";" on Windows, where a directory starts with "C:".
        # The first site directory that has a file; the whole file, never merged.
        # Use the platform info in the Machines files to figure out the
        # hardware architecture config file: the user's machine list first, as
        # the C++ side does, then the site's in order.
        # CONFIG.<host>: the site file of the layer whose Machines defines the
        # machine, else the first layer that has one.
        # GENSUB_SITE_CONFIG / GENSUB_USER_CONFIG: a draft file in place of the
        # machine's site or user file (Register Machines' preview of unsaved edits).
        env, v = self.env, self.v
        home = env.get('ECCE_REALUSERHOME', '')
        layers = env.get('ECCE_SITECONFIG_DIRS', '')
        if layers:
            sep = ';' if os.name == 'nt' or ';' in layers else ':'
            dirs = [p.rstrip('/') for p in layers.split(sep)]
        else:
            dirs = [home+'/.ECCE', v['ecceHome']+'/siteconfig']
        self.userConfigDir, self.siteDirs = dirs[0], dirs[1:]
        def siteFile(name):
            return next((d+'/'+name for d in self.siteDirs if os.path.exists((d+'/'+name).encode('latin-1'))), '')
        files = []
        def add(path):
            if path and os.path.exists(path.encode('latin-1')):
                files.append(path)
        add(siteFile('submit.site'))
        machineDir, line = '', ''
        for directory in dirs:
            name = 'MyMachines' if directory == self.userConfigDir else 'Machines'
            try:
                line = next((s for s in records(read(directory+'/'+name)) if re.search(v['host']+'\t', s, re.ASCII)), '')
            except OSError:
                continue
            if line:
                if directory != self.userConfigDir:
                    machineDir = directory
                break
        if not any(os.path.exists((d+'/Machines').encode('latin-1')) for d in self.siteDirs):
            self.fail('Unable to open Machines file', 797, rc=2)
        fields = re.split(r'\t+', line)+['']*5
        suffix = 'CONFIG'
        for value in fields[2:5]:
            value = value.translate(UPPER)
            if not value or value == 'UNSPECIFIED':
                break
            suffix += '.'+value
            add(siteFile(suffix))
        add(env.get('GENSUB_SITE_CONFIG') or (machineDir+'/CONFIG.'+v['host'] if machineDir else siteFile('CONFIG.'+v['host'])))
        add(env.get('GENSUB_USER_CONFIG') or self.userConfigDir+'/CONFIG.'+v['host'])
        self.files = files

    def readConfig(self):
        #   Read in site-specified config file to control this script.
        #   Later maybe override with user file if it exists.
        #   The file format can be one of three things:
        #  key: value pairs like the old CONFIG.* files
        #  key  value pairs
        #  key {...}
        #   A value of "-" clears the key (it removes what an earlier file set).
        # read block
        # one-liner: "key: value" (old CONFIG.* files) or "key value".
        # A colon form needs the colon right after the first word, so
        # "key value:with:colons" is a space form.
        # "key: -" in a later file clears the key; it is never a value.
        for path in self.files:
            try:
                lines = iter(records(read(path)))
            except OSError:
                sys.stdout.buffer.write(('WARNING: Unable to open %s for read.\n' % path).encode('latin-1'))
                continue
            for line in lines:
                if re.match(r'^\s*(?://|#|$)', line, re.ASCII):
                    continue
                one = re.match(r'^\s*(.*)\s*\{(.*)\}', line, re.ASCII)
                multi = re.match(r'^\s*(.*)\s*\{', line, re.ASCII)
                colon = re.match(r'^\s*([^\s:]+)\s*:\s*(.*)', line, re.ASCII)
                space = re.match(r'^\s*(\S+)\s+(.*)', line, re.ASCII)
                if one:
                    key, value = one.groups()
                elif multi:
                    key, value = multi[1], ''
                    for entry in lines:
                        if entry.startswith('}'):
                            break
                        value += entry
                elif colon or space:
                    key, value = (colon or space).groups()
                else:
                    key, value = line, ''
                key, value = key.strip(WS).translate(LOWER), value.strip(WS)
                if value == '-':
                    self.config.pop(key, None)
                    self.history[key].append((path, None))
                elif value:
                    self.config[key] = value
                    self.history[key].append((path, value))

    def sourceTag(self, path):
        #   Which layer a config file is: submit.site, vendor (CONFIG.VENDOR[.MODEL
        #   [.PROC]]), site (CONFIG.<host> in siteconfig) or user (~/.ECCE).
        env = self.env
        if env.get('GENSUB_USER_CONFIG') and path == env['GENSUB_USER_CONFIG']:
            return 'user'
        if env.get('GENSUB_SITE_CONFIG') and path == env['GENSUB_SITE_CONFIG']:
            return 'site'
        if self.userConfigDir and path.startswith(self.userConfigDir+'/'):
            return 'user'
        if env.get('ECCE_REALUSERHOME') and path.startswith(env['ECCE_REALUSERHOME']+'/.ECCE/'):
            return 'user'
        if path.endswith('/submit.site'):
            return 'submit.site'
        return 'site' if path.endswith('/CONFIG.'+self.v['host']) else 'vendor'

    def printExplain(self):
        #   One JSON object per key that any layer set or cleared.  "value" is null
        #   and "source" is "cleared" when the last layer was a "key: -"; "overridden"
        #   lists the earlier layers (value null = that layer cleared).  Keys in no
        #   layer are absent: the built-in default applies.
        for key, history in sorted(self.history.items()):
            path, value = history[-1]
            obj = dict(key=key, value=value, source='cleared' if value is None else self.sourceTag(path), file=path,
                       overridden=[dict(source=self.sourceTag(p), file=p, value=v) for p, v in history[:-1]])
            print(json.dumps(obj, sort_keys=True, ensure_ascii=True, separators=(',', ':')))

    def mark(self, part, *keys):
        #   GENSUB_ANNOTATE=1 (Register Machines' job script preview): a comment line
        #   "#@ecce-section <part> <layer>" where a part of the script that a CONFIG
        #   key supplies starts, and "ecce" where ECCE's own text resumes.  The layer
        #   is the file that last set the first of `keys` that has a value (user,
        #   site, vendor or submit.site), else built-in.  Without the variable the
        #   script is unchanged.
        if not self.env.get('GENSUB_ANNOTATE') or self.env['GENSUB_ANNOTATE'] == '0':
            return ''
        layer = 'built-in'
        for key in keys:
            history = self.history.get(key)
            if history and history[-1][1] is not None:
                layer = self.sourceTag(history[-1][0])
                break
        return '#@ecce-section %s %s\n' % (part, '' if part == 'ecce' else layer)

    def listOptions(self):
        #   Echo the options specified on the command line in comment form.
        # Decide what to show based on whether its a queued system or not
        v, rows = self.v, []
        for key, label in [('host','Machine'), ('qMgr','QueueManager'), ('queue','Queue'), ('code','Code'),
                           ('account','Account'), ('cpuTime','CPU Time'), ('wallTime','Wall Time')]:
            if key in v:
                rows.append('%s %s: %s\n' % (v['CC'], label, v[key]))
        rows.append(self.t('@CC@ # Nodes: @nodes@\n@CC@ # TotalProcessors: @totalprocs@\n') if 'queue' in v else self.t('@CC@ # Processors: @nodes@\n'))
        if 'queue' in v and number(pstr(v['threads'])) > 1:
            rows.append(self.t('@CC@ # Threads per rank: @threads@\n'))
        for key, label in [('runDir','Run Directory'), ('scratchDir','Scratch Directory'), ('inFile','Input File'),
                           ('outFile','Output File'), ('memory','Memory'), ('scratchSpace','Scratch Space')]:
            if key in v:
                rows.append('%s %s: %s\n' % (v['CC'], label, v[key]))
        return ''.join(rows)

    def getHeader(self):
        #   Returns default header information that we put at the beginning
        #   of each script.
        # echo all the command line args here
        # echo the config file name(s)
        # Use the same host date command as the original generator.
        date = subprocess.run('date', shell=True, stdout=subprocess.PIPE).stdout.decode('latin-1')[:-1]
        version = subprocess.run(('cat '+self.v['ecceHome']+'/data/client/config/Version').encode('latin-1'), shell=True, stdout=subprocess.PIPE).stdout.decode('latin-1')[:-1]
        header = self.t('#!/bin/sh\n@CC@ ECCE Submit Script\n@CC@ Generated ')+date+' with ECCE Version '+version+'.\n'
        if 'verbose' in self.v:
            header += self.t('@CC@\n')+self.listOptions()+self.t('@CC@\n@CC@ Config Files Used:\n')
            header += ''.join(self.v['CC']+p+'\n' for p in self.files)
        return header

    def provideVariables(self, text):
        # Descrition
        #   Do replacements on "exposed" variables.  I could not figure out how
        #   to do this gracefully.  All variables are globals.
        # This one has to be case sensitive so as not to accidentally
        # replace $HOST which is intended to be the unix env variable.
        # Need for PBS
        # Ranks x threads = processors.  The per-node and per-task values stay
        # empty for a plain MPI job so that their directive lines are dropped
        # and the script is what it was before threads existed.
        # Drop batch directives whose value did not resolve.  The queue-manager
        # blocks in submit.site are hand-written per site, and a variable that
        # is simply not set for this job (no memory requested, no allocation
        # account) used to be substituted with the empty string and emitted
        # anyway -- producing a directive like "#SBATCH --mem=" or a bare
        # "#PBS -A", which sbatch/qsub reject outright, so the whole job fails
        # to submit over a field the user deliberately left blank.  The right
        # thing is to omit the directive and let the scheduler apply its own
        # default.
        # The test is made against the ORIGINAL line, by looking up each
        # variable it names: a substituted line cannot be judged afterwards,
        # because "#PBS -A" (an emptied $account) and "#PBS -nr" (a legitimate
        # flag that never had a value) are indistinguishable by then.
        # Only comment-style directive lines are filtered (#SBATCH, #PBS, #BSUB,
        # #MSUB, #CONDOR, and SGE's "#$ ").  The same function
        # also processes real shell code from CONFIG.<machine>'s setup/wrapup
        # blocks, where "$var" is a shell variable the running script resolves
        # for itself and an "X=" assignment is perfectly legal.
        # Longest names first, so $mem_x_1024 is not matched as $memory.
        v = self.v
        if number(pstr(v['nodes'])) == 0:
            self.fail('Illegal division by zero', 487)
        vals = dict(v)
        vals.update(ppn=pstr(number(pstr(v['totalprocs']))/number(pstr(v['nodes']))), tasksPerNode='', cpusPerTask='', submitFile=v['jobName'], wallSeconds='')
        if number(pstr(v['threads'])) > 1:
            vals.update(tasksPerNode=pint((v['mpiRanks']+number(pstr(v['nodes']))-1)/number(pstr(v['nodes']))), cpusPerTask=v['threads'])
        match = re.match(r'^(\d+):(\d+):(\d+)$', v['wallTime'], re.ASCII)
        if match:
            h, m, s = map(int, match.groups())
            vals['wallSeconds'] = h*3600+m*60+s
        names = ('account host qMgr queue code nodes mpiRanks tasksPerNode cpusPerTask totalprocs ppn cpuTime wallTime wallHrMin wallSeconds runDir scratchDir inFile outFile memory mem_x_1024 scratchSpace submitFile mdSystemName mdCalcName').split()
        original = text.split('\n')
        for key in names:
            text = re.sub(r'\$'+key, lambda m: pstr(vals.get(key, '')), text, flags=0 if key == 'host' else re.I | re.ASCII)
        fixed = (text+'\n').split('\n')
        # Empty directive values are omitted; shell assignments remain legal.
        # Inspect the original line: #PBS -A after substitution is ambiguous.
        filter_names = [n for n in names if n != 'ppn']
        kept = []
        for i, line in enumerate(fixed):
            source = original[i] if i < len(original) else ''
            if re.match(r'^\s*#(?:(?:SBATCH|PBS|BSUB|MSUB|CONDOR)\b|\$\s)', source, re.ASCII):
                if any(re.search(r'\$'+n, source, re.I | re.ASCII) and pstr(vals.get(n, '')) in ('', '0') for n in filter_names):
                    continue
            kept.append(line)
        return '\n'.join(kept)

    def getQMgrKeys(self):
        #  By knowing the Queue Manager and the config file information,
        #  we know which Keys to write out.
        #  Note the strings that we compare to below should match those in the
        #  data/client/config/QueueManagers file.
        # The queue's own request lines (Register Machines, Queues tab) follow the
        # generated ones; the file is one line per value, so \n stands for a break.
        if self.v['qMgr'].translate(LOWER) == 'shell':
            return ''
        header = self.config[self.v['qMgr'].translate(LOWER)]+'\n'
        if self.v['requestLines']:
            header += self.v['requestLines'].replace('\\n', '\n')+'\n'
        return header

    def shSnippet(self, key, text):
        # Returns the snippet as sh.  Plain `setenv N V`, `set N = V`, csh redirections
        # and `exit (n)` are translated; anything else csh is collected in
        # self.errors and reported once the script is generated, so a site sees every
        # offending line in one run. The rules are ecce_cshtosh's, shared with ecce-csh2sh,
        # which also rewrites the structured forms (if, foreach, source) on request.
        res = snippet(text)
        for issue in res['issues']:
            self.errors.append('  %s, line %d: %s\n      ECCE job scripts are POSIX sh; write: %s\n' % (key, issue['line'], issue['text'], issue['want']))
        return res['text']

    def userCmd(self, key):
        # A code's custom command from CONFIG, checked and translated.
        return self.shSnippet(key, self.config[key])

    def pathVar(self, var, path, envVar):
        # Shell text the generated script is made of.  Everything gensub writes
        # itself is POSIX sh; text a site or user supplies in CONFIG.<machine> (setup,
        # wrapup, <code>Command, <code>_loophole, ...) is checked by shSnippet().
        # "$var = path", then the path replaced by $ECCE_<CODE> when that is set.
        # Quoted when it needs it: "C:/Program Files/..." on Windows.
        # Quote paths with spaces, including Windows executable paths.
        if re.search(r'[^\w/.,:+@%=\-]', path, re.ASCII):
            path = "'"+path.replace("'", "'\\''")+"'"
        return '%s=%s\nif [ -n "${%s+set}" ]; then\n  %s=$%s\nfi\n' % (var, path, envVar, var, envVar)

    def doEnvironment(self):
        #  Grab any keys of the form <code>Environment and add them to the 
        #  generated script.  Handle any vars with PATH in them as you would
        #  any UNIX path.
        #  Its questionable whether this section is useful or if its better to
        #  handle it in sub <code>_<qmgr>.
        # For any path variables, append if defined
        result = ''
        for line in self.config[self.v['lccode']+'environment'].rstrip('\n').split('\n'):
            if not line and not result:
                continue
            fields = re.split(' +', line.lstrip(WS))
            evar, rhs = (fields+['', ''])[:2]
            if 'path' in evar.translate(LOWER):
                result += 'if [ -n "${%s+set}" ]; then\n  export %s="${%s}:%s"\nelse\n  export %s="%s"\nfi\n' % (evar,evar,evar,rhs,evar,rhs)
            else:
                result += 'export %s="%s"\n' % (evar,rhs)
        return result

    def defineStatusSymbols(self):
        return self.t(
            'X_INTERRUPTED=302       # caught interrupt - kill \n'
            'X_FILE_EXIST=211        # in/out file does not exist\n'
            'X_UNEXPECTED_CORE=221   # code exit 0 but core exists\n'
            'X_NOT_NORMAL=231        # code exit 0 but no normal-termination line\n'
            'X_NOT_CONVERGED=241     # code exit 0 but it says it did not converge\n'
        )

    def backFiles(self):
        # Later determine whether to back up files from config files.  For
        # example, back up the output file to *.out *.out.1.  For now, just 
        # remove them.
        # Backups are reserved for later; the original returns no commands.
        return ''

    def cleanup(self):
        #   Remove any files specified by the filestoremove keyword in any
        #   of the config files.  If this keyword is missing, it really doesn't
        #   matter.
        fileExpr = self.config[self.v['lccode']+'filestoremove']
        return self.t('\n@CC@ Removing files specified by FilesToRemove\nrm -f @fileExpr@ >/dev/null 2>&1\n\n', fileExpr=fileExpr) if fileExpr else ''

    def determineStatus(self):
        # robust - make sure there is no core to start with - make sure its
        # associated with the current run...
        # If the output file doesn't even exist, something bad happened.
        # Some codes exit 0 after aborting -- ORCA does when its MPI start-up
        # fails ("binding more processes than cpus"), and the job was then
        # reported as completed with no results.  Where a code prints a line
        # only on success, require it.
        # A run that stops at its iteration limit still ends normally, and its
        # unconverged energy or structure would pass as a result (#614).  An entry
        # is a grep pattern, or [pattern, context] when the pattern also ends a
        # converged or intended run and only counts with the context line within
        # two lines after it, or [pattern, undef, family] when only the last line
        # of the family counts: an optimisation or MD run survives early SCF
        # failures if its final SCF converged (#691).
        # xtb exits 0 after an optimization that ran out of cycles.
        # ecce-mlp stops at its step or time limit and keeps the last structure.
        # pw.x ends an md run with the same "maximum number of steps" line, so it
        # counts only before the end of a BFGS relax.
        result = self.t(
            'exitStatus=$?\n'
            'echo "@lccode@ exit status = $exitStatus" >> @logfile@\n'
            '\n@CC@ look for suspicious core\n'
            'if [ -e core ]; then\n'
            '  echo "Unexpected core - setting status to X_UNEXPECTED_CORE" >> @logfile@\n'
            '  exitStatus=$X_UNEXPECTED_CORE\n'
            'fi\n'
            '\n'
            'if [ ! -e @qRunDir@/@outFile@ ]; then\n'
            '  echo "Output file @outFile@ does not exist - setting status to failed" >> @logfile@\n'
            '  exitStatus=$X_FILE_EXIST\n'
            'fi\n'
        )
        normal = {'orca':'ORCA TERMINATED NORMALLY', 'ecce-qm':'end_of_output', 'xtb':'normal termination of xtb',
                  'crest':'CREST terminated normally', 'vina':'affinity', 'mlp':'ecce-mlp terminated normally'}
        marker = normal.get(self.v['lccode'])
        if marker:
            self.v['marker'] = marker
            result += self.t(
            '\nif [ "$exitStatus" = 0 ]; then\n'
            '  if ! grep -q "@marker@" @qRunDir@/@outFile@; then\n'
            '    echo "No \'@marker@\' in @outFile@ - setting status to failed" >> @logfile@\n'
            '    exitStatus=$X_NOT_NORMAL\n'
            '  fi\n'
            'fi\n'
        )
        # An iteration limit may still have the code's normal-end marker.
        failed = {'orca':['The optimization did not converge'], 'cp2k':[('SCF run NOT converged', None, 'SCF run (NOT )?converged'), 'MAXIMUM NUMBER OF OPTIMIZATION STEPS REACHED'],
                  'mopac':['EXCESS NUMBER OF OPTIMIZATION CYCLES'], 'xtb':['FAILED TO CONVERGE GEOMETRY OPTIMIZATION'],
                  'mlp':['ecce-mlp: NOT CONVERGED'], 'quantumespresso':['convergence NOT achieved', ('The maximum number of steps has been reached','End of BFGS Geometry Optimization',None)]}
        entries = failed.get(self.v['lccode'], [])
        if entries:
            result += '\nif [ "$exitStatus" = 0 ]; then\n'
            for entry in entries:
                marker, context, family = entry if isinstance(entry, tuple) else (entry,None,None)
                test = self.t('grep -q "@marker@" @qRunDir@/@outFile@',marker=marker)
                if context:
                    test = self.t('grep -A2 "@marker@" @qRunDir@/@outFile@ | grep -q "@context@"',marker=marker,context=context)
                if family:
                    test = self.t('grep -E "@family@" @qRunDir@/@outFile@ | tail -1 | grep -q "@marker@"',family=family,marker=marker)
                    result += self.t('  n=`grep -c "@marker@" @qRunDir@/@outFile@`\n  if [ "$n" -gt 0 ] && ! @test@; then\n    echo "$n intermediate \'@marker@\' in @outFile@; the final one converged" >> @logfile@\n  fi\n',marker=marker,test=test)
                result += self.t('  if [ "$exitStatus" = 0 ] && @test@; then\n    echo "\'@marker@\' in @outFile@ - setting status to not converged" >> @logfile@\n    exitStatus=$X_NOT_CONVERGED\n  fi\n',marker=marker,test=test)
            result += 'fi\n'
        return result+self.t('echo "Final exit status = $exitStatus" >> @logfile@\n')

    def gaussianScript(self, tag, label, envOverride, cmdKey):
        #         Code/QueueManager Implementation Subroutines
        # Gaussian 98/03/09/16 differ only in names.  $tag is the variable holding
        # the path ("g16"), $envOverride the environment variable that may replace
        # it, $cmdKey the config key of a custom command.
        # We still need to check the environment to allow the user
        # to override the path like we did with the previous implementation
        # A Windows path (C:\G09W\g09.exe) has no '/' for ${tag%/*} to strip;
        # Windows takes forward slashes as well.
        # Gaussian for Windows separates folders in GAUSS_EXEDIR with ';'.
        # For NQS and NQE systems use the system defined $TMPDIR, if available,
        # otherwise use the user configured scratch directory (if defined)
        # Gaussian for Windows cannot read its input from standard input
        # ("invalid file name ... stdin"); it takes the file names instead.
        exe = self.config[self.v['lccode']]
        if not exe:
            self.fail('Path for '+label+' not found', 1264)
        cmd = self.userCmd(cmdKey)
        result = self.pathVar(tag,exe,envOverride)
        self.v['tag'] = tag
        result += self.t(
            '@tag@=$(printf \'%s\' "$@tag@" | tr \'\\\\\' \'/\')\n'
            'case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) gsep=\';\' ;; *) gsep=\':\' ;; esac\n'
            'if [ -n "${GAUSS_EXEDIR+set}" ]; then\n'
            '  export GAUSS_EXEDIR="${GAUSS_EXEDIR}${gsep}${@tag@%/*}"\n'
            'else\n'
            '  export GAUSS_EXEDIR="${@tag@%/*}"\n'
            'fi\n'
            'if [ -n "${LD_LIBRARY_PATH+set}" ]; then\n'
            '  export LD_LIBRARY_PATH="${@tag@%/*}:${LD_LIBRARY_PATH}"\n'
            'else\n'
            '  export LD_LIBRARY_PATH="${@tag@%/*}"\n'
            'fi\n'
            'echo "Using @tag@ path: $@tag@" >> @logfile@\n'
        )
        if 'scratchDir' in self.v:
            result += self.t(
            'export GAUSS_SCRDIR=@scratchDir@\n'
            'echo "Using @scratchDir@ as GAUSS_SCRDIR" >> @logfile@\n'
        )
        elif self.v['qMgr'] in ('NQS','NQE'):
            result += self.t(
            'if [ -n "${TMPDIR+set}" ]; then\n  export GAUSS_SCRDIR=$TMPDIR\n'
            '  echo "Using $TMPDIR as GAUSS_SCRDIR" >> @logfile@\n'
            'fi\n'
        )
        if cmd:
            result += cmd+'\n'
        else:
            result += self.t(
            'case "$(uname -s)" in\n'
            '  MINGW*|MSYS*|CYGWIN*) "$@tag@" @inFile@ @outFile@ > @outFile@.stdout 2>&1 ;;\n'
            '  *) "$@tag@" < @inFile@ > @outFile@ 2>&1 ;;\n'
            'esac\n'
        )
        return result

    def gaussian98(self):
        return self.gaussianScript('g98','G98','ECCE_GAUSSIAN98','gaussian-98command')

    def gaussian16(self):
        return self.gaussianScript('g16','G16','ECCE_GAUSSIAN16','gaussian-16command')

    def gaussian09(self):
        return self.gaussianScript('g09','G09','ECCE_GAUSSIAN09','gaussian-09command')

    def gaussian03(self):
        return self.gaussianScript('g03','G03','ECCE_GAUSSIAN03','gaussian-03command')

    def nwchemrcSnippet(self):
        #   Use parallel for multiple nodes.
        #   To Run nwchem under Maui/LL.
        #   In the future, run under /scratch and use a poe commands file
        #   Heres the nwchem.ll snipet:
        #    Notice that nwchem does not allow the full domain name for
        #    the host in the nwchem.p file.  You will get a very confusing
        #    "Permission denied" error.
        # NWChem finds its solvent boxes (spce.rst ...) only through an nwchemrc in
        # the run directory (no leading dot) or $HOME; Debian's nwchem-data ships
        # none and aborts silently in solvation. MD decks run through nwchem() as
        # well as nwchemmd(), so the input is tested for a prepare/md task. Resolved
        # on the compute host; an existing run-directory nwchemrc is the user's.
        return self.t(
            "if [ ! -e nwchemrc ] && grep -qiE '^[[:space:]]*task[[:space:]]+(prepare|md)' @inFile@ 2>/dev/null; then\n"
        )+NWCHEM_RC+'fi\n'

    def nwchem(self):
        # We still need to check the environment to allow the user
        # to override the path like we did with the previous implementation
        # For running the ECCE distribution of NWChem, set $LD_LIBRARY_PATH to
        # find libgfortran.so.1
        # For NQS and NQE systems use the system defined $TMPDIR, if available,
        # otherwise use the user configured scratch directory (if defined)
        exe = self.config[self.v['lccode']]
        if not exe:
            self.fail('Path for nwchem not found', 1365)
        cmd = self.userCmd('nwchemcommand')
        result = self.pathVar('nwchem',exe,'ECCE_NWCHEM')
        if '3rdparty/nwchem/bin' in exe:
            result += self.t(
            'if [ -n "${LD_LIBRARY_PATH+set}" ]; then\n'
            '  export LD_LIBRARY_PATH="${nwchem%/*}/../lib:${LD_LIBRARY_PATH}"\n'
            'else\n'
            '  export LD_LIBRARY_PATH="${nwchem%/*}/../lib"\n'
            'fi\n'
        )
        result += self.nwchemScratch()+self.nwchemrcSnippet()
        if cmd:
            result += cmd+'\n'
        elif number(pstr(self.v['totalprocs'])) <= 1:
            result += self.t(
            '"$nwchem" @inFile@ > @outFile@ 2>&1\n'
        )
        elif number(pstr(self.v['totalprocs'])) > 1:
            result += self.t(
            '\n@CC@ - Generating submit file for NWChem built with MPI\n'
            '\n@CC@ - Path to mpirun if running an ECCE deployed NWChem\n'
            'mpibindir=${nwchem%/*}/../../system/bin\n'
            'if [ -d $mpibindir ]; then\n'
            '  PATH="$mpibindir:$PATH"; export PATH\n'
            'fi\n'
            'mpirun -np @totalprocs@ "$nwchem" @qRunDir@/@inFile@ > @qRunDir@/@outFile@ 2>&1 < /dev/null\n'
        )
        return result

    def nwchemScratch(self):
        if 'scratchDir' in self.v:
            return self.t(
            'export SCRATCH_DIR=@scratchDir@\n'
            'echo "Using @scratchDir@ as nwchem SCRATCH_DIR" >> @logfile@\n'
        )
        if self.v['qMgr'] in ('NQS','NQE'):
            return self.t(
            'if [ -n "${TMPDIR+set}" ]; then\n  export SCRATCH_DIR=$TMPDIR\n'
            '  echo "Using $TMPDIR as nwchem SCRATCH_DIR" >> @logfile@\n'
            'fi\n'
        )
        return ''

    def nwchemmd(self):
        # hardwire the configured code to nwchem so all the machine registration
        # <machine>.CONFIG files don't have to change
        # We still need to check the environment to allow the user
        # to override the path like we did with the previous implementation
        # For NQS and NQE systems use the system defined $TMPDIR, if available,
        # otherwise use the user configured scratch directory (if defined)
        # parallel is assumed to be in the same location as nwchem itself.
        # MD uses the same registered executable as NWChem.
        exe = self.config['nwchem']
        if not exe:
            self.fail('Path for nwchem not found', 1421)
        result = self.pathVar('nwchem',exe,'ECCE_NWCHEM')+self.nwchemScratch()+self.nwchemrcSnippet()
        cmd = self.userCmd('nwchemcommand')
        if cmd:
            result += cmd+'\n'
        elif number(pstr(self.v['totalprocs'])) <= 1:
            result += self.t(
            '"$nwchem" @inFile@ > @outFile@ 2>&1\n'
        )
        elif number(pstr(self.v['totalprocs'])) > 1:
            result += self.t(
            '\n@CC@ - Generating setup file for use with Parallel\n'
            'rm -f nwchem.p\n'
            'if [ -n "${ECCE_NWCHEM_P+set}" ]; then\n'
            'cp $ECCE_NWCHEM_P nwchem.p\n'
            'else\n'
            'cat << EOCAT > nwchem.p\n'
            '$USER `hostname` @totalprocs@ "$nwchem" @qRunDir@\n'
            'EOCAT\n'
            'fi\n'
            'loc=${nwchem%/*}\n'
            '$loc/parallel nwchem @qRunDir@/@inFile@ > @qRunDir@/@outFile@ 2>&1\n'
        )
        return result

    def orca(self):
        #   GAMESS-UK
        #   ORCA (issue #38)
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
        # Debian and Ubuntu desktops have the GNOME screen reader at /usr/bin/orca,
        # a Python script that exits 0 without output when given an input file.
        # ORCA starts its parallel part with mpiexec (Windows, Microsoft MPI)
        # or mpirun; without one it stops at once, so run on one core instead.
        exe = self.config[self.v['lccode']]
        if not exe:
            self.fail('Path for ORCA not found', 1495)
        cmd = self.userCmd('orcacommand')
        result = self.pathVar('orca',exe,'ECCE_ORCA')+self.cpSplit(self.v['inFile'])
        result += self.t(
            'echo "Using ORCA path: $orca" >> @logfile@\n'
            'orcafile=$(command -v "$orca" 2>/dev/null)\n'
            'orcabad=\n'
            'if [ -n "$orcafile" ] && head -n 1 "$orcafile" 2>/dev/null | grep -q python; then\n'
            '  orcabad="ORCA: $orcafile is the GNOME screen reader, not the ORCA quantum chemistry program. Set ORCA\'s full path for this machine in Tools > Register Machines > Codes."\n'
            '  echo "$orcabad" >> @logfile@\n'
            'fi\n'
        )
        if cmd:
            result += cmd+'\n'
        else:
            try:
                content = read(self.v['inFile'])
            except OSError:
                content = ''
            if number(pstr(self.v['totalprocs'])) > 1 and not re.search(r'%pal\b',content,re.I | re.ASCII):
                result += self.t(
            "\n@CC@ - Prepend %pal so ORCA's own driver launches mpirun itself\n"
            'if [ ! -e @inFile@.orig ]; then cp @inFile@ @inFile@.orig; fi\n'
            "echo '%pal nprocs @totalprocs@ end' > @inFile@.tmp\n"
            'cat @inFile@.orig >> @inFile@.tmp\n'
            'mv @inFile@.tmp @inFile@\n'
        )
            result += self.t(
            'case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) orcampi=mpiexec ;; *) orcampi=mpirun ;; esac\n'
            "if grep -qi '^[[:space:]]*%pal' @inFile@ && ! command -v $orcampi >/dev/null 2>&1; then\n"
            '  echo "ORCA: $orcampi not found, running on 1 core. Parallel ORCA needs Microsoft MPI (Windows) or Open MPI." >> @logfile@\n'
            "  perl -i -ne 'print unless /^\\s*%pal\\b/i' @inFile@\n"
            'fi\n'
            'if [ -z "$orcabad" ]; then "$orca" @inFile@ > @outFile@ 2>&1; else echo "$orcabad" > @outFile@; false; fi\n'
        )
            result += self.orcaIrcEnds(self.v['inFile'],self.v['outFile'])
        result += self.cpRuns(self.v['inFile'],self.v['outFile'],'"$orca" CPIN', "grep 'FINAL SINGLE POINT ENERGY' FILE | tail -1 | awk '{print $NF}'",True)
        return result

    def orcaIrcEnds(self, infile, outfile):
        # An IRC's two end points have their own orbitals (<job>_IRC_B.gbw and
        # _IRC_F.gbw), which ORCA never prints.  A converter from the binary file
        # would have to redo ORCA's AO ordering, so ORCA itself prints them: the
        # job's input with the IRC removed, MOREAD NoIter from the end gbw and the
        # end geometry.  Each block is appended under a heading orca.desc's PTMO
        # entry takes (orca.mo's MO entry does not), so a failure here only means
        # no end-point orbitals (#751).
        # The TS block is appended again under the same heading, first, so that
        # orca.desc's PTMO entry sees the three blocks in one rule.
        self.v.update(in_=infile, out=outfile, perl=IRC_PERL)
        self.v['in'] = infile
        result = self.t(
            '\n@CC@ - Orbitals at the end points of an IRC (#751)\n'
            'orcaStatus=$?\n'
        )
        result += "cat > ecce_ircend.pl <<'ECCE_PERL_END'\n"+IRC_PERL+'ECCE_PERL_END\n'
        self.v['awk'] = 'awk \'f==0 && /^MOLECULAR ORBITALS/ {print "ECCE-IRC-END-ORBITALS"; f=1; next} f==1 {print; if (/MULLIKEN POPULATION ANALYSIS/) exit}\''
        result += self.t(
            'if [ -s @in@_IRC_Full_trj.xyz ]; then\n'
            '  @awk@ @out@ > ecce_irc_all.blk\n'
            '  for e in B F; do\n'
            '    g=@in@_IRC_$e.gbw; x=@in@_IRC_$e.xyz\n'
            '    if [ -s "$g" ] && [ -s "$x" ] && perl ecce_ircend.pl @in@ "$g" "$x" ecce_irc_$e.inp; then\n'
            '      "$orca" ecce_irc_$e.inp > ecce_irc_$e.out 2>&1\n'
            '      @awk@ ecce_irc_$e.out >> ecce_irc_all.blk\n'
            '    fi\n'
            '    rm -f ecce_irc_$e.*\n'
            '  done\n'
            '  cat ecce_irc_all.blk >> @out@\n'
            '  rm -f ecce_irc_all.blk\n'
            'fi\n'
            'rm -f ecce_ircend.pl\n'
            '(exit $orcaStatus)\n'
        )
        return result

    def cpSplit(self, infile):
        # Counterpoise (#1091).  ai.ecceqm / ai.orca append the monomer decks to the
        # one input file after "# ecce-run <name>" lines.  cpSplit leaves the complex
        # deck in the input file (so the code runs on it as always) and writes the
        # others to ecce-cp-<name>.<ext>; cpRuns, after the main run, runs them in
        # sequence and appends the energies to the output as one block, which
        # counterpoise.parse turns into properties.  The input file is kept whole as
        # <input>.cp-all, so a re-run splits it again.
        self.v.update(ext=re.sub(r'.*\.', '', infile, count=1, flags=re.ASCII))
        self.v['in'] = infile
        return self.t(
            '\n@CC@ - counterpoise: split the monomer decks off the input\n'
            "if grep -q '^# ecce-run ' @in@ || [ -e @in@.cp-all ]; then\n"
            '  [ -e @in@.cp-all ] || cp @in@ @in@.cp-all\n'
            '  awk -v main=@in@ -v ext=@ext@ \'BEGIN{o=main} /^# ecce-run /{o="ecce-cp-" $3 "." ext; next} {print > o}\' @in@.cp-all\n'
            'fi\n'
        )

    def cpRuns(self, infile, outfile, run, energy, pal):
        # shell pipeline printing the energy of the output file named FILE.
        self.v.update(ext=re.sub(r'.*\.', '', infile, count=1, flags=re.ASCII), out=outfile)
        self.v['in'] = infile
        result = self.t(
            '\ncpstatus=$?\n'
            'if ls ecce-cp-*.@ext@ >/dev/null 2>&1; then\n'
        )
        if pal:
            result += self.t(
            "  cppal=$(grep -i -m1 '^[[:space:]]*%pal' @in@)\n"
        )
        result += self.t(
            '  for cpin in ecce-cp-*.@ext@; do\n'
            '    cpname=${cpin#ecce-cp-}; cpname=${cpname%.@ext@}\n'
        )
        if pal:
            result += self.t(
            '    if [ -n "$cppal" ]; then (echo "$cppal"; cat $cpin) > $cpin.tmp; mv $cpin.tmp $cpin; fi\n'
        )
        self.v['cmd'] = run.replace('CPIN','$cpin')
        result += self.t(
            '    @cmd@ > ecce-cp-$cpname.out 2>&1 || cpstatus=1\n'
            '  done\n'
            "  { echo 'begin counterpoise'\n"
            '    grep \'^# ecce-cp-points \' @in@ | awk \'{print "points " $3}\'\n'
        )
        self.v.update(eOut=energy.replace('FILE',outfile,1), eFrag=energy.replace('FILE','$cpout',1))
        result += self.t(
            '    echo "complex $(@eOut@)"\n'
            '    for cpout in ecce-cp-*.out; do\n'
            '      cpname=${cpout#ecce-cp-}; cpname=${cpname%.out}\n'
            '      echo "$cpname $(@eFrag@)"\n'
            '    done\n'
            "    echo 'end counterpoise'; } >> @out@\n"
            'fi\n'
            '(exit $cpstatus)\n'
        )
        return result

    def ecceqm(self):
        # ECCE-QM, the engine bundled with ECCE (src/qm).  It is not installed
        # anywhere a CONFIG file would name, so with no path configured the copy next
        # to ECCE's own programs is used; ECCE_ECCEQM in the environment, or an
        # "ecce-qm:" line in CONFIG.<machine>, replaces it.  The report goes to the
        # declared output file on stdout, errors after it, and the job's thread count
        # is the processor count asked for.
        # results.h5 at full precision; the job store keeps it when it passes
        # its checks (#690).
        exe = self.config[self.v['lccode']] or self.v['ecceHome']+'/bin/ecce-qm'
        cmd = self.userCmd('ecce-qmcommand')
        result = self.pathVar('ecceqm',exe,'ECCE_ECCEQM')
        result += self.t(
            'echo "Using ecce-qm path: $ecceqm" >> @logfile@\n'
            'OMP_NUM_THREADS=@totalprocs@\nexport OMP_NUM_THREADS\n'
            'ECCE_BASIS_DIR="@ecceHome@/data/admin/basissets"\nexport ECCE_BASIS_DIR\n'
        )
        result += self.cpSplit(self.v['inFile'])
        result += cmd+'\n' if cmd else self.t(
            '"$ecceqm" --results results.h5 @inFile@ > @outFile@ 2>&1\n'
        )
        return result+self.cpRuns(self.v['inFile'],self.v['outFile'],'"$ecceqm" CPIN',"grep '^energy_total' FILE | tail -1 | awk '{print $2}'",False)

    def addModulePrologue(self, text):
        cmd = re.compile(r'(?:^|[;&|(`{]|\b(?:then|do|else|elif|if|while|until)\b)\s*(?:module|ml)(?:\s|;|$)',re.ASCII)
        lines = records(text)
        for i, line in enumerate(lines):
            if not re.match(r'^\s*#',line,re.ASCII) and cmd.search(line):
                lines.insert(i,MODULE_PROLOGUE.replace('LOGFILE',self.v['logfile'],1)+'\n')
                break
        return ''.join(lines)

    def main(self, argv):
        # Memory and scratch space take values; memory's second wire value
        # is multiplied by 1024, including numeric prefixes from parameter files.
        # $logFile is temporary - the output is concatenated to the actual
        # output file after the job is run.  You cannot just write to the
        # output file from the beginning since the code may overwrite it.
        # The run directory as one shell word for the lines written below: a
        # Windows run directory is under the user's folder, which can hold a space.
        # GENSUB_EXPLAIN=1: where each key's value came from, as JSON lines.  Runs
        # the same readConfig as a real run, before the submit file is touched.
        # Test hook (tests/queues/config_test.py): the merged key/value pairs.
        # HTCondor gives every job a private /tmp and /var/tmp (MOUNT_UNDER_SCRATCH),
        # so a run directory there does not exist for the job and it is held with
        # "Cannot access initial working directory".  Say so now, not from the pool.
        # If using a Queued system, you probably have a header to generate
        # TERM too (scancel, qdel, the Shell cancel): with the trap the shell
        # waits for the program instead of dying at once, so the program stays in
        # its process tree and the scheduler's KILL still finds it (#855).
        # Always run from the run directory.
        # Do this so we don't have to know when to use > vs >>
        # create back files if configured to do so
        # Define the various exit state checking at might get used
        # Modules for this code go before its setup, which may use what they provide.
        # If there is a specific setup registered, add it
        # Set environment variables per code...
        # Hybrid MPI + OpenMP: the Launcher's processors are ranks x threads.
        # Keep Open MPI's shared memory backing files out of /dev/shm, which
        # is RAM.
        # Open MPI writes one 16MB backing file per run into /dev/shm by
        # default and removes it only on a CLEAN shutdown -- so every job that
        # is cancelled, crashes, times out or is killed by the queue leaves
        # one behind for good.  They accumulate silently on the submitting
        # machine and on every compute server, and push real memory into swap.
        # 404 had collected on one development machine before anyone noticed.
        # Written here, once, rather than beside each code's mpirun line: the
        # code that launches mpirun is not always the one that says so.  ORCA
        # runs it from a %pal block in its own input file, so a per-code fix
        # covered NWChem and Quantum ESPRESSO and silently missed ORCA.  Doing
        # it in the preamble covers every code, including ones added later.
        # Harmless where there is no MPI: an unused environment variable.
        # For loadleveler...
        # Some day we'll need to do copies too.
        # mkdir -p is the same in the remote login shell whichever it is.
        # Code dispatch removes hyphens from registered application names.
        ## NOTE##
        # There should NOT be any extra commands betweent the main body
        # and the call to determineStatus or we'll get the wrong status.
        # So the date has to come later...
        # If there is a specific wrapup registered, add it
        # Now write the $statusFile file for oc_server
        # Its assumed to have been removed at the start of the job
        # but may have been created externally by the kill process.
        # Concatenate log info to output file and remove log file
        # Probably need to have exit status values here
        self.handleOptions(argv)
        self.getConfigFileNames()
        if self.env.get('GENSUB_EXPLAIN') not in (None,'','0'):
            self.readConfig()
            self.printExplain()
            return
        try:
            self.output = open(self.v['submitFile'].encode('latin-1'), 'wb')
        except OSError as error:
            self.fail('Unable to open '+self.v['submitFile']+' for write', 146, rc=error.errno or 255)
        self.emit(self.getHeader())
        self.readConfig()
        if self.env.get('GENSUB_DUMP_CONFIG') not in (None,'','0'):
            for key, value in sorted(self.config.items()):
                sys.stdout.buffer.write((key+': '+value.replace('\n','\\n')+'\n').encode('latin-1'))
            self.output.close()
            return
        if self.v['qMgr'].translate(LOWER) == 'htcondor' and re.match(r'^/(?:var/)?tmp(?:/|$)', self.v['runDir']) and self.config['condorallowtmp'] != 'true':
            self.fail(self.t('HTCondor jobs cannot use a run directory under /tmp or /var/tmp (@runDir@): the pool mounts a private /tmp over it.  Choose a run directory under your home directory, or set condorAllowTmp: true in CONFIG.@host@ if your pool does not do that.\n'))
        if not self.v['metascheduler']:
            self.emit(self.mark('request',self.v['qMgr'].translate(LOWER))+self.provideVariables(self.getQMgrKeys())+self.mark('ecce'))
        self.emit(self.t(
            '\n@CC@ Handle interrupts\n'
            'canceljob() {\n'
            '  echo $X_INTERRUPTED > @statusFile@\n'
            '  exit 1\n'
            '}\n'
            'trap canceljob INT TERM\n'
            '\n@CC@ Change to the run directory\n'
            'cd @qRunDir@ || exit 1\n'
            '\n@CC@ Remove any left-over ecce files from previous runs\n'
            'rm -f @statusFile@ core\n'
            'rm -f @logfile@\n'
            'touch @logfile@\n'
        ))
        preFileExpr = self.config[self.v['lccode']+'prelimfilestoremove']
        if preFileExpr:
            self.emit(self.t('\n@CC@ Removing files specified by PrelimFilesToRemove\nrm -f @preFileExpr@ >/dev/null 2>&1\n',preFileExpr=preFileExpr))
        self.emit(self.backFiles())
        self.emit(self.t(
            '\n@CC@ Exit status and ECCE states...\n'
        )+self.defineStatusSymbols())
        modules = self.config[self.v['lccode']+'modules']
        if re.search(r'\S',modules,re.ASCII) and modules != '-':
            modules = re.sub(r'\s*\n\s*',' ',modules.strip(WS),flags=re.ASCII)
            self.emit(self.t('\n@CC@ Load the modules registered for this code\nmodule load @modules@\n',modules=modules))
        out = ''
        for suffix, generic, part in [('_setup','setup','before')]:
            key = self.v['lccode']+suffix
            key = key if key in self.config else generic
            if key in self.config:
                out = self.shSnippet(key,self.config[key])
                self.emit(self.mark(part,key)+self.provideVariables(out)+'\n'+self.mark('ecce'))
        self.emit(self.t(
            '\n@CC@ Setting environment variables...\n'
        )+self.mark('environment',self.v['lccode']+'environment')+self.doEnvironment()+self.mark('ecce'))
        if number(pstr(self.v['threads'])) > 1:
            self.emit(self.t(
            '\n@CC@ Threads per MPI rank\n'
            'export OMP_NUM_THREADS=@threads@\n'
        ))
        self.emit(self.t(
            '\n@CC@ Keep Open MPI shared memory files with the job, not in /dev/shm\n'
            'export OMPI_MCA_btl_sm_backing_directory=@qRunDir@\n'
        ))
        if 'scratchDir' in self.v and self.v['qMgr'] == 'Maui':
            self.emit(self.t(
            '# Make scratch dir on all nodes.\n'
            'if [ ! -e ~/.rhosts ]; then touch ~/.rhosts; fi\n'
            'for node in $LOADL_PROCESSOR_LIST; do\n'
            '  if [ `grep -c "${node} $USER" ~/.rhosts` -eq 0 ]; then echo "${node} $USER" >> ~/.rhosts; fi\n'
            'done\n'
            'for node in $LOADL_PROCESSOR_LIST; do\n'
            "  echo rsh ${node} 'mkdir -p @scratchDir@'\n"
            '  rsh ${node} "mkdir -p @scratchDir@"\n'
            'done\n'
        ))
        self.emit(self.t(
            '\n'
            'printf "Starting Job: " >> @logfile@\n'
            'date >> @logfile@\n'
            'printf "Starting Job (UTC): " >> @logfile@\n'
            'date -u +%Y-%m-%dT%H:%M:%SZ >> @logfile@\n'
        ))
        self.emit(self.t(
            '\n@CC@ - code/queue manager section...\n'
        )+self.mark('command',self.v['lccode']+'_loophole',self.v['lccode']+'command'))
        fct = (self.v['lccode']+'_loophole').replace('-','')
        # A loophole retains the setup text in the original main flow.
        if fct in self.config:
            self.emit(self.shSnippet(fct,self.config[fct])+'\n')
        else:
            fct = self.v['lccode'].replace('-','')
            if fct not in ('gaussian98','gaussian16','gaussian09','gaussian03','nwchem','nwchemmd','orca','ecceqm'):
                self.fail('Code '+self.v['code']+' is not ported in stage A\n')
            self.code_function = fct
            out = getattr(self,fct)()
            self.code_function = ''
        self.emit(self.provideVariables(out)+self.mark('ecce'))
        self.emit(self.t(
            '\n@CC@ - determine state...\n'
        )+self.determineStatus())
        self.emit(self.t(
            '\n'
            'printf "Completed Job: " >> @logfile@\n'
            'date >> @logfile@\n'
            'printf "Completed Job (UTC): " >> @logfile@\n'
            'date -u +%Y-%m-%dT%H:%M:%SZ >> @logfile@\n\n'
        ))
        key = self.v['lccode']+'_wrapup'
        key = key if key in self.config else 'wrapup'
        if key in self.config:
            self.emit(self.mark('after',key)+self.provideVariables(self.shSnippet(key,self.config[key]))+self.mark('ecce'))
        self.emit(self.cleanup())
        self.emit(self.t(
            'if [ ! -e @statusFile@ ]; then\n  echo $exitStatus > @statusFile@\nfi\n'
            '\n@CC@ Adding ecce log info to output file for debugging...'
            '\nif [ ! -e @outFile@ ]; then touch @qRunDir@/@outFile@; fi\n'
            'echo "" >> @qRunDir@/@outFile@ \n'
            'echo "-----ECCE Log Information-----" >> @qRunDir@/@outFile@ \n'
            'cat @logfile@ >> @qRunDir@/@outFile@ \n'
            'rm -f @logfile@\n\n'
            'exit 0\n'
        ))
        self.output.close()
        if self.errors:
            os.unlink(self.v['submitFile'].encode('latin-1'))
            self.fail('The job script would contain csh syntax, which ECCE no longer runs (job scripts are POSIX sh, #!/bin/sh).\nFix these entries (line numbers count within the entry) in the config file that defines them, one of those listed below; see GETTING_STARTED.md, "Job scripts are POSIX sh".  ecce-csh2sh --check (--user or --siteconfig) lists them with the file and line, and ecce-csh2sh --convert rewrites what can be rewritten:\n'+''.join(self.errors)+'Config files read: '+', '.join(self.files)+'\n')
        write(self.v['submitFile'],self.addModulePrologue(read(self.v['submitFile'])))
        subprocess.run(('chmod 744 '+self.v['submitFile']).encode('latin-1'), shell=True, stdout=subprocess.PIPE)

    def emit(self, text):
        self.output.write(text.encode('latin-1'))
        self.output.flush()


if __name__ == '__main__':
    Gensub().main(sys.argv[1:])
