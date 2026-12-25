#!/usr/bin/env python3
"""Replay staged job generators against byte goldens from the original Perl.

--capture DIR retains both runs for cmp/sha256sum. --record regenerates the
JSON using the frozen original Perl; it never learns from the Python.
"""
import re
import argparse
import ast
from concurrent.futures import ProcessPoolExecutor
import base64
import json
import hashlib
import os
import shutil
from pathlib import Path
import subprocess
import sys
import tempfile
import time

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO/'scripts/parsers'))
import gmx_protein
GOLDEN = Path(__file__).with_name('gensub_stage_a.json')
ORACLE_BLOB = 'e85d2a25412f30553166795ed589b78367918c8b'
ORACLE = Path(__file__).resolve().with_name('gensub.original.pl')
STAGE_C_CODES = ('QuantumESPRESSO', 'CP2K', 'GAMESS-UK', 'GAMESS-US')
STAGE_B_CODES = ('GROMACS', 'MOPAC', 'xTB', 'CREST', 'Vina', 'MLP')
CODES = ('Gaussian-98', 'Gaussian-16', 'Gaussian-09', 'Gaussian-03',
         'NWChem', 'NWChemMD', 'ORCA', 'ECCE-QM')
# Where the Python generator is deliberately better than the Perl it was ported
# from. The oracle stays frozen and the goldens stay pure Perl output, so each
# improvement is declared here as a byte patch applied to the golden at compare
# time; every other byte is still compared. An entry that no longer matches
# anything fails the run, so a reverted improvement cannot leave a stale rule.
# Each entry names the stage whose generators carry it, so running one stage
# does not report the other stages' entries as unmatched.
def gensub_constant(name):
    for node in ast.parse((REPO/'scripts/gensub').read_text(encoding='latin-1')).body:
        if isinstance(node, ast.Assign) and node.targets[0].id == name:
            return ast.literal_eval(node.value).encode('latin-1')
    raise RuntimeError(name+' not found in gensub')



def solvated_rule():
    """The rule for a structure that is solvated already, as gensub has it: its
    answers are tested in tests/gromacs_md/crystal_water_test.py."""
    text = (REPO / 'scripts/gensub').read_bytes()
    start = text.index(b'  # A structure solvated in the Builder (#1118)')
    ends = [text.find(mark, start) for mark in
            (b'  # A box of molecules is complete', b'  # A mineral typed with its water')]
    return text[start:min(e for e in ends if e > 0)]


DIVERGENCES = (
    # #868: the IRC end-point step runs on python3 3.6+ when the compute host
    # has it, else on the Perl original (both are written into the job script;
    # tests/parsers/ircend_parity_test.py compares them). %pal is stripped with
    # grep.
    ('A', b"cat > ecce_ircend.pl <<'ECCE_PERL_END'\n"+gensub_constant('IRC_PERL')+b'ECCE_PERL_END\n',
          b"cat > ecce_ircend.pl <<'ECCE_PERL_END'\n"+gensub_constant('IRC_PERL')+b'ECCE_PERL_END\n'
          b"cat > ecce_ircend.py <<'ECCE_PY_END'\n"+gensub_constant('IRC_PY')+b'ECCE_PY_END\n'
          b"if command -v python3 >/dev/null 2>&1 && python3 -c 'import sys; sys.exit(0 if sys.version_info >= (3, 6) else 1)' >/dev/null 2>&1; "
          b"then ircend='python3 ecce_ircend.py'; else ircend='perl ecce_ircend.pl'; fi\n"),
    ('A', b'&& perl ecce_ircend.pl', b'&& $ircend'),
    ('A', b'rm -f ecce_ircend.pl', b'rm -f ecce_ircend.pl ecce_ircend.py'),
    ('A', b"perl -i -ne 'print unless /^\\s*%pal\\b/i' input.inp\n",
          b"grep -viE '^[[:space:]]*%pal([^[:alnum:]_]|$)' input.inp > input.inp.nopal; mv input.inp.nopal input.inp\n"),
    # #1398: the marker has to start a line even when Vina's output was cut off
    # mid-line, or the importer loses the whole config block.
    ('B', b'echo ECCE-VINA-CONFIG >> ', b"printf '\\nECCE-VINA-CONFIG\\n' >> "),
    # #1446: a key repeated in vina.ecceprep means its last value, as in Verify.
    ('B', b"sed -n 's/^LIGAND_ATOMS=//p' vina.ecceprep`", b"sed -n 's/^LIGAND_ATOMS=//p' vina.ecceprep | tail -n 1`"),
    ('B', b"sed -n 's/^RECEPTOR_ATOMS=//p' vina.ecceprep`", b"sed -n 's/^RECEPTOR_ATOMS=//p' vina.ecceprep | tail -n 1`"),
    ('B', b"sed -n 's/^FLEXIBLE_AMIDES=//p' vina.ecceprep`", b"sed -n 's/^FLEXIBLE_AMIDES=//p' vina.ecceprep | tail -n 1`"),
    # #1449: a stored node count of 0 gets a message saying what to change, not
    # Perl's division error (matched in stderr too); stored launches of every
    # stage carry such counts.
    ('A', b'Illegal division by zero at gensub line 487.',
          b'Node count is 0: set Nodes to 1 or more at gensub line 487.'),
    ('B', b'Illegal division by zero at gensub line 487.',
          b'Node count is 0: set Nodes to 1 or more at gensub line 487.'),
    ('C', b'Illegal division by zero at gensub line 487.',
          b'Node count is 0: set Nodes to 1 or more at gensub line 487.'),
    # Crystal waters are kept and the rest of the box is filled.
    ('B', b'  echo SOL | "$gmx" genion -s ions.tpr', b'  echo SOL | "$gmx" genion $GENION_NDX -s ions.tpr'),
    ('B', b'GENION_CONC=""\n', b'GENION_CONC=""\nGENION_NDX=""\n'),
    ('B', b"  # Solvent placed in the Builder (#1118): its waters came through pdb2gmx\n  # as SOL; keep them and the structure's cell, and add no more.\n",
            b'  # Waters of the file came through pdb2gmx as SOL and are always kept.\n'
            b'  # The structure calls a water with four or five sites HO4 or HO5.\n'),
    ('B', b'substr($0, 6, 5) ~ /^(SOL|HOH|WAT) *$/', b'substr($0, 6, 5) ~ /^(SOL|HOH|WAT|HO4|HO5) *$/'),
    ('B', br'''  PREBOX=`tail -n 1 step1.gro | awk '{ print ($1 > 0 && $2 > 0 && $3 > 0) }'`
''', br'''  PREBOX=`tail -n 1 step1.gro | awk '{ print ($1 > 0 && $2 > 0 && $3 > 0) }'`
''' + solvated_rule()),
    # Ions after the waters of a merged system keep their own names.
    ('B', b'      # Unmerged', b''
            br'''      # With -merge all pdb2gmx counts the ions that follow the waters as SOL.
      if [ "$MERGE" = 1 ]; then
        awk 'NR == FNR { if (FNR > 2) { if (last != "" && substr(last, 1, 10) != key) {
                           key = substr(last, 1, 10); r = substr(key, 6); gsub(/ /, "", r)
                           name[++n] = r ~ /^(SOL|HOH|WAT|HO4|HO5)$/ ? "SOL" : r }
                         last = $0 }
                       next }
          /^\[/ { f = $0 ~ /molecules/ }
          f && $1 == "SOL" && $2 <= n { at = FNR; count = $2 }
          { line[FNR] = $0; end = FNR }
          END { for (i = 1; i <= end; i++) {
                  if (i != at) { print line[i]; continue }
                  for (j = n - count + 1; j <= n; j++) {
                    c++
                    if (j == n || name[j + 1] != name[j]) { printf "%-15s %8d\n", name[j], c; c = 0 } } } }' \
          step1.gro topol.top > topol.ions && mv topol.ions topol.top
      fi
      # Unmerged'''),
    # A box without a cell of its own is drawn round its atoms.
    ('B', b'''  elif [ "$SOURCE" = minff ]; then
    # z is the stacking''', b'''  elif [ -n "$EXTENT" ]; then
    prepRun "$gmx" editconf -f step1.gro -o step2.gro -c -bt triclinic $EXTENT || exit 1
    BOX=cell
  elif [ "$SOURCE" = minff ]; then
    # z is the stacking'''),
    ('B', b'[ "$PREBOX" = 1 ]; then', b'[ "$PREBOX" = 1 ] && [ -z "$EXTENT" ]; then'),
    ('B', b'    prepRun "$gmx" solvate -cp step2.gro -cs "$WBOX" -o step3.gro -p topol.top || exit 1\n',
            br'''    prepRun "$gmx" solvate -cp step2.gro -cs "$WBOX" -o step3.gro -p topol.top || exit 1
    if [ "$KEPT" -gt 0 ]; then
      # Ions replace added water only, never a water of the file.
      n=`sed -n 2p step2.gro | tr -d ' \r'`
      awk -v n="$n" 'BEGIN { print "[ SOL ]" } NR == 2 { t = $1 }
        END { for (i = n + 1; i <= t; i++) print i }' step3.gro > added.ndx
      GENION_NDX="-n added.ndx"
      awk -v n="$n" -v kept="$KEPT" 'NR > n + 2 && substr($0, 11, 5) ~ /^ *O/ { a++ }
        END { print "Water molecules: " kept " kept from the file, " a + 0 " added." }' step3.gro >> @@OUT@@
    fi
'''),
    # The summary counts the residues of every chain, not of the last one.
    ('B', br'''  resid=`sed -n 's/^Now there are \([0-9]*\) residues.*/\1/p' prep.pdb2gmx | tail -1`
''', br'''  # each chain has its own line; the waters' chains are no residues of the solute
  resid=`awk '/only water/ { wat[$1] = 1 } /^Processing chain [0-9]/ { cur = $3 }
    /^Now there are [0-9]+ residues/ && !(cur in wat) { n += $4 } END { if (n) print n }' prep.pdb2gmx`
'''),
    # Gaps, chains cut by the cell and what else pdb2gmx would get wrong unsaid.
    ('B', b'ECCE_AWK_END\nprepStep() {', b"ECCE_AWK_END\ncat > ecce_protein.awk << 'ECCE_AWK_END'\n"
          +gmx_protein.awk_program().encode()+b'ECCE_AWK_END\nprepStep() {'),
    # Alternate locations and models go before the ions are looked for.
    ('B', b"""      # a lone UNK atom that is an ion gets the force field's name for it
      awk -v ff="$FF" -f ecce_ions.awk "$pdb" > prep_in.pdb 2> prep.ions
""", br'''      # what it would get wrong without a word: gaps, a chain cut by the cell
      awk -v ff="$FF" -v merge="$MERGE" -f ecce_protein.awk "$pdb" > prep_prot.pdb 2> prep.protein
      cat prep.protein >> @@OUT@@
      # a lone UNK atom that is an ion gets the force field's name for it
      awk -v ff="$FF" -f ecce_ions.awk prep_prot.pdb > prep_in.pdb 2> prep.ions
'''),
    # gmx keeps 99 backups of an old output file, then refuses: no density after 33 min.
    ('B', b'cp ener.edr dens_tmp.edr && echo Density |', b'cp ener.edr dens_tmp.edr && rm -f dens_tmp.xvg && echo Density |'),
    ('B', b'{ line[NR] = $0 }\n/^(ATOM  |HETATM)/ { count[substr($0, 18, 10)]++ }\n',
          b'{ line[NR] = $0; key[NR] = np + 0 " " substr($0, 18, 10) }\n/^(TER|END)/ { np++ }\n'
          b'/^(ATOM  |HETATM)/ { count[key[NR]]++ }\n'),
    ('B', b'count[substr(l, 18, 10)] == 1', b'count[key[i]] == 1'),
    ('B', b'      cp prep.step prep.pdb2gmx\n',
            b'      cp prep.step prep.pdb2gmx\n      awk -f ecce_protein.awk part=long prep.pdb2gmx 2>> @@OUT@@\n'),
)


def encoded(data):
    return base64.b64encode(data).decode('ascii')


def diverged(case, want, applied):
    """Apply the declared improvements to one golden case. Only the entries of
    that case's own stage are tried, so a rule cannot patch -- or be counted as
    matched by -- a stage whose generator does not carry it."""
    files = {}
    for name, (data, mode) in want['files'].items():
        raw = base64.b64decode(data)
        out = re.search(rb'^: > (.*)$', raw, re.M)
        for index, (stage, before, after) in enumerate(DIVERGENCES):
            if out:                           # a Prepare job's output file, named by the case
                before, after = (t.replace(b'@@OUT@@', out[1]) for t in (before, after))
            if stage == case['stage'] and before in raw:
                raw = raw.replace(before, after)
                applied.add(index)
        files[name] = [encoded(raw), mode]
    stderr = base64.b64decode(want['stderr'])
    for index, (stage, before, after) in enumerate(DIVERGENCES):
        if stage == case['stage'] and before in stderr:
            stderr = stderr.replace(before, after)
            applied.add(index)
    return dict(want, files=files, stderr=encoded(stderr))


def fixtures(directory, named=None):
    """Files under directory, skipping anything hidden: a left-over gitignored
    run directory or editor scratch file must not join the inventory and fail
    every run before a case has run. `named` keeps one hidden file name, for
    the .ecce-meta scan."""
    for path in sorted(directory.rglob('*')):
        parts = path.relative_to(directory).parts
        if any(part.startswith('.') for part in parts[:-1]):
            continue
        if parts[-1].startswith('.') and parts[-1] != named:
            continue
        yield path


def cases(stage='ABC'):
    result = []
    def add(name, code='NWChem', extra=(), config=b'', deck=b'', env=None, files=None, argv=None):
        params = ['-H host', '-Q Shell', '-c '+code, '-n 1', '-N 1', '-r /qtest/run',
                  '-i input.inp', '-o output.out', '-f submit__parity']+list(extra)
        case = dict(name=name, argv=argv if argv is not None else ['-v', '-p', 'params'],
                    params=('\n'.join(params)+'\n').encode('latin-1'),
                    config=config, deck=deck, env=env or {}, files=files or {}, stage='A')
        result.append(case)
        return case
    for code in CODES:
        for variant, extra, config, deck in [
            ('serial',[],b'',b''),
            ('mpi',['-n 8','-N 2','-q normal','-K 2'],b'',b'! IRC\n%pal nprocs 2 end\n'),
            ('scratch',['-n 3','-s ~/scratch dir'],b'',b''),
            ('nqs',['-Q NQS'],b'',b''),
            ('nqe',['-Q NQE'],b'',b''),
            ('command',[],(code+'Command { setenv CUSTOM raw\n}').encode('ascii'),b''),
            ('paths',[],(code+": /opt/Codes With 'Quote'/exe\n").encode('ascii'),b''),
            ('prepend-pal',['-n 4'],b'',b'! IRC\n* xyz 0 1\n'),
        ]:
            # NWChemMD's command/executable keys are NWChem's.
            if code == 'NWChemMD':
                config = config.replace(b'NWChemMD', b'NWChem')
            add(code+'-'+variant,code,extra,config,deck)
    for manager in ('Shell','Slurm','PBS','SGE','LSF','Moab','HTCondor','NQS','NQE','Maui','Silver'):
        for profile, extra in [('bare',[]),('basic',['-q debug','-a allocation','-m 2000','-x 10','-t 100','-T 26:02:03','-w 26:02']),('hybrid',['-n 7','-N 3','-K 2','-q debug','-R #SBATCH --extra=$account\\n# custom'])]:
            add('queue-'+manager+'-'+profile,extra=['-Q '+manager]+extra)
    for token in ('0','3x','\xc2\xa03','1.25','1e20','-2','NaN'):
        add('number-'+encoded(token.encode()).replace('/','_'),extra=['-n '+token,'-m '+token,'-K '+token])
    for text in (b'',b'\xff',b'\xc2\xa0value',b'3x',b'setup {\ntruncated',b'key value:with:colons\nkey: -\n',b'setup {\nline\rbare\vform\fend\n}\n'):
        for hook in ('','GENSUB_DUMP_CONFIG','GENSUB_EXPLAIN'):
            add('raw-%d-%s' % (len(result),hook),config=b'raw: '+text+b'\n',env={hook:'1'} if hook else {})
    for threads in ('0','bad','-2','1','02'):
        add('threads-'+threads,extra=['-K '+threads,'-n 5','-N 2'])
    for directory in ('/run/ordinary','~/space here',"/run/quote'here",'C:/Program Files/run'):
        add('directory-'+str(len(result)),extra=['-r '+directory])
    add('condor-private-tmp',extra=['-Q HTCondor','-r /tmp/run'])
    add('condor-allow-tmp',extra=['-Q HTCondor','-r /var/tmp/run'],config=b'condorAllowTmp: true\n')
    add('maui-scratch',extra=['-Q Maui','-s /scratch'])
    add('bundled-nwchem',config=b'NWChem: /codes/3rdparty/nwchem/bin/nwchem\n')
    add('ecceqm-fallback','ECCE-QM',config=b'ECCE-QM: -\n')
    add('modules',config=b'NWChemModules { alpha\n beta }\n')
    add('module-setup',config=b'setup {\nif true; then module load alpha; fi\n}\n')
    add('module-wrapup',config=b'wrapup { ml cleanup }\n')
    add('module-comment',config=b'setup { # module load ignored }\n')
    add('setup-wrapup',config=b'setup { setenv SITE yes }\nwrapup { exit (0) }\nNWChemEnvironment {\nPATH /code/bin\nVAR value extra\n}\nNWChemPrelimFilesToRemove: old*\nNWChemFilesToRemove: scratch*\n')
    add('specific-blocks',config=b'setup { false }\nNWChem_setup { echo $host $HOST $memory }\nwrapup { false }\nNWChem_wrapup { echo done }\n')
    add('loophole',config=b'NWChem_loophole { echo raw }\n')
    add('loophole-with-setup',config=b'setup { echo original }\nNWChem_loophole { echo raw }\n')
    for key in ('setup','wrapup','NWChemCommand','NWChem_setup','NWChem_wrapup','NWChem_loophole'):
        add('csh-'+key,config=(key+' {\nif ($bad) then\nendif\n}\n').encode())
    layered = {'site/submit.site': b'NWChem: /base/exe\nclear: keep\n',
               'site/Machines': b'host\thost\tVENDOR\tMODEL\tCPU\n',
               'site/CONFIG.VENDOR': b'dup: vendor\n', 'site/CONFIG.VENDOR.MODEL':b'dup: model\n',
               'site/CONFIG.VENDOR.MODEL.CPU':b'dup: cpu\n', 'site/CONFIG.host':b'dup: site\nclear: -\n',
               'user/.ECCE/CONFIG.host':b'dup: user\nempty: \n'}
    for hook in ('GENSUB_EXPLAIN','GENSUB_DUMP_CONFIG','GENSUB_ANNOTATE',''):
        add('layers-'+hook,env=dict(ECCE_SITECONFIG_DIRS='user/.ECCE:site:home/siteconfig', **({hook:'1'} if hook else {})),files=layered)
    add('layers-semicolon',env={'ECCE_SITECONFIG_DIRS':'user/.ECCE;site;home/siteconfig'},files=layered)
    add('user-machine',env={'GENSUB_EXPLAIN':'1'},files={'user/.ECCE/MyMachines':b'host\thost\tVENDOR\tUNSPECIFIED\tCPU\n','home/siteconfig/CONFIG.VENDOR':b'arch: user-machine\n'})
    add('drafts',env={'GENSUB_USER_CONFIG':'draft-user','GENSUB_SITE_CONFIG':'draft-site','GENSUB_EXPLAIN':'1'},files={'draft-user':b'NWChem: /user/exe\n','draft-site':b'NWChem: /site/exe\n'})
    add('annotated',env={'GENSUB_ANNOTATE':'1'},config=b'setup { echo before }\nNWChemCommand { echo command }\nwrapup { echo after }\nNWChemEnvironment { A value }\n')
    add('empty-argv',argv=[])
    add('help',argv=['-h'])
    add('unknown-option',argv=['-z'])
    add('missing-param',argv=['-p','absent'])
    add('empty-param',files={'params':b''})
    add('truncated-param',files={'params':b'-Q Shell\n-H host\n-c NWChem\n-r /run\n-i'})
    add('parameter-override',argv=['-c','wrong','-Q','Silver','-n','99','-p','params'])
    add('argv',argv=['-v','-Hhost','-QShell','-cNWChem','-n3','-N2','-m3x','-r/qtest/run','-iinput.inp','-ooutput.out','-fsubmit__parity'])
    add('byte-keys',config=b'\xc0: \xff\n\xdf: raw\n',env={'GENSUB_EXPLAIN':'1'})
    add('submit-name-spaces',extra=['-f submit file'])
    add('submit-name-raw-byte',extra=['-f submit-\xff'])
    add('submit-name-leading-tilde',extra=['-f submit__~/file'])
    for code in ('CP2K','QuantumESPRESSO','MOPAC','xTB','CREST','Vina','MLP'):
        key = (code.lower()+'_loophole').replace('-','')
        add('status-'+code,code,config=(key+' { echo placeholder }\n').encode())
    for code in CODES:
        key = 'NWChem' if code == 'NWChemMD' else code
        if code != 'ECCE-QM':
            add('missing-code-'+code,code,config=(key+': -\n').encode())
    add('missing-machines',files={'home/siteconfig/Machines':None})
    add('missing-version',files={'home/data/client/config/Version':None})
    add('missing-submit-parent',extra=['-f absent/submit__parity'])
    add('param-raw-byte',files={'params':b'-Q Shell\n-H host\n-c NWChem\n-r /run/\xff\n-i in\n-o out\n'})
    add('param-nbsp',extra=['-m \xc2\xa03','-n 3x'])
    add('trailing-cli-newline',argv=['-H','host','-Q','PBS','-c','NWChem','-K','2\n','-n','3','-r','/qtest/run','-i','input.inp','-o','output.out'])
    add('processor-file',files={'home/siteconfig/Machines':b'host\thost\tVENDOR\tMODEL\tCPU\tflags\n',
        'home/siteconfig/CONFIG.VENDOR.MODEL.CPU':b'cpu: matched\n'},env={'GENSUB_EXPLAIN':'1'})
    for code in ('ORCA','ECCE-QM'):
        add('counterpoise-'+code,code,deck=b'! HF\n# ecce-cp-points 2\n# ecce-run fragment-1\nfragment deck\n',extra=['-n 4'])
    # Stored examples deliberately scrub volatile launch resources to zero/empty.
    # Keep those values, and use the explicit zero-node case as an error input.
    stored = 0
    for meta in fixtures(REPO/'data/client/examples', '.ecce-meta'):
        if meta.name != '.ecce-meta':
            continue
        props = {}
        for line in meta.read_bytes().split(b'\n'):
            if b'\t\t' in line:
                key,value = line.split(b'\t\t',1)
                props[key.rsplit(b':',1)[-1].decode('latin-1')] = value.decode('latin-1')
        if 'launch_machine' not in props:
            continue
        stored += 1
        code = props.get('application')
        if code not in CODES:
            continue
        extra = []
        for key, opt in [('launch_machine','H'),('launch_queue','q'),('launch_nodes','N'),('launch_totalprocs','n'),('launch_threads','K'),('launch_maxmemory','m'),('launch_rundir','r'),('launch_scratchdir','s'),('launch_account','a')]:
            if key in props:
                extra.append('-'+opt+' '+props[key])
        add('stored-'+str(meta.relative_to(REPO)),code,extra)
        # Also exercise a launch after the Launcher applies its defaults.
        defaults = [line for line in extra if not line.startswith(('-n ', '-N ', '-K ', '-r '))]
        add('stored-defaults-'+str(meta.relative_to(REPO)),code,defaults)
    print('INPUTS stored launch records: %d; stage A: %d' % (stored,sum(c['name'].startswith('stored-data/') for c in result)))
    # Input bytes affect ORCA's own-pal test; the other stage A generators
    # leave input parsing to the engine. Replay every matching fixture deck.
    suffixes = {'.nw':'NWChem','.com':'Gaussian-16','.qmin':'ECCE-QM','.orca':'ORCA','.orcain':'ORCA'}
    real = 0
    for directory in ('tests','data/client/examples'):
        for path in fixtures(REPO/directory):
            if path.is_file() and (path.suffix in suffixes or (path.suffix == '.inp' and 'orca' in str(path).lower())):
                add('deck-'+str(path.relative_to(REPO)),suffixes.get(path.suffix,'ORCA'),deck=path.read_bytes())
                real += 1
    print('INPUTS fixture/example decks: %d' % real)
    # Stage A's frozen inventory stays separate so new fixtures cannot silently
    # replace its oracle. Stage B exercises only the newly ported dispatches.
    a_cases = result
    result = []
    def badd(name, code='GROMACS', **kwargs):
        c = add('B-'+name, code, **kwargs)
        c['stage'] = 'B'
        c['config'] = b''.join((key+': /codes/exe\n').encode() for key in STAGE_B_CODES)+c['config']
        return c
    for code in STAGE_B_CODES:
        for variant, extra, config in [
            ('serial', [], b''),
            ('mpi', ['-n 8','-N 2','-S system','-C task'], b''),
            ('command', [], (code+'Command { echo raw \xff }\n').encode('latin-1')),
            ('path', [], (code+": /opt/Codes With 'Quote'/exe\n").encode()),
            ('missing', [], (code+': -\n').encode()),
            ('raw', ['-i raw-\xff.in','-o output-\xff.out','-S sys-\xff','-C calc-\xff'], b''),
            ('nbsp', ['-n \xc2\xa03'], b''),
            ('numeric-prefix', ['-n 3x'], b''),
            ('extension', ['-i noextension','-o noextension'], b''),
            ('same-output', ['-i same.mop','-o same.out'], b''),
        ]:
            badd(code+'-'+variant,code,extra=extra,config=config)
        for label, deck in [('empty',b''),('byte',b'\xff'),('nbsp',b'\xc2\xa03'),('bad-number',b'3x'),('truncated',b'xtb\n$md\n')]:
            badd(code+'-input-'+label,code,deck=deck)
        for manager in ('Shell','Slurm','PBS','SGE','LSF','Moab','HTCondor','NQS','NQE','Maui','Silver'):
            badd(code+'-queue-'+manager,code,extra=['-Q '+manager,'-q debug','-a allocation','-m 2000','-n 8','-N 2','-K 2','-S system','-C task'])
        badd(code+'-modules',code,config=(code+'Modules { alpha\n beta }\n'+code+'Environment { RAW \xff }\n'+code+'_setup { echo before }\n'+code+'_wrapup { echo after }\n').encode('latin-1'))
    badd('gromacs-prepare',extra=['-i gromacs.gmxprep','-S system','-C prepare'])
    badd('gromacs-prepare-command',extra=['-i gromacs.gmxprep'],config=b'GROMACSCommand { echo override }\n')
    badd('gromacs-prepare-raw',extra=['-i raw-\xff.gmxprep','-o out-\xff','-S sys-\xff','-C calc-\xff'])
    for exe in ('/codes/gmx_mpi','/codes/gmx_mpi_d','/codes/gmx_mpi\n','/codes/gmx_mpi/sub/gmx'):
        badd('gromacs-exe-'+str(len(result)),config=('GROMACS: '+exe+'\n').encode())
    badd('crest-no-xtb','CREST',config=b'xTB: -\n')
    for code,runner in [('xTB','ecce-confsearch'),('MLP','ecce-mlp')]:
        for label,data in [('empty',b''),('no-lf',b'raw'),('raw',b'\xff\xc2\xa0raw\n'),('missing',None)]:
            badd(code+'-runner-'+label,code,files={'home/scripts/'+runner:data})
    for meta in fixtures(REPO/'data/client/examples', '.ecce-meta'):
        if meta.name != '.ecce-meta':
            continue
        props = {}
        for line in meta.read_bytes().split(b'\n'):
            if b'\t\t' in line:
                key,value=line.split(b'\t\t',1)
                props[key.rsplit(b':',1)[-1].decode('latin-1')]=value.decode('latin-1')
        code=props.get('application')
        if 'launch_machine' not in props or code not in STAGE_B_CODES:
            continue
        extra=[]
        for key,opt in [('launch_machine','H'),('launch_queue','q'),('launch_nodes','N'),('launch_totalprocs','n'),('launch_threads','K'),('launch_maxmemory','m'),('launch_rundir','r'),('launch_scratchdir','s'),('launch_account','a')]:
            if key in props: extra.append('-'+opt+' '+props[key])
        badd('stored-'+str(meta.relative_to(REPO)),code,extra=extra)
        badd('stored-defaults-'+str(meta.relative_to(REPO)),code,extra=[line for line in extra if not line.startswith(('-n ', '-N ', '-K ', '-r '))])
    print('INPUTS stage B stored launches: %d' % sum(c['name'].startswith('B-stored-data/') for c in result))
    suffixes={'.mdp':'GROMACS','.gmxprep':'GROMACS','.mop':'MOPAC','.xtbin':'xTB','.crestin':'CREST','.vinain':'Vina','.mlpin':'MLP'}
    for directory in ('tests','data/client/examples'):
        for path in fixtures(REPO/directory):
            if path.is_file() and path.suffix in suffixes:
                badd('deck-'+str(path.relative_to(REPO)),suffixes[path.suffix],deck=path.read_bytes(),extra=['-i input'+path.suffix,'-S system','-C task'],files={'input'+path.suffix:path.read_bytes()})
    print('INPUTS stage B fixture/example decks: %d' % sum(c['name'].startswith('B-deck-') for c in result))
    # Exercise the task editor's path through md.gmxtask and ai.gromacs rather
    # than substituting a hand-written .mdp for an umbrella window.
    for rate,init in [('0.01',''),('0','0.5000')]:
        model = ("<NWChemMDModel>\n<TaskType>ecceMdDynamics</TaskType>\n"
                 "<Interaction>\n<GmxGroups>Na = NA&#10;Cl = CL</GmxGroups>\n"
                 "<GmxPull>1</GmxPull>\n<GmxPullGroup1>Na</GmxPullGroup1>\n"
                 "<GmxPullGroup2>Cl</GmxPullGroup2>\n<GmxPullRate>"+rate+"</GmxPullRate>\n"
                 "<GmxPullK>6000</GmxPullK>\n<GmxPullInit>"+init+"</GmxPullInit>\n"
                 "</Interaction>\n<Dynamics>\n<DataSteps>5000</DataSteps>\n"
                 "<TimeStep>0.002</TimeStep>\n</Dynamics>\n</NWChemMDModel>\n").encode()
        with tempfile.TemporaryDirectory(prefix='.gensub-task-',dir=str(REPO)) as directory:
            env=dict(os.environ,HOME=directory,ECCE_REALUSERHOME=directory)
            proc=subprocess.run([str(REPO/'scripts/parsers/md.gmxtask')],input=model,
                                cwd=directory,env=env,stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=30)
        if proc.returncode or b'pull-coord1-rate' not in proc.stdout or (init and b'pull-coord1-init' not in proc.stdout):
            raise RuntimeError('md.gmxtask/ai.gromacs did not generate the umbrella deck: '+repr(proc.stderr))
        badd('umbrella-'+('window' if init else 'pull'),deck=proc.stdout,
             extra=['-i gromacs.mdp','-S ecceSession','-C ecceMdDynamics'],
             files={'gromacs.mdp':proc.stdout,'model.xml':model})
    print('INPUTS umbrella decks through md.gmxtask -> ai.gromacs: 2')

    b_cases = result
    result = []
    def cadd(name, code='QuantumESPRESSO', **kwargs):
        c = add('C-'+name, code, **kwargs)
        c['stage'] = 'C'
        c['config'] = b''.join((key+': /codes/exe\n').encode() for key in STAGE_C_CODES)+c['config']
        return c
    for code in STAGE_C_CODES:
        for variant, extra, config in [
            ('serial', [], b''),
            ('mpi', ['-n 8','-N 2'], b''),
            ('hybrid', ['-n 8','-N 2','-K 2'], b''),
            ('threads', ['-n 1','-K 4'], b''),
            ('command', [], (code+'Command { echo raw \xff }\n').encode('latin-1')),
            ('mpi-command', ['-n 8','-K 2'], (code+'Command { echo override }\n').encode()),
            ('path', [], (code+": /opt/Codes With 'Quote'/exe\n").encode()),
            ('missing', [], (code+': -\n').encode()),
            ('empty', [], (code+': \n').encode()),
            ('raw', ['-i raw-\xff.in','-o output-\xff.out'], b''),
            ('nbsp', ['-n \xc2\xa03'], b''),
            ('numeric-prefix', ['-n 3x'], b''),
            ('zero', ['-n 0'], b''),
            ('negative', ['-n -2'], b''),
            ('huge', ['-n 1e20'], b''),
            ('nan', ['-n NaN'], b''),
        ]:
            cadd(code+'-'+variant,code,extra=extra,config=config)
        for label, deck in [('empty',b''),('byte',b'\xff'),('nbsp',b'\xc2\xa03'),('bad-number',b'3x'),('truncated',b'&control\n prefix =')]:
            cadd(code+'-input-'+label,code,deck=deck)
        for manager in ('Shell','Slurm','PBS','SGE','LSF','Moab','HTCondor','NQS','NQE','Maui','Silver'):
            cadd(code+'-queue-'+manager,code,extra=['-Q '+manager,'-q debug','-a allocation','-m 2000','-n 8','-N 2','-K 2','-T 26:02:03','-w 26:02'])
        cadd(code+'-modules',code,config=(code+'Modules { alpha\n beta }\n'+code+'Environment { RAW \xff }\n'+code+'_setup { echo before }\n'+code+'_wrapup { echo after }\n').encode('latin-1'))
    for code in ('AMICA','Unknown'):
        cadd('unsupported-'+code,code,argv=['-p','params'])
    for suffix in ('popt','psmp','ssmp','sopt','popt\n'):
        for n,k in [('1','1'),('8','1'),('8','2'),('1','4')]:
            cadd('cp2k-suffix-'+repr(suffix)+'-'+n+'-'+k,'CP2K',extra=['-n '+n,'-K '+k],config=('CP2K: /codes/cp2k.'+suffix+'\n').encode())
    for path in ('ordinary.pwin', "quote'input.pwin", '~/input file.pwin', 'raw-\xff.pwin'):
        cadd('qe-input-'+str(len(result)),extra=['-i '+path])
    for meta in fixtures(REPO/'data/client/examples', '.ecce-meta'):
        if meta.name != '.ecce-meta':
            continue
        props = {}
        for line in meta.read_bytes().split(b'\n'):
            if b'\t\t' in line:
                key,value=line.split(b'\t\t',1)
                props[key.rsplit(b':',1)[-1].decode('latin-1')]=value.decode('latin-1')
        code=props.get('application')
        if 'launch_machine' not in props or code not in STAGE_C_CODES:
            continue
        extra=[]
        for key,opt in [('launch_machine','H'),('launch_queue','q'),('launch_nodes','N'),('launch_totalprocs','n'),('launch_threads','K'),('launch_maxmemory','m'),('launch_rundir','r'),('launch_scratchdir','s'),('launch_account','a')]:
            if key in props: extra.append('-'+opt+' '+props[key])
        cadd('stored-'+str(meta.relative_to(REPO)),code,extra=extra)
        cadd('stored-defaults-'+str(meta.relative_to(REPO)),code,extra=[line for line in extra if not line.startswith(('-n ', '-N ', '-K ', '-r '))])
    print('INPUTS stage C stored launches: %d' % sum(c['name'].startswith('C-stored-data/') for c in result))
    suffixes={'.pwin':'QuantumESPRESSO','.cp2kin':'CP2K','.gukin':'GAMESS-UK','.gmsin':'GAMESS-US'}
    for directory in ('tests','data/client/examples'):
        for path in fixtures(REPO/directory):
            #  qe-old came after the goldens; the script doesn't depend on its settings.
            if path.is_file() and path.suffix in suffixes and path.parent.name != 'qe-old':
                cadd('deck-'+str(path.relative_to(REPO)),suffixes[path.suffix],deck=path.read_bytes(),extra=['-i input'+path.suffix],files={'input'+path.suffix:path.read_bytes()})
    print('INPUTS stage C fixture/example decks: %d' % sum(c['name'].startswith('C-deck-') for c in result))

    return [c for c in a_cases+b_cases+result if c['stage'] in stage]


def snapshot(work):
    return {str(p.relative_to(work)): (p.read_bytes(),p.stat().st_mode & 0o777)
            for p in work.rglob('*') if p.is_file() and not p.is_symlink()}


def run(case, script, work, perl=False):
    work.mkdir(parents=True)
    files = {'home/siteconfig/Machines':b'host\thost\tUNSPECIFIED\tUNSPECIFIED\tUNSPECIFIED\n',
             'home/siteconfig/submit.site': (REPO/'siteconfig/submit.site').read_bytes(),
             'home/siteconfig/CONFIG.host': b''.join((c+': /codes/exe\n').encode() for c in CODES)+case['config'],
             'home/data/client/config/Version':b'9.parity\n',
             'params':case['params'], 'input.inp':case['deck'],
             'bin/date':b'#!/bin/sh\necho fixed-date\n'}
    if case['stage'] == 'B':
        for runner in ('ecce-confsearch','ecce-mlp'):
            files['home/scripts/'+runner]=(REPO/'scripts'/runner).read_bytes()
    files.update(case['files'])
    for name,data in files.items():
        if data is None:
            continue
        path = work/name
        path.parent.mkdir(parents=True,exist_ok=True)
        path.write_bytes(data)
    (work/'user/.ECCE').mkdir(parents=True,exist_ok=True)
    (work/'bin/date').chmod(0o755)
    (work/'gensub').symlink_to(script)
    before = snapshot(work)
    env = dict(os.environ)
    for name in list(env):
        if name.startswith(('ECCE_', 'GENSUB_')):
            del env[name]
    env.update(HOME=str(work/'user'),ECCE_HOME='home',ECCE_REALUSERHOME='user',LC_ALL='C',
               PATH=str(work/'bin')+os.pathsep+os.environ['PATH'])
    env.update(case['env'])
    env['PERL5LIB'] = str(REPO/'scripts')
    command = ['perl','gensub'] if perl or script == ORACLE else [sys.executable,'gensub']
    proc = subprocess.run(command+case['argv'], cwd=str(work),env=env,stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=30)
    after = snapshot(work)
    outputs = {name:[encoded(data),mode] for name,(data,mode) in after.items() if before.get(name)!=(data,mode)}
    deleted = sorted(set(before)-set(after))
    for name,data in [('stdout',proc.stdout),('stderr',proc.stderr),('rc',str(proc.returncode).encode()+b'\n')]:
        (work/name).write_bytes(data)
    return dict(rc=proc.returncode,stdout=encoded(proc.stdout),stderr=encoded(proc.stderr),files=outputs,deleted=deleted)


def replay(job):
    case, oracle_script, directory, capture = job
    base = Path(directory)
    if not capture:
        # Reuse each worker's directory; no files may leak between cases.
        base = base.parent/('worker-%d' % os.getpid())
        shutil.rmtree(str(base/'python'), ignore_errors=True)
    oracle = run(case, oracle_script, base/'perl', perl=True) if capture else None
    got = run(case, REPO/'scripts/gensub', base/'python')
    return oracle, got


def main():
    if os.name == 'nt':
        print('SKIP gensub parity uses POSIX shell fixtures and symlinks')
        return 77
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--stage',choices=['A','B','C','AB','ABC'],default='ABC')
    parser.add_argument('--record',action='store_true')
    parser.add_argument('--capture',type=Path)
    parser.add_argument('--golden',type=Path,default=None)
    parser.add_argument('--only',default='')
    args=parser.parse_args()
    if args.record and len(args.stage) != 1:
        raise RuntimeError('Record one stage at a time')
    golden = args.golden or GOLDEN.with_name('gensub_stage_'+args.stage.lower()+'.json')
    if args.record or args.capture:
        source = ORACLE.read_bytes()
        blob = hashlib.sha1(b'blob '+str(len(source)).encode()+b'\0'+source).hexdigest()
        if blob != ORACLE_BLOB:
            raise RuntimeError('Perl oracle is not the frozen origin/main blob: '+blob)
    if args.record and args.only and golden in [GOLDEN.with_name('gensub_stage_'+stage.lower()+'.json') for stage in 'ABC']:
        raise RuntimeError('A partial capture needs a separate --golden file')
    for stage, before, _ in DIVERGENCES:
        if stage not in ('A','B','C'):
            raise RuntimeError('A divergence names one stage A, B or C: '+repr(stage))
    started = time.monotonic()
    os.umask(0o022)
    allcases=[c for c in cases(args.stage) if args.only in c['name']]
    if not allcases:
        raise RuntimeError('No matching cases')
    if len({c['name'] for c in allcases}) != len(allcases):
        raise RuntimeError('Duplicate case names')
    expected={}
    if not args.record:
        if args.golden:
            expected.update(json.loads(golden.read_text()))
        else:
            for stage in args.stage:
                expected.update(json.loads(GOLDEN.with_name('gensub_stage_'+stage.lower()+'.json').read_text()))
    if not args.record and not args.only and set(expected) != {c['name'] for c in allcases}:
        raise RuntimeError('Golden cases do not match the nonempty input inventory')
    actual={}
    failures=[]
    applied=set()
    with tempfile.TemporaryDirectory(prefix='.gensub-parity-',dir=str(REPO)) as tmp:
        if args.capture:
            args.capture.mkdir(parents=True,exist_ok=True)
            base=Path(tempfile.mkdtemp(prefix='run-',dir=str(args.capture.resolve())))
            print('ARTIFACTS '+str(base))
            (base/'inventory.json').write_text(json.dumps({('%04d'%i):c['name'] for i,c in enumerate(allcases)},indent=2)+'\n')
        else:
            base=Path(tmp)
        if args.record or args.capture:
            # FindBin-relative helpers need the original script-directory layout.
            oracle_dir = base/'oracle'
            oracle_dir.mkdir()
            oracle_script = oracle_dir/'gensub'
            oracle_script.write_bytes(ORACLE.read_bytes())
            (oracle_dir/'parsers').symlink_to(REPO/'tests/gromacs_md/perl', target_is_directory=True)
            (oracle_dir/'CshToSh.pm').symlink_to(REPO/'tests/csh2sh/CshToSh.pm')
        jobs = [(case, oracle_script if args.record or args.capture else None,
                 str(base/('%04d'%i)), bool(args.record or args.capture))
                for i,case in enumerate(allcases)]
        with ProcessPoolExecutor(max_workers=3) as pool:
            results = list(pool.map(replay, jobs))
        for case,(oracle,got) in zip(allcases,results):
            want=oracle if args.record else expected.get(case['name'])
            if oracle is not None and not args.record and oracle != want:
                failures.append(case['name']+' ORACLE differs from frozen golden')
            # The golden written by --record stays pure Perl (actual[] below takes
            # the oracle itself); only the comparison sees the improvements.
            if want is not None:
                want=diverged(case,want,applied)
            if got != want:
                failures.append(case['name'])
                print('FAIL '+case['name'])
                if want and got['stderr']!=want['stderr']:
                    print('  stderr Perl: %r Python: %r' % (base64.b64decode(want['stderr']),base64.b64decode(got['stderr'])))
            if oracle is not None:
                actual[case['name']]=oracle
        if not args.record and not args.only:
            for index, (stage, before, _) in enumerate(DIVERGENCES):
                if stage in args.stage and index not in applied:
                    failures.append('declared divergence never matched: '+repr(before))
                    print('FAIL '+failures[-1])
        if failures:
            print('FAIL gensub stages %s:' % args.stage + ' %d/%d cases' % (len(failures),len(allcases)))
            return 1
        if args.record:
            golden.write_text(json.dumps(actual,sort_keys=True,indent=2)+'\n')
    print('REPLAY elapsed %.3f seconds (3 workers)' % (time.monotonic()-started))
    print('PASS gensub stages %s:' % args.stage + ' %d nonempty parity cases (rc, stdout, stderr, all changed/deleted files and modes)' % len(allcases))
    return 0


if __name__=='__main__':
    sys.exit(main())
