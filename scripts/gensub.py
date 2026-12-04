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

QE_RESTART = r"""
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
"""
QE_SAVE = r"""
qeStatus=$?
if [ "$qeStatus" -eq 0 ] && [ -s "$qeSave/charge-density.dat" ] && [ -s "$qeSave/data-file-schema.xml" ]; then
  qeMembers="charge-density.dat data-file-schema.xml"
  [ -s "$qeSave/paw.txt" ] && qeMembers="$qeMembers paw.txt"
  tar -cf qe.qesave -C "$qeSave" $qeMembers || rm -f qe.qesave
fi
(exit "$qeStatus")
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
    def gromacsPrepare(self):
        restart = self.v['mdSystemName']+'_'+self.v['mdCalcName']+'.gro'
        t = r"""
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
"""
        ionawk = "cat > ecce_ions.awk << 'ECCE_AWK_END'\n"+self.ionAwk()+"ECCE_AWK_END\n"
        t = t.replace('@@IONAWK@@\n', ionawk)
        t = t.replace('@@CC@@', self.v['CC'])
        t = t.replace('@@IN@@', self.v['inFile'])
        t = t.replace('@@OUT@@', self.v['outFile'])
        t = t.replace('@@LOG@@', self.v['logfile'])
        t = t.replace('@@SYS@@', self.v['mdSystemName'])
        t = t.replace('@@RESTART@@', restart)
        return t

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
    def gromacs(self):
        retval = ''
        gmx = self.config[self.v['lccode']]
        if not gmx:
            self.fail('Path for GROMACS not found', 2087)
        cmd = self.userCmd('gromacscommand')

        retval += self.pathVar('gmx', gmx, 'ECCE_GROMACS')
        retval += self.t('echo "Using GROMACS path: $gmx" >> @logfile@\n')

        if cmd:
            retval += self.t('@cmd@\n', cmd=cmd)
        elif re.search(r'\.gmxprep$', self.v['inFile'], re.ASCII):
            retval += self.gromacsPrepare()
        else:
            restart = self.v['mdSystemName']+'_'+self.v['mdCalcName']+'.gro'
            mpi = re.search(r'gmx_mpi[^/]*$', gmx, re.ASCII) is not None

            #  Include files that live in a folder (min.ff/forcefield.itp) are staged
            #  under flat names with the separator spelled out; put the folders back
            #  where the topology's #include lines expect them.
            retval += self.t('\n@CC@ - Recreate the include sub-folders of the topology.\n')
            retval += 'for f in *__SLASH__*; do\n'
            retval += '  [ -f "$f" ] || continue\n'
            retval += '  d=`echo "$f" | sed \'s#__SLASH__#/#g;s#\\.gmxff$##\'`\n'
            retval += '  mkdir -p "`dirname "$d"`" && mv "$f" "$d"\n'
            retval += 'done\n'

            #  What follows is one if/else so that the status the script goes on
            #  to read as "the code's exit status" is grompp's when it failed and
            #  mdrun's when it ran, not that of the editconf after it.
            retval += self.t('\n@CC@ - grompp builds the .tpr; its complaints, which are\n')
            retval += self.t('@CC@ - mostly about the topology, go where the user will look.\n')
            #  -r: position restraints are held to the starting structure; grompp
            #  refuses a restrained topology without it and ignores it otherwise.
            #  grompp runs once with a -maxwarn no real run reaches; the warnings are
            #  sorted by the table in parsers/GromppWarn.pm and the harmless ones
            #  counted.  With any other warning grompp is run again with that count,
            #  so that it stops with its own message.
            retval += "cat > ecce_gromppwarn.awk << 'ECCE_AWK_END'\n"+self.warnAwk()+"ECCE_AWK_END\n"
            #  An index file the user attached is used as it is; otherwise the one
            #  gromacs.launchpp wrote from the groups in the .mdp (gromacs.mkndx),
            #  which Launch shipped with the other inputs.
            retval += 'ndx=\n'
            retval += 'for f in *.ndx; do\n'
            retval += '  [ -f "$f" ] && [ "$f" != ecce_groups.ndx ] && { ndx=$f; break; }\n'
            retval += 'done\n'
            retval += '[ -z "$ndx" ] && [ -f ecce_groups.ndx ] && ndx=ecce_groups.ndx\n'
            #  -pp: the topology with every #include and #ifdef resolved, which
            #  mdanalysis reads after the run (it has no GROMACS library search).
            retval += self.t('grompp_args="-f @inFile@ -c conf.gro -r conf.gro -p topol.top ${ndx:+-n $ndx} -o topol.tpr -pp ecce_pp.top"\n')
            #  A run made from a ready .tpr (run.gmxtpr) has nothing to grompp.
            retval += 'if [ -f run.gmxtpr ]; then\n'
            retval += '  cp run.gmxtpr topol.tpr\n'
            retval += '  grompp_rc=$?\n'
            retval += 'else\n'
            retval += 'marked=0\ngrep -q ECCE-NETCHARGE-INTENDED topol.top && marked=1\n'
            retval += '"$gmx" grompp $grompp_args -maxwarn 999 > grompp.out 2>&1\n'
            retval += 'grompp_rc=$?\n'
            retval += 'if [ $grompp_rc -eq 0 ]; then\n'
            retval += '  awk -v marked=$marked -f ecce_gromppwarn.awk grompp.out > grompp.warn\n'
            retval += self.t("  grep -E '^(harmless|stopping):' grompp.warn >> @logfile@\n")
            retval += '  if [ "`sed -n \'s/^stopping //p\' grompp.warn`" != 0 ]; then\n'
            retval += '    rm -f topol.tpr\n'
            retval += '    "$gmx" grompp $grompp_args -maxwarn `sed -n \'s/^harmless //p\' grompp.warn` > grompp.out 2>&1\n'
            retval += '    grompp_rc=$?\n'
            retval += '  fi\n'
            retval += 'fi\n'
            retval += 'fi\n'
            retval += 'if [ $grompp_rc -ne 0 ]; then\n'
            retval += self.t('  cat grompp.out >> @logfile@\n')
            retval += self.t('  cp grompp.out @outFile@\n')
            retval += self.t('  echo "grompp failed; see @outFile@" >> @logfile@\n')
            retval += '  false\n'
            retval += 'else\n'

            #  mdrun insists on a .log name for its log (given another extension
            #  it adds .log), so it writes <base>.log and the declared output name
            #  is a symlink to it for the length of the run, so that the monitor
            #  can follow it live; afterwards the symlink is replaced by a copy,
            #  because a symlink does not survive being uploaded.
            log = self.v['outFile']
            log = re.sub(r'\.[^.]*$', '', log, flags=re.ASCII)
            log += '.log'
            #  A rerun reuses the directory: the last run's log and frames must go
            #  before the symlink is made, or the monitor opens the old log and keeps
            #  reading it after mdrun moves it aside.
            retval += self.t('  rm -f @outFile@ @log@ ecce-parse-traj.txt ecce_traj.pdb ecce-parse-pull.txt ecce-parse-md.txt\n', log=log)
            retval += self.t('  ln -s @log@ @outFile@\n', log=log)
            #  A minimiser prints Epot and Fmax per step only with -v; the monitor
            #  plots them (gromacs.desc).  Dynamics gets no -v: it would only add
            #  a line per step to the job's output.
            retval += '  verbose=\n'
            retval += self.t("  grep -qiE '^[[:space:]]*integrator[[:space:]]*=[[:space:]]*(steep|cg|l-bfgs)' @inFile@ && verbose=-v\n")
            retval += self.t('  [ -n "$verbose" ] && echo "ECCE-EMTOL `sed -n \'s/^[[:space:]]*emtol[[:space:]]*=[[:space:]]*\\([^[:space:];]*\\).*/\\1/p\' @inFile@ | tail -1`" >> @logfile@\n')
            #  The log has no density (the box is in the run averages only), so with
            #  pressure coupling a helper reads it from a copy of the energy file
            #  every 20 s and echoes the new points to the job output, where the
            #  monitor reads them; it ends with the script, however that ends.
            #  The count lives in a file: the 20 s loop is a subshell, and a shell
            #  variable it updates is not seen by the final call in the main shell,
            #  which would echo every point a second time.
            retval += '  echo 0 > dens_n.txt\n'
            retval += '  ecceDensity() {\n'
            retval += '    [ -s ener.edr ] && cp ener.edr dens_tmp.edr && echo Density | "$gmx" energy -f dens_tmp.edr -o dens_tmp.xvg > /dev/null 2>&1 || return 0\n'
            retval += self.t('    grep -v \'^[#@]\' dens_tmp.xvg | awk -v n=`cat dens_n.txt` \'NR>n{print "ECCE-DENSITY", $1, $2}\' >> @logfile@\n')
            retval += self.t("    grep -vc '^[#@]' dens_tmp.xvg > dens_n.txt\n")
            retval += '  }\n'
            retval += '  densPid=\n'
            retval += self.t("  if grep -qiE '^[[:space:]]*pcoupl[[:space:]]*=[[:space:]]*(berendsen|c-rescale|parrinello-rahman|mttk)' @inFile@; then\n")
            retval += '    me=$$\n'
            retval += '    ( while kill -0 $me 2>/dev/null; do sleep 20; ecceDensity; done ) &\n'
            retval += '    densPid=$!\n'
            retval += '  fi\n'
            #  The frames go to ecce-parse-traj.txt, which gromacs.desc parses as a File=
            #  of its own, so they are not part of the log.  The function also runs
            #  every 30 s while mdrun writes traj.xtc, on a copy and moved into place
            #  whole, so the Geometry Trace can be played on the frames so far.  Whole
            #  molecules (-pbc mol) so the chain does not tear at the box edge; at
            #  most 100 frames are kept (every k-th plus the last).  Each frame keeps
            #  its box (CRYST1, Angstrom and degrees), so the cell follows the
            #  pressure coupling when the trace plays.
            retval += '  ecceTraj() {\n'
            retval += '    [ -s traj.xtc ] && [ -s topol.tpr ] || return 1\n'
            retval += '    cp traj.xtc ecce_traj_new.xtc && echo 0 | "$gmx" trjconv -s topol.tpr -f ecce_traj_new.xtc -pbc mol -ur compact -o ecce_traj_new.pdb || { rm -f ecce_traj_new.xtc ecce_traj_new.pdb; return 1; }\n'
            retval += "    nfr=`grep -c '^ENDMDL' ecce_traj_new.pdb`\n"
            retval += r"""    awk -v nfr="$nfr" 'BEGIN{n=0; k=int((nfr+99)/100); if(k<1)k=1} /^(ATOM|HETATM)/{ if(n==0){f++} n++; e=substr($0,77,2); gsub(/ /,"",e); if(e==""){e=substr($0,13,2); gsub(/[^A-Za-z]/,"",e); e=substr(e,1,1)} buf=buf sprintf("%s %.3f %.3f %.3f\n",e,substr($0,31,8)+0,substr($0,39,8)+0,substr($0,47,8)+0)} /^CRYST1/{box=sprintf("ECCE-TRAJ box %.3f %.3f %.3f %.2f %.2f %.2f\n",substr($0,7,9)+0,substr($0,16,9)+0,substr($0,25,9)+0,substr($0,34,7)+0,substr($0,41,7)+0,substr($0,48,7)+0)} /^ENDMDL/{ if((f-1)%k==0||f==nfr) printf "ECCE-TRAJ frame %d atoms %d\n%s%sECCE-TRAJ end\n",f,n,box,buf; n=0; buf=""; box=""}' ecce_traj_new.pdb > ecce-parse-traj.new
"""
            retval += '    mv ecce-parse-traj.new ecce-parse-traj.txt && mv ecce_traj_new.pdb ecce_traj.pdb\n'
            retval += '    rm -f ecce_traj_new.xtc ecce_traj_new.pdb\n'
            retval += '  }\n'
            retval += '  trajPid=\n'
            retval += '  me=$$\n'
            retval += '  ( while kill -0 $me 2>/dev/null; do sleep 30; ecceTraj > /dev/null 2>&1; done ) &\n'
            retval += '  trajPid=$!\n'
            run = self.t('mdrun $verbose -s topol.tpr -g @log@ -c @restart@ -e ener.edr -x traj.xtc', log=log, restart=restart)
            #  mdrun refuses to start when OMP_NUM_THREADS differs from -ntomp, and
            #  cluster environments often preset it (Kebnekaise sets 1).
            if mpi:
                retval += '  OMP_NUM_THREADS=1; export OMP_NUM_THREADS\n'
                retval += self.t('  mpirun -np @totalprocs@ "$gmx" @run@ -ntomp 1 >> @logfile@ 2>&1\n', run=run)
            else:
                retval += self.t('  OMP_NUM_THREADS=@totalprocs@; export OMP_NUM_THREADS\n')
                retval += self.t('  "$gmx" @run@ -ntmpi 1 -ntomp @totalprocs@ >> @logfile@ 2>&1\n', run=run)
            retval += '  mdrunStatus=$?\n'
            retval += '  kill $trajPid 2>/dev/null; wait $trajPid 2>/dev/null\n'
            retval += '  [ -n "$densPid" ] && { kill $densPid 2>/dev/null; wait $densPid 2>/dev/null; ecceDensity; }\n'
            retval += self.t('  rm -f @outFile@\n')
            retval += self.t('  cp @log@ @outFile@\n', log=log)
            #  Final frames, from the whole trajectory (ecceTraj is defined above).
            retval += self.t('  ecceTraj >> @logfile@ 2>&1\n')
            retval += self.gromacsMdAnalysis()
            #  A pulling run: coordinate and force joined, for gromacs.pull.
            retval += '  if [ -s pullx.xvg ] && [ -s pullf.xvg ]; then\n'
            retval += self.t("    grep -v '^[#@]' pullx.xvg | awk '{print $1, $2}' > ecce_pullx.tmp\n")
            retval += self.t("    grep -v '^[#@]' pullf.xvg | awk '{print $2}' > ecce_pullf.tmp\n")
            retval += '    paste -d\' \' ecce_pullx.tmp ecce_pullf.tmp | awk \'{print "ECCE-PULL " $0}\' > ecce-parse-pull.txt\n'
            retval += '    rm -f ecce_pullx.tmp ecce_pullf.tmp\n'
            retval += '  fi\n'
            retval += self.t('  @CC@ - The final structure as PDB: what the Builder shows.\n')
            #  In a triclinic box mdrun leaves the brick; the Builder draws the compact
            #  cell, so show the molecules wrapped into it.  The restart file is kept.
            retval += self.t('  view=@restart@\n', restart=restart)
            retval += self.t('  if [ "`sed -n \'$p\' @restart@ | wc -w`" -ge 9 ] && [ -s topol.tpr ] && echo System | "$gmx" trjconv -s topol.tpr -f @restart@ -o view.gro -pbc mol -ur compact >> @logfile@ 2>&1; then\n', restart=restart)
            retval += '    view=view.gro\n'
            retval += '  fi\n'
            #  Without a final structure mdrun failed; an editconf error would only
            #  bury mdrun's own message in the output.
            retval += self.t('  [ -s "$view" ] && "$gmx" editconf -f "$view" -o chemsys.pdb >> @logfile@ 2>&1\n')
            retval += '  ( exit $mdrunStatus )\n'
            retval += 'fi\n'
        return retval

    #  The Speed Distribution and Displacement panels read ecce-parse-md.txt
    #  (gromacs.md), which ECCE's mdanalysis program writes from the topology,
    #  the .xtc (displacements) and, when nstvout saved velocities, the .trr
    #  (speeds).  A run without velocities gets the record "none", so that its
    #  Speed panel says why it is empty.  The program is ECCE's own: on a host
    #  without ECCE (ECCE_MDANALYSIS, then ecce-mdanalysis on PATH) the step
    #  only logs a line.  Nothing here changes the job's exit status.
    def gromacsMdAnalysis(self):
        t = self.pathVar('mda', self.t('@ecceHome@/bin/mdanalysis'), 'ECCE_MDANALYSIS')
        t += r"""  ecceMdAnalysis() {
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
"""
        t = t.replace('@@IN@@', self.v['inFile'])
        t = t.replace('@@LOG@@', self.v['logfile'])
        return t

    def mopac(self):
        retval = ''
        mopac = self.config[self.v['lccode']]
        if not mopac:
            self.fail('Path for MOPAC not found', 2315)
        cmd = self.userCmd('mopaccommand')

        retval += self.pathVar('mopac', mopac, 'ECCE_MOPAC')
        retval += self.t('echo "Using MOPAC path: $mopac" >> @logfile@\n')

        if cmd:
            retval += self.t('@cmd@\n', cmd=cmd)
        else:
            base = self.v['inFile']
            base = re.sub(r'\.[^.]*$', '', base, flags=re.ASCII)
            retval += self.t('\n@CC@ - MOPAC writes @base@.out itself; expose it under the\n', base=base)
            retval += self.t('@CC@ - declared output name so live monitoring can follow it.\n')
            retval += self.t('if [ "@base@.out" != "@outFile@" ]; then\n', base=base)
            retval += self.t('  rm -f @outFile@\n')
            retval += self.t('  ln -s @base@.out @outFile@ 2>/dev/null || :\n', base=base)
            retval += 'fi\n'
            retval += self.t('"$mopac" @inFile@ >> @logfile@ 2>&1\n')
            retval += self.t('\n@CC@ - Now the run is finished, replace that symlink with a\n')
            retval += self.t('@CC@ - real copy. The symlink is only needed DURING the run,\n')
            retval += self.t('@CC@ - so live monitoring has the declared name to follow;\n')
            retval += self.t('@CC@ - afterwards ECCE uploads the declared output file to the\n')
            retval += self.t('@CC@ - data server, and a symlink does not survive that -- the\n')
            retval += self.t("@CC@ - job's Outputs/ collection came back with only\n")
            retval += self.t('@CC@ - eccejobstorelog in it while every regular file (the\n')
            retval += self.t('@CC@ - input) and all 12 parsed properties uploaded fine.\n')
            retval += self.t('if [ "@base@.out" != "@outFile@" ] && [ -e @base@.out ]; then\n', base=base)
            retval += self.t('  rm -f @outFile@\n')
            retval += self.t('  cp @base@.out @outFile@\n', base=base)
            retval += 'fi\n'
        return retval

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
    def xtb(self):
        retval = ''
        xtb = self.config[self.v['lccode']]
        if not xtb:
            self.fail('Path for xtb not found', 2367)
        cmd = self.userCmd('xtbcommand')

        retval += self.pathVar('xtb', xtb, 'ECCE_XTB')
        retval += self.t('echo "Using xtb path: $xtb" >> @logfile@\n')

        retval += self.t('\n@CC@ - Split the deck: options on line 1, xyz geometry below.\n')
        retval += self.t("xtbopts=`sed -n '1s/^[[:space:]]*xtb[[:space:]]*//p' @inFile@`\n")
        # An MD deck has an xtb control block ($md ... $end) below line 1.
        retval += 'rm -f xtb.md xtb.xyz\n'
        retval += 'awk \'NR==1 {next} inmd {print > "xtb.md"; if (/^[$]end/) inmd=0; next}\n'
        retval += self.t('  NR==2 && /^[$]md/ {inmd=1; print > "xtb.md"; next} {print > "xtb.xyz"}\' @inFile@\n')
        retval += self.t('OMP_NUM_THREADS=@totalprocs@,1; export OMP_NUM_THREADS\n')
        retval += self.t('MKL_NUM_THREADS=@totalprocs@; export MKL_NUM_THREADS\n')
        retval += 'OMP_STACKSIZE=${OMP_STACKSIZE:-1G}; export OMP_STACKSIZE\n'
        retval += 'ulimit -s unlimited 2>/dev/null || :\n'
        # Docking (aISS): the deck is blocks, receptor and ligand go to files of their
        # own, and the poses (receptor atoms then ligand atoms) are put back in the
        # calculation's atom order from the $order block.  Everything else is below.
        retval += 'case " $xtbopts" in *" dock "*) xtbDock=1 ;; *) xtbDock= ;; esac\n'
        retval += 'if [ -n "$xtbDock" ]; then\n'
        retval += '  xtbopts=${xtbopts#dock}\n'
        retval += '  rm -f dock.order receptor.xyz ligand.xyz best_after_gen.xyz optimized_structures.xyz final_structures.xyz final_opt.xyz dock.eint\n'
        retval += '  awk \'NR==1 {next} /^[$]order/ {o=1; next} /^[$]receptor/ {f="receptor.xyz"; next}\n'
        retval += '    /^[$]ligand/ {f="ligand.xyz"; next} /^[$]end/ {o=0; f=""; next}\n'
        retval += self.t('    o {print > "dock.order"; next} f {print > f}\' @inFile@\n')
        retval += self.t('  "$xtb" dock receptor.xyz ligand.xyz $xtbopts > @outFile@ 2>&1\n')
        retval += '  xtbStatus=$?\n'
        # final_structures.xyz holds the poses in ranked order, with the total energy
        # (Hartree) as the comment line; the interaction energies (kcal/mol) are only
        # in xtb's stdout table, one row per pose in the same order.  Older xtb wrote
        # optimized_structures.xyz or only best_after_gen.xyz.
        retval += '  dockPoses=final_structures.xyz\n'
        retval += '  if [ ! -s $dockPoses ]; then dockPoses=optimized_structures.xyz; fi\n'
        retval += '  if [ ! -s $dockPoses ]; then dockPoses=best_after_gen.xyz; fi\n'
        retval += self.t("  awk '/E_int [(]kcal/ {t=1; next} t && $1 ~ /^[0-9]+$/ && NF>=2 {print $2}' @outFile@ > dock.eint\n")
        retval += '  if [ -s $dockPoses ] && [ -s dock.order ]; then\n'
        retval += '    awk \'FILENAME=="dock.order" {for (i=1;i<=NF;i++) ord[++m]=$i; next}\n'
        retval += '      FILENAME=="dock.eint" {ei[++q]=$1; next}\n'
        retval += '      left==0 && NF==0 {next}\n'
        retval += '      left==0 {n=$1+0; left=n+2; f++; k=0; delete a; next}\n'
        retval += '      left==n+2 {e=""; if (match($0, /-?[0-9]+[.][0-9]+/)) e=substr($0, RSTART, RLENGTH)\n'
        retval += '        print "ECCE-XTB-FRAME " f " " n; if (f in ei) print "score: " ei[f] " energy: " e; left--; next}\n'
        retval += self.t('      {a[ord[++k]]=$0; left--; if (left==1) {left=0; for (i=1;i<=n;i++) print a[i]; print "ECCE-XTB-ENDFRAME"}}\' dock.order dock.eint $dockPoses >> @outFile@\n')
        retval += '  fi\n'
        retval += 'else\n'
        # GFN-FF has no orbitals, so it gets no --molden.
        retval += 'rm -f molden.input charges vibspectrum g98.out xtbopt.log xtb.trj\n'
        # "Conformer search (simple)": ai.xtb leaves --ecce-confsearch <settings> on
        # line 1; it is not an xtb option, so it goes to ecce-confsearch instead.
        retval += 'confopts=`echo "$xtbopts" | sed -n \'s/.*--ecce-confsearch \\([^ ]*\\).*/\\1/p\'`\n'
        retval += 'xtbopts=`echo "$xtbopts" | sed \'s/--ecce-confsearch [^ ]*//\'`\n'
        retval += 'case " $xtbopts " in *" --gfnff "*) ;; *) [ -n "$confopts" ] || xtbopts="$xtbopts --molden" ;; esac\n'

        if cmd:
            retval += self.t('@cmd@\n', cmd=cmd)
        else:
            retval += 'if [ -n "$confopts" ]; then\n'
            # The runner is written from here, so a cluster needs no ECCE installation.
            runner = self.t('@ecceHome@/scripts/ecce-confsearch')
            try:
                source = read(runner)
            except OSError as error:
                self.fail('Cannot read '+runner+': '+error.strerror, 2427, rc=error.errno or 255)
            if not source.endswith('\n'): source += '\n'
            retval += self.t("cat > ecce-confsearch.py <<'ECCE_CONFSEARCH_EOF'\n@source@ECCE_CONFSEARCH_EOF\n", source=source)
            retval += '  rm -rf confsearch_*\n'
            retval += '  csamples=; cseed=; cewin=; crmsd=\n'
            retval += '  eval `echo "$confopts" | sed \'s/,/ /g; s/\\([a-z]*\\)=\\([0-9.]*\\)/c\\1=\\2;/g\'`\n'
            retval += self.t('  python3 ecce-confsearch.py xtb.xyz --xtb "$xtb" --opts "$xtbopts" --samples $csamples --seed $cseed --ewin $cewin --rmsd $crmsd --procs @totalprocs@ > @outFile@ 2>&1\n')
            retval += 'else\n'
            retval += self.t('"$xtb" xtb.xyz $xtbopts > @outFile@ 2>&1\n')
            retval += 'fi\n'
        retval += 'xtbStatus=$?\n'
        retval += self.t('\n@CC@ - Append the geometries for the parser.\n')
        # An MD run's trajectory is xtb.trj; its frames are dump fs apart, the
        # first being the start geometry, so each gets its time (ps) in the comment.
        retval += 'xtbDump=\n'
        retval += "if [ -s xtb.trj ]; then xtbTraj=xtb.trj; xtbDump=`sed -n 's/^[[:space:]]*dump=\\([0-9.]*\\).*/\\1/p' xtb.md`;\n"
        retval += 'elif [ -n "$confopts" ]; then xtbTraj=/dev/null;\n'
        retval += 'elif [ -s xtbopt.log ]; then xtbTraj=xtbopt.log; else xtbTraj=xtb.xyz; fi\n'
        retval += 'awk -v dump="$xtbDump" \'BEGIN{left=0;f=0} left==0 && NF==0 {next}\n'
        retval += '  left==0 {n=$1; left=n+1; f++; print "ECCE-XTB-FRAME " f " " n; next}\n'
        retval += self.t('  {if (dump != "" && left==n+1) printf "time: %.6f ", (f-1)*dump/1000; print; left--; if (left==0) print "ECCE-XTB-ENDFRAME"}\' $xtbTraj >> @outFile@\n')
        retval += 'if [ -s molden.input ]; then\n'
        retval += self.t('  echo ECCE-XTB-MOLDEN >> @outFile@\n')
        retval += self.t('  cat molden.input >> @outFile@\n')
        retval += self.t('  echo ECCE-XTB-ENDMOLDEN >> @outFile@\n')
        retval += 'fi\n'
        # Atomic charges, and for a frequency run the spectrum and normal modes.
        retval += 'for f in charges:CHARGES vibspectrum:VIBSPECTRUM g98.out:G98; do\n'
        retval += '  if [ -s ${f%%:*} ]; then\n'
        retval += self.t('    echo ECCE-XTB-${f##*:} >> @outFile@\n')
        retval += self.t('    cat ${f%%:*} >> @outFile@\n')
        retval += self.t('    echo ECCE-XTB-END${f##*:} >> @outFile@\n')
        retval += '  fi\n'
        retval += 'done\n'
        retval += 'fi\n'
        retval += '(exit $xtbStatus)\n'
        return retval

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
    def crest(self):
        retval = ''
        crest = self.config[self.v['lccode']]
        if not crest:
            self.fail('Path for crest not found', 2487)
        xtb = self.config['xtb']
        if not xtb:
            self.fail('CREST needs the xTB program: register xTB on this machine too', 2489)
        cmd = self.userCmd('crestcommand')

        retval += self.pathVar('crest', crest, 'ECCE_CREST')
        retval += self.pathVar('xtb', xtb, 'ECCE_XTB')
        retval += self.t('echo "Using crest path: $crest, xtb path: $xtb" >> @logfile@\n')

        retval += self.t('\n@CC@ - Split the deck: options on line 1, xyz geometry below.\n')
        retval += self.t("crestopts=`sed -n '1s/^[[:space:]]*crest[[:space:]]*//p' @inFile@`\n")
        # A solvation-shell deck has the solvent molecule ($solvent ... $end) below line 1.
        retval += 'rm -f crest.xyz solvent.xyz\n'
        retval += "awk 'NR==1 {next} insolv {if (/^[$]end/) {insolv=0} else {sx[++ns]=$0}; next}\n"
        retval += '  NR==2 && /^[$]solvent/ {insolv=1; next} {print > "crest.xyz"}\n'
        retval += self.t('  END {if (ns) {print ns > "solvent.xyz"; print "solvent" > "solvent.xyz"; for (i=1;i<=ns;i++) print sx[i] > "solvent.xyz"}}\' @inFile@\n')
        retval += self.t('OMP_NUM_THREADS=@totalprocs@,1; export OMP_NUM_THREADS\n')
        retval += self.t('MKL_NUM_THREADS=@totalprocs@; export MKL_NUM_THREADS\n')
        retval += 'OMP_STACKSIZE=${OMP_STACKSIZE:-1G}; export OMP_STACKSIZE\n'
        retval += 'ulimit -s unlimited 2>/dev/null || :\n'
        retval += 'rm -rf crest_conformers.xyz crest_best.xyz protonated.xyz tautomers.xyz cluster.xyz ecce_cluster.xyz final_ensemble.xyz ensemble grow\n'

        if cmd:
            retval += self.t('@cmd@\n', cmd=cmd)
        else:
            retval += self.t('"$crest" crest.xyz $crestopts --xnam "$xtb" -T @totalprocs@ > @outFile@ 2>&1\n')
        retval += 'crestStatus=$?\n'
        retval += self.t('\n@CC@ - Append the ensemble for the parser.\n')
        # Which file holds the result depends on the run type.  The QCG names are
        # CREST's own (checked on a real run).
        retval += 'case " $crestopts " in\n'
        retval += '  *" --protonate "*) crestEns=protonated.xyz ;;\n'
        retval += '  *" --tautomerize "*) crestEns=tautomers.xyz ;;\n'
        retval += '  *" --qcg "*) crestEns=\n'
        retval += '    for f in ensemble/final_ensemble.xyz final_ensemble.xyz cluster.xyz grow/cluster.xyz; do\n'
        retval += '      if [ -z "$crestEns" ] && [ -s $f ]; then crestEns=$f; fi; done\n'
        # Without --ensemble the result is the grown cluster, whose comment line is
        # empty; its energy is the last row of grow/qcg_energy.dat (column 2, Eh).
        retval += '    case "$crestEns" in *cluster.xyz)\n'
        retval += "      qe=`awk 'NF>=2 {e=$2} END {print e}' grow/qcg_energy.dat 2>/dev/null`\n"
        retval += '      if [ -n "$qe" ]; then\n'
        retval += '        awk -v e="$qe" \'NR==2 {print e; next} {print}\' "$crestEns" > ecce_cluster.xyz && crestEns=ecce_cluster.xyz\n'
        retval += '      fi ;; esac ;;\n'
        retval += '  *) crestEns=crest_conformers.xyz ;;\n'
        retval += 'esac\n'
        retval += 'if [ -n "$crestEns" ] && [ -s "$crestEns" ]; then\n'
        retval += "  awk 'NF==0 {next}\n"
        retval += '    left==0 {n=$1; left=n+1; f++; nat[f]=n; e[f]=$0; next}\n'
        retval += '    left==n+1 {en[f]=$1; left--; next}\n'
        retval += '    {a[f]=a[f] $0 "\\n"; left--}\n'
        retval += '    END {m=en[1]; for (i=2;i<=f;i++) if (en[i]<m) m=en[i];\n'
        retval += '      for (i=1;i<=f;i++) {print "ECCE-CREST-FRAME " i " " nat[i];\n'
        retval += '        printf "energy: %s relative: %.4f\\n", en[i], (en[i]-m)*627.5094740631;\n'
        retval += self.t('        printf "%s", a[i]; print "ECCE-CREST-ENDFRAME"}}\' "$crestEns" >> @outFile@\n')
        retval += 'fi\n'
        # The input molecule, for the parser's comparison of its bonding with the result's (#831).
        retval += 'if [ -s crest.xyz ]; then\n'
        retval += self.t('  echo ECCE-CREST-INPUT >> @outFile@\n')
        retval += self.t('  cat crest.xyz >> @outFile@\n')
        retval += self.t('  echo ECCE-CREST-ENDINPUT >> @outFile@\n')
        retval += 'fi\n'
        retval += 'if [ -s crest_best.xyz ]; then\n'
        retval += self.t('  echo ECCE-CREST-BEST >> @outFile@\n')
        retval += self.t('  cat crest_best.xyz >> @outFile@\n')
        retval += self.t('  echo ECCE-CREST-ENDBEST >> @outFile@\n')
        retval += 'fi\n'
        retval += '(exit $crestStatus)\n'
        return retval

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
    def vina(self):
        retval = ''
        vina = self.config[self.v['lccode']]
        if not vina:
            self.fail('Path for vina not found', 2579)
        cmd = self.userCmd('vinacommand')

        retval += self.pathVar('vina', vina, 'ECCE_VINA')
        retval += self.pathVar('pdbqt', self.t('@ecceHome@/bin/ecce-pdbqt'), 'ECCE_PDBQT')
        retval += self.t('echo "Using vina path: $vina, ecce-pdbqt path: $pdbqt" >> @logfile@\n')

        retval += self.t('\n@CC@ - The structure (auxiliary input vina.vinafrag; a deck made before it\n')
        retval += self.t('@CC@ - existed carries it between #| BEGIN-FRAG/END-FRAG) and the atom lists.\n')
        retval += 'rm -f vina.frag vina.ecceprep receptor.pdbqt ligand.pdbqt ligand.map poses.pdbqt vina.prep.log\n'
        retval += 'if [ -s vina.vinafrag ]; then cp vina.vinafrag vina.frag; else\n'
        retval += self.t('awk \'/^#\\| END-FRAG/ {f=0} f {sub(/^#\\| ?/, ""); print} /^#\\| BEGIN-FRAG/ {f=1}\' @inFile@ > vina.frag\n')
        retval += 'fi\n'
        retval += self.t('awk \'/^#\\| (LIGAND_ATOMS|RECEPTOR_ATOMS|FLEXIBLE_AMIDES)=/ {sub(/^#\\| /, ""); print}\' @inFile@ > vina.ecceprep\n')
        retval += "LIGAND_ATOMS=`sed -n 's/^LIGAND_ATOMS=//p' vina.ecceprep`\n"
        retval += "RECEPTOR_ATOMS=`sed -n 's/^RECEPTOR_ATOMS=//p' vina.ecceprep`\n"
        retval += "FLEXIBLE_AMIDES=`sed -n 's/^FLEXIBLE_AMIDES=//p' vina.ecceprep`\n"
        retval += 'flexopt=\n'
        retval += 'if [ "$FLEXIBLE_AMIDES" = 1 ]; then flexopt=--flexible-amides; fi\n'

        retval += self.t('\n@CC@ - PDBQT preparation.\n')
        retval += 'vinaStatus=0\n'
        retval += '"$pdbqt" --frag vina.frag --atoms "$RECEPTOR_ATOMS" --as receptor -o receptor.pdbqt > vina.prep.log 2>&1 || vinaStatus=1\n'
        retval += 'if [ $vinaStatus = 0 ]; then\n'
        retval += '  "$pdbqt" --frag vina.frag --atoms "$LIGAND_ATOMS" --as ligand $flexopt --map ligand.map -o ligand.pdbqt >> vina.prep.log 2>&1 || vinaStatus=1\n'
        retval += 'fi\n'
        retval += self.t('cat vina.prep.log > @outFile@\n')
        retval += 'if [ $vinaStatus != 0 ]; then\n'
        retval += self.t('  echo "ecce-pdbqt failed: the receptor or ligand could not be prepared" >> @outFile@\n')
        retval += 'else\n'

        # Vina 1.1 rejects an unknown config key: warn and fall back to its only
        # scoring function rather than fail the job.
        retval += self.t('  if grep -q \'^scoring\' @inFile@ && ! "$vina" --help 2>&1 | grep -q -- \'--scoring\'; then\n')
        retval += self.t('    echo "ECCE warning: this Vina has no --scoring option (Vina 1.2 or later); scoring with vina" >> @outFile@\n')
        retval += self.t("    grep -v '^scoring' @inFile@ > @inFile@.tmp && mv @inFile@.tmp @inFile@\n")
        retval += '  fi\n'
        if cmd:
            retval += self.t('@cmd@\n', cmd=cmd)
        else:
            retval += self.t('"$vina" --config @inFile@ --cpu @totalprocs@ --out poses.pdbqt >> @outFile@ 2>&1\n')
        retval += 'vinaStatus=$?\n'
        retval += 'fi\n'

        # Vina prints neither num_modes nor energy_range; the plain "key = value"
        # lines (not the #| structure) let vina.expt recover the run's settings.
        retval += self.t("\n@CC@ - Echo the run's settings for the importer.\n")
        retval += self.t('echo ECCE-VINA-CONFIG >> @outFile@\n')
        retval += self.t("grep -E '^[a-z_]+ *=' @inFile@ >> @outFile@\n")
        retval += self.t('echo ECCE-VINA-ENDCONFIG >> @outFile@\n')

        retval += self.t('\n@CC@ - Append the poses for the parser.\n')
        retval += 'if [ $vinaStatus = 0 ] && [ -s poses.pdbqt ] && [ -s ligand.map ]; then\n'
        retval += "cat > vina-frames.awk <<'ECCE_VINA_AWK_EOF'\n"
        retval += r"""# vina.ligatoms: the ligand atoms of the calculation, one per line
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
"""
        retval += 'ECCE_VINA_AWK_EOF\n'
        retval += 'echo "$LIGAND_ATOMS" | tr \',\' \'\\n\' | awk -F- \'NF == 2 { for (i = $1; i <= $2; i++) print i; next } { print }\' > vina.ligatoms\n'
        retval += self.t('awk -v ligfile=vina.ligatoms -f vina-frames.awk vina.frag ligand.map poses.pdbqt >> @outFile@\n')
        retval += 'fi\n'
        retval += '(exit $vinaStatus)\n'
        return retval

    ###########################################################################
    # ML potential (#728).  The CONFIG key "mlp" is the Python interpreter of the
    # environment that has ASE and the potential (mace-torch).  The runner,
    # scripts/ecce-mlp, is written into the run directory from here, so a cluster
    # needs no ECCE installation; the deck is the input file itself.
    ###########################################################################
    def mlp(self):
        retval = ''
        python = self.config[self.v['lccode']]
        if not python:
            self.fail('Path for the ML Potential Python not found', 2735)
        cmd = self.userCmd('mlpcommand')

        runner = self.t('@ecceHome@/scripts/ecce-mlp')
        try:
            source = read(runner)
        except OSError as error:
            self.fail('Cannot read '+runner+': '+error.strerror, 2739, rc=error.errno or 255)
        if not source.endswith('\n'): source += '\n'

        retval += self.pathVar('mlp', python, 'ECCE_MLP')
        retval += self.t('echo "Using python path: $mlp" >> @logfile@\n')
        retval += self.t('\n@CC@ - The runner, so a remote machine needs no ECCE installation.\n')
        retval += self.t("cat > ecce-mlp.py <<'ECCE_MLP_RUNNER_EOF'\n@source@ECCE_MLP_RUNNER_EOF\n", source=source)
        retval += self.t('OMP_NUM_THREADS=@totalprocs@; export OMP_NUM_THREADS\n')
        retval += self.t('MKL_NUM_THREADS=@totalprocs@; export MKL_NUM_THREADS\n')
        retval += 'rm -f ecce-mlp.extxyz\n'
        # ECCE's optimiser/dynamics driver, when this machine has it here; on a
        # cluster ecce-mlp-setup builds it into the environment instead.
        retval += self.t('ECCE_MLP_DRIVER=@ecceHome@/bin/ecce-mlp-driver; export ECCE_MLP_DRIVER\n')
        if cmd:
            retval += self.t('@cmd@\n', cmd=cmd)
        else:
            retval += self.t('"$mlp" ecce-mlp.py @inFile@ > @outFile@ 2>&1\n')
        return retval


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
    def quantumespresso(self):
        pw = self.config[self.v['lccode']]
        if pw == '':
            self.fail('Path for Quantum ESPRESSO not found', 2800)
        cmd = self.userCmd('quantumespressocommand')
        retval = self.pathVar('pw', pw, 'ECCE_PWSCF')
        retval += self.t('echo "Using Quantum ESPRESSO path: $pw" >> @logfile@\n')
        # ai.qe writes the client's pseudopotential folder into pseudo_dir; on a
        # cluster the same files live elsewhere, named by the code's
        # ESPRESSO_PSEUDO setting, which then wins.
        retval += self.t("if [ -n \"${ESPRESSO_PSEUDO:-}\" ]; then\n"
                         "  sed \"s|^[[:space:]]*pseudo_dir[[:space:]]*=.*|  pseudo_dir = '$ESPRESSO_PSEUDO/'|\" "
                         "@inFile@ > @inFile@.ecce && mv @inFile@.ecce @inFile@\n"
                         "  echo \"pseudo_dir set to $ESPRESSO_PSEUDO\" >> @logfile@\nfi\n")
        # Read the staged deck after launchpp has resolved its scratch directory.
        # Archive members have fixed names: never extract paths supplied by a tar.
        retval += 'qeInput='+self.shWord(self.v['inFile'])+'\n'
        retval += QE_RESTART
        if cmd != '':
            retval += cmd+'\n'
        elif number(pstr(self.v['totalprocs'])) <= 1:
            retval += self.t('"$pw" -in @inFile@ > @outFile@ 2>&1\n')
        else:
            retval += self.t('\n@CC@ - pw.x is a plain MPI program; mpirun wraps it.\n'
                             'mpirun -np @totalprocs@ "$pw" -in @inFile@ > @outFile@ 2>&1 < /dev/null\n')
        return retval+QE_SAVE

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
    def cp2k(self):
        cp2k = self.config[self.v['lccode']]
        if cp2k == '':
            self.fail('Path for CP2K not found', 2876)
        cmd = self.userCmd('cp2kcommand')
        # Threads need the OpenMP build; swap the MPI-only suffix.
        if number(pstr(self.v['threads'])) > 1:
            cp2k = re.sub(r'\.popt$', '.psmp', cp2k)
        retval = self.pathVar('cp2k', cp2k, 'ECCE_CP2K')
        retval += self.t('echo "Using CP2K path: $cp2k" >> @logfile@\n')
        if cmd != '':
            retval += cmd+'\n'
        elif number(pstr(self.v['mpiRanks'])) <= 1 and number(pstr(self.v['threads'])) <= 1:
            retval += self.t('"$cp2k" -i @inFile@ > @outFile@ 2>&1\n')
        else:
            retval += self.t('\n@CC@ - a threads-only build (ssmp, sopt) runs once with\n'
                             '@CC@ - @totalprocs@ threads; an MPI build is wrapped in mpirun.\n'
                             'case "$cp2k" in\n'
                             '  *.ssmp|*.sopt)\n'
                             '    OMP_NUM_THREADS=@totalprocs@; export OMP_NUM_THREADS\n'
                             '    "$cp2k" -i @inFile@ > @outFile@ 2>&1 ;;\n'
                             '  *)\n'
                             '    OMP_NUM_THREADS=${OMP_NUM_THREADS:-1}; export OMP_NUM_THREADS\n'
                             '    mpirun -np @mpiRanks@ "$cp2k" -i @inFile@ > @outFile@ 2>&1 < /dev/null ;;\n'
                             'esac\n')
        return retval

    def gamessuk(self):
        gamessuk = self.config[self.v['lccode']]
        if gamessuk == '':
            self.fail('Path for GAMESS-UK not found', 2910)
        cmd = self.userCmd('gamess-ukcommand')
        # The environment must still allow the user to override the path.
        retval = self.pathVar('gamessuk', gamessuk, 'ECCE_GAMESSUK')
        retval += self.t('echo "Using GAMESS-UK path: $gamessuk" >> @logfile@\n')
        if cmd != '':
            retval += cmd+'\n'
        elif number(pstr(self.v['totalprocs'])) <= 1:
            retval += self.t('"$gamessuk" @inFile@ > @outFile@ 2>&1\n')
        return retval

    ###########################################################################
    # Description
    #   GAMESS
    ###########################################################################
    def gamessus(self):
        gamess = self.config[self.v['lccode']]
        if gamess == '':
            self.fail('Path for GAMESS not found', 2936)
        cmd = self.userCmd('gamess-uscommand')
        # The environment must still allow the user to override the path.
        retval = self.pathVar('gamess', gamess, 'ECCE_GAMESS')
        retval += self.t('echo "Using gamess path: $gamess" >> @logfile@\n')
        if cmd != '':
            retval += cmd+'\n'
        elif number(pstr(self.v['totalprocs'])) <= 1:
            retval += self.t('"$gamess" @inFile@ > @outFile@ 2>&1\n')
        return retval

    def ionAwk(self):
        from gmx_ions import FAMILIES
        setup = ''
        for family in FAMILIES:
            setup += '  if (!done && ff ~ /'+family['re']+'/) { done = 1\n'
            for element, name in sorted(family['ions'].items()):
                setup += '    ion["'+element+'"] = "'+name+'"\n'
            setup += '  }\n'
        return r"""function trim(s) { gsub(/^[ \t]+|[ \t]+$/, "", s); return s }
BEGIN {
  sub(/\.ff$/, "", ff)
@@SETUP@@}
{ line[NR] = $0 }
/^(ATOM  |HETATM)/ { count[substr($0, 18, 10)]++ }
END {
  for (i = 1; i <= NR; i++) {
    l = line[i]
    if (l ~ /^(ATOM  |HETATM)/ && count[substr(l, 18, 10)] == 1) {
      res = trim(substr(l, 18, 3))
      el = toupper(trim(length(l) > 76 ? substr(l, 77, 2) : ""))
      if (el in ion && (res == "" || res == "UNK" || res == ion[el])) {
        nm = ion[el]
        an = (length(el) > 1) ? sprintf("%-4s", nm) : sprintf(" %-3s", nm)
        l = substr(l, 1, 12) an substr(l, 17, 1) sprintf("%-3s", nm) substr(l, 21)
        if (res != nm) print "ECCE-PREPARE ion " el ": residue " (res == "" ? "(none)" : res) " -> " nm > "/dev/stderr"
      }
    }
    print l
  }
}
""".replace('@@SETUP@@', setup)

    def warnAwk(self):
        from grompp_warn import TABLE, CHARGE_LIMIT
        setup = ''
        for entry in TABLE:
            test = 't ~ /'+entry['re']+'/'
            if entry.get('charge'):
                test += ' && (marked == 1 || (q != "" && q < '+pstr(CHARGE_LIMIT)+'))'
            setup += '    if ('+test+') h = 1\n'
        return r"""function push() { if (inw) { n++; txt[n] = cur }; inw = 0; cur = "" }
/^WARNING [0-9]+( \[.*\])?:[ \t]*$/ { push(); inw = 1; next }
inw && /^[ \t]+[^ \t]/ { l = $0; sub(/^[ \t]+/, "", l); cur = (cur == "" ? l : cur " " l); next }
{ push() }
/System has non-zero total charge:/ { q = $NF + 0; if (q < 0) q = -q }
END {
  push()
  for (i = 1; i <= n; i++) {
    t = txt[i]; h = 0
@@CONDS@@    if (h) nh++; else ns++
    line[i] = (h ? "harmless: " : "stopping: ") t
  }
  print "harmless " nh + 0
  print "stopping " ns + 0
  for (i = 1; i <= n; i++) print line[i]
}
""".replace('@@CONDS@@', setup)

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
            if fct not in ('gaussian98','gaussian16','gaussian09','gaussian03','nwchem','nwchemmd','orca','ecceqm','gromacs','mopac','xtb','crest','vina','mlp','quantumespresso','cp2k','gamessuk','gamessus'):
                # Unregistered code names retain the original dispatch diagnostic.
                self.fail('Missing function '+fct+' because Undefined subroutine &main::'+fct+' called at (eval 5) line 1.\n')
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
            self.fail(r"""The job script would contain csh syntax, which ECCE no longer runs (job scripts are POSIX sh, #!/bin/sh).
Fix these entries (line numbers count within the entry) in the config file that defines them, one of those listed below; see GETTING_STARTED.md, "Job scripts are POSIX sh".  ecce-csh2sh --check (--user or --siteconfig) lists them with the file and line, and ecce-csh2sh --convert rewrites what can be rewritten:
"""+''.join(self.errors)+'Config files read: '+', '.join(self.files)+'\n')
        write(self.v['submitFile'],self.addModulePrologue(read(self.v['submitFile'])))
        subprocess.run(('chmod 744 '+self.v['submitFile']).encode('latin-1'), shell=True, stdout=subprocess.PIPE)

    def emit(self, text):
        self.output.write(text.encode('latin-1'))
        self.output.flush()


if __name__ == '__main__':
    Gensub().main(sys.argv[1:])
