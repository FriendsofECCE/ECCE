"""Exercise the TUI store and both directions of the Python/C++ profile format."""

import copy
import json
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'packaging/dataserver/tui'))
from ecce_server_tui.profiles import (
    ProfileError, combine_profiles, empty_profile, load_profile, normalize_profile, save_profile,
)
from ecce_server_tui.store import Store, StoreError


def rejected(call, error):
    try:
        call()
    except error:
        return
    raise AssertionError('Invalid input was accepted')


def main():
    binary = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix='profile-interop-', dir=binary.parent) as tmp:
        root = Path(tmp)
        store = Store(root)
        profile = empty_profile()
        profile['dataServers'] = [{
            'name': 'Course', 'url': 'https://course.example.edu:8443',
            'username': 'student42',
            'tlsCertificatePem': '-----BEGIN CERTIFICATE-----\npublic certificate\n',
        }]
        code = {'name': 'NWChem', 'program': '/opt/nwchem/bin/nwchem',
                'modules': ['nwchem/7'], 'setup': 'module load nwchem/7',
                'command': 'nwchem $infile', 'environment': 'OMP_NUM_THREADS 2'}
        profile['computeResources'] = [{
            'name': 'cluster', 'host': 'cluster.example.edu',
            'processors': 64, 'nodes': 2,
            'allocationAccounts': 0, 'queueManager': 'None',
            'queues': [],
            'settings': [{'name': 'pythonPath', 'value': '/usr/bin/python3'},
                         {'name': 'perlPath', 'value': '/usr/bin/perl'}],
            'codes': [code],
        }]
        profile['jobCreationCodes'] = ['NWChem']
        for version in (2, 3, 4):
            source = copy.deepcopy(profile)
            source['version'] = version
            py_file = root / f'tui-v{version}.json'
            cpp_file = root / f'cpp-v{version}.json'
            save_profile(py_file, source)
            subprocess.run([str(binary), '--rewrite', str(py_file), str(cpp_file)], check=True)
            assert load_profile(cpp_file) == load_profile(py_file)
            assert json.loads(cpp_file.read_text())['version'] == 4
            # Feed the literal old format too; save_profile upgrades full definitions.
            py_file.write_text(json.dumps(source))
            subprocess.run([str(binary), '--rewrite', str(py_file), str(cpp_file)], check=True)
            assert load_profile(cpp_file) == normalize_profile(source)
            assert not {'vendor', 'model', 'processor'} & set(
                json.loads(cpp_file.read_text())['computeResources'][0])
            print(f'PASS TUI -> C++ -> TUI version {version}: username, TLS, code fields, no machine descriptors')
        for version in (1, 2, 3, 4):
            legacy = copy.deepcopy(profile)
            legacy['version'] = version
            if version == 1:
                legacy['computeResources'] = [{'name': 'cluster', 'host': 'cluster.example.edu', 'codes': [code]}]
            if version < 3:
                del legacy['dataServers'][0]['username']
            normalized = normalize_profile(legacy)
            assert normalized['dataServers'][0]['username'] == ('' if version < 3 else 'student42')
            save_profile(root / 'legacy.json', normalized)
            assert load_profile(root / 'legacy.json') == normalized
            if version == 1:
                subprocess.run([str(binary), '--rewrite', str(root / 'legacy.json'),
                                str(root / 'legacy-cpp.json')], check=True)
                assert load_profile(root / 'legacy-cpp.json') == normalized
            print(f'PASS TUI loads and saves version {version}')
        # pythonPath is a machine setting like perlPath: it must survive a save and an import
        assert normalize_profile(profile)['computeResources'][0]['settings'] == profile['computeResources'][0]['settings']
        save_profile(store.profile_path('course'), profile)
        db = store.load()
        db['groups']['students'] = {'profiles': ['course']}
        db['users']['student42'] = {'groups': ['students']}
        store.save(db)
        assert store.load() == db
        assert store.load_profile('course') == normalize_profile(profile)
        catalog = store.load_catalog()
        catalog['dataServers']['course'] = profile['dataServers'][0]
        store.save_catalog(catalog)
        save_profile(store.profile_path('catalog'), empty_profile())
        db['profileCatalogs']['catalog'] = {'dataServers': ['course']}
        store.save(db)
        assert store.load_profile('catalog')['dataServers'] == profile['dataServers']
        assert combine_profiles([profile, profile]) == normalize_profile(profile)
        rejected(lambda: store.profile_path('../escape'), StoreError)
        print('PASS store accounts, groups, profiles, catalog resolution, combination, path rejection')
        invalids = []
        for field, value in [('command', 'nwchem --password=abc'),
                             ('setup', 'export TOKEN=abc'),
                             ('environment', 'BAD=abc'),
                             ('command', '{\n}\ninjected')]:
            bad = copy.deepcopy(profile)
            bad['computeResources'][0]['codes'][0][field] = value
            invalids.append(bad)
        bad = copy.deepcopy(profile)
        del bad['dataServers'][0]['username']
        invalids.append(bad)
        bad = copy.deepcopy(profile)
        bad['dataServers'][0]['username'] = 'student-name'
        invalids.append(bad)
        for bad in invalids:
            rejected(lambda: normalize_profile(bad), ProfileError)
            path = root / 'invalid.json'
            path.write_text(json.dumps(bad))
            result = subprocess.run([str(binary), '--rewrite', str(path), str(root / 'bad.json')],
                                    text=True, capture_output=True)
            assert result.returncode == 1 and 'FAIL profile rewrite:' in result.stderr
        print('PASS negative controls: Python and C++ reject credentials, malformed blocks/environment, missing v3 username, invalid account name')
        print(result.stderr.strip())
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
