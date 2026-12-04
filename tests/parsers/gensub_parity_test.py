#!/usr/bin/env python3
"""Replay stage A job generators against byte goldens from the original Perl.

--capture DIR retains both runs for cmp/sha256sum. --record regenerates the
JSON using the unchanged scripts/gensub; it never learns from the Python.
"""
import argparse
import base64
import json
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile

REPO = Path(__file__).resolve().parents[2]
GOLDEN = Path(__file__).with_name('gensub_stage_a.json')
ORACLE_BLOB = 'e85d2a25412f30553166795ed589b78367918c8b'
CODES = ('Gaussian-98', 'Gaussian-16', 'Gaussian-09', 'Gaussian-03',
         'NWChem', 'NWChemMD', 'ORCA', 'ECCE-QM')


def encoded(data):
    return base64.b64encode(data).decode('ascii')


def cases():
    result = []
    def add(name, code='NWChem', extra=(), config=b'', deck=b'', env=None, files=None, argv=None):
        params = ['-H host', '-Q Shell', '-c '+code, '-n 1', '-N 1', '-r /qtest/run',
                  '-i input.inp', '-o output.out', '-f submit__parity']+list(extra)
        case = dict(name=name, argv=argv if argv is not None else ['-v', '-p', 'params'],
                    params=('\n'.join(params)+'\n').encode('latin-1'),
                    config=config, deck=deck, env=env or {}, files=files or {})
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
    for meta in sorted((REPO/'data/client/examples').rglob('.ecce-meta')):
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
        for path in sorted((REPO/directory).rglob('*')):
            if path.is_file() and (path.suffix in suffixes or (path.suffix == '.inp' and 'orca' in str(path).lower())):
                add('deck-'+str(path.relative_to(REPO)),suffixes.get(path.suffix,'ORCA'),deck=path.read_bytes())
                real += 1
    print('INPUTS fixture/example decks: %d' % real)
    return result


def snapshot(work):
    return {str(p.relative_to(work)): (p.read_bytes(),p.stat().st_mode & 0o777)
            for p in work.rglob('*') if p.is_file() and not p.is_symlink()}


def run(case, script, work):
    work.mkdir(parents=True)
    files = {'home/siteconfig/Machines':b'host\thost\tUNSPECIFIED\tUNSPECIFIED\tUNSPECIFIED\n',
             'home/siteconfig/submit.site': (REPO/'siteconfig/submit.site').read_bytes(),
             'home/siteconfig/CONFIG.host': b''.join((c+': /codes/exe\n').encode() for c in CODES)+case['config'],
             'home/data/client/config/Version':b'9.parity\n',
             'params':case['params'], 'input.inp':case['deck'],
             'bin/date':b'#!/bin/sh\necho fixed-date\n'}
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
    command = ['perl','gensub'] if script.suffix != '.py' else [sys.executable,'gensub']
    proc = subprocess.run(command+case['argv'], cwd=str(work),env=env,stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=30)
    after = snapshot(work)
    outputs = {name:[encoded(data),mode] for name,(data,mode) in after.items() if before.get(name)!=(data,mode)}
    deleted = sorted(set(before)-set(after))
    for name,data in [('stdout',proc.stdout),('stderr',proc.stderr),('rc',str(proc.returncode).encode()+b'\n')]:
        (work/name).write_bytes(data)
    return dict(rc=proc.returncode,stdout=encoded(proc.stdout),stderr=encoded(proc.stderr),files=outputs,deleted=deleted)


def main():
    if os.name == 'nt':
        print('SKIP gensub parity uses POSIX shell fixtures and symlinks')
        return 77
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--record',action='store_true')
    parser.add_argument('--capture',type=Path)
    parser.add_argument('--golden',type=Path,default=GOLDEN)
    parser.add_argument('--only',default='')
    args=parser.parse_args()
    if args.record or args.capture:
        source = (REPO/'scripts/gensub').read_bytes()
        blob = hashlib.sha1(b'blob '+str(len(source)).encode()+b'\0'+source).hexdigest()
        if blob != ORACLE_BLOB:
            raise RuntimeError('Perl oracle is not the frozen origin/main blob: '+blob)
    if args.record and args.only and args.golden == GOLDEN:
        raise RuntimeError('A partial capture needs a separate --golden file')
    os.umask(0o022)
    allcases=[c for c in cases() if args.only in c['name']]
    if not allcases:
        raise RuntimeError('No matching cases')
    if len({c['name'] for c in allcases}) != len(allcases):
        raise RuntimeError('Duplicate case names')
    expected={} if args.record else json.loads(args.golden.read_text())
    if not args.record and not args.only and set(expected) != {c['name'] for c in allcases}:
        raise RuntimeError('Golden cases do not match the nonempty input inventory')
    actual={}
    failures=[]
    with tempfile.TemporaryDirectory(prefix='.gensub-parity-',dir=str(REPO)) as tmp:
        if args.capture:
            args.capture.mkdir(parents=True,exist_ok=True)
            base=Path(tempfile.mkdtemp(prefix='run-',dir=str(args.capture.resolve())))
            print('ARTIFACTS '+str(base))
        else:
            base=Path(tmp)
        for i,case in enumerate(allcases):
            label='%04d'%i
            oracle=run(case,REPO/'scripts/gensub',base/label/'perl') if args.record or args.capture else None
            got=run(case,REPO/'scripts/gensub.py',base/label/'python')
            want=oracle if args.record else expected.get(case['name'])
            if oracle is not None and not args.record and oracle != want:
                failures.append(case['name']+' ORACLE differs from frozen golden')
            if got != want:
                failures.append(case['name'])
                print('FAIL '+case['name'])
                if want and got['stderr']!=want['stderr']:
                    print('  stderr Perl: %r Python: %r' % (base64.b64decode(want['stderr']),base64.b64decode(got['stderr'])))
            if oracle is not None:
                actual[case['name']]=oracle
        if failures:
            print('FAIL gensub stage A: %d/%d cases' % (len(failures),len(allcases)))
            return 1
        if args.record:
            args.golden.write_text(json.dumps(actual,sort_keys=True,indent=2)+'\n')
    print('PASS gensub stage A: %d nonempty parity cases (rc, stdout, stderr, all changed/deleted files and modes)' % len(allcases))
    return 0


if __name__=='__main__':
    sys.exit(main())
