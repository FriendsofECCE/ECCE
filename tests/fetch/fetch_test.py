#!/usr/bin/env python3
"""ecce-fetch-structure against a local server with stored answers (#959).

Without arguments nothing leaves the computer. --live asks the two real
services instead and is skipped (77) when they cannot be reached.
"""
import http.server
import json
import os
import re
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
PROGRAM = os.path.join(ROOT, 'scripts', 'ecce_fetch_structure.py')
SECRET = 'someone-at-somewhere'
seen = []           # (method, path, headers, body)
drops = [0]         # connections to close without an answer
failures = []


def stored(name):
    with open(os.path.join(HERE, 'answers', name), 'rb') as f:
        return f.read()


class Server(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def reply(self, code, data=b'', short=0):
        self.send_response(code)
        self.send_header('Content-Length', str(len(data) + short))
        self.end_headers()
        self.wfile.write(data)

    def do_POST(self):
        body = self.rfile.read(int(self.headers['Content-Length'])).decode()
        seen.append(('POST', self.path, str(self.headers), body))
        if self.path == '/graphql':
            answer = json.loads(stored('pdb_entries.json'))
            wanted = re.findall(r'"(\w{4})"', body.replace('\\"', '"'))
            answer['data']['entries'] = [e for e in answer['data']['entries']
                                         if e['rcsb_id'] in wanted]
            return self.reply(200, json.dumps(answer).encode())
        if 'nothinghere' in body:
            return self.reply(204)
        if 'broken' in body:
            return self.reply(503, b'down')
        self.reply(200, stored('pdb_search.json'))

    def do_GET(self):
        seen.append(('GET', self.path, str(self.headers), ''))
        if drops[0]:
            drops[0] -= 1
            self.close_connection = True
            return
        url = urllib.parse.urlsplit(self.path)
        query = dict(urllib.parse.parse_qsl(url.query))
        if url.path == '/cod/result':
            text = query.get('text', '')
            if query.get('id') == '9008667':
                row = dict(json.loads(stored('cod_ferrocene.json'))[0], file='9008667',
                           title='rocksalt structure', formula='- F Li -', sg='F m -3 m')
                return self.reply(200, json.dumps([row]).encode())
            if text == 'slow':
                time.sleep(3)
            if text == 'nothinghere':
                return self.reply(200, b'[  ]')
            if text == 'broken':
                return self.reply(500)
            if text == 'page':
                return self.reply(200, b'<html>maintenance</html>')
            return self.reply(200, stored('cod_ferrocene.json'))
        if url.path == '/cod/9008667.cif':
            return self.reply(200, stored('9008667.cif'))
        if url.path == '/cod/1000001.cif':
            return self.reply(200, stored('9008667.cif')[:900], short=3000)
        if url.path in ('/download/1EJG.cif', '/download/1EJG-assembly1.cif'):
            with open(os.path.join(ROOT, 'tests', 'fixtures', 'mmcif', '1ejg.cif'), 'rb') as f:
                return self.reply(200, f.read())
        self.reply(404, b'<html>not found</html>')


def run(*args, **env):
    e = dict(os.environ, USER=SECRET, LOGNAME=SECRET, HOSTNAME=SECRET, **env)
    # A proxy of the test host must not get the requests to the local server.
    e['no_proxy'] = '127.0.0.1'
    p = subprocess.run([sys.executable, PROGRAM] + list(args), env=e, timeout=200,
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    return p.returncode, p.stdout.decode(), p.stderr.decode()


def check(ok, what):
    print(('ok    ' if ok else 'FAIL  ') + what)
    if not ok:
        failures.append(what)


def serve():
    """Start the server; its address."""
    server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Server)
    server.daemon_threads = True
    server.handle_error = lambda *a: None       # the program hung up: wanted
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return 'http://127.0.0.1:%d' % server.server_port


def local(work):
    here = {'ECCE_FETCH_SERVER': serve()}

    rc, out, err = run('search', 'pdb', 'crambin', '--json', **here)
    found = json.loads(out)
    check(rc == 0 and [r['id'] for r in found['results']] == ['1EJG', '1CRN']
          and found['total'] == 46, 'PDB search keeps the order of the service')
    check(found['results'][1]['resolution'] == 1.5 and found['results'][1]['assemblies'] == 1
          and '10.1073/pnas.81.19.6014' in found['results'][1]['citation'],
          'PDB row has resolution, assemblies and citation')
    rc, out, err = run('search', 'pdb', 'crambin', **here)
    check(rc == 0 and '1.5 Å, 1984' in out and 'of 46 entries' in err, 'PDB list for reading')
    seen.clear()
    rc, out, err = run('search', 'pdb', '1crn', '--json', **here)
    check(rc == 0 and [r['id'] for r in json.loads(out)['results']] == ['1CRN'] and len(seen) == 1,
          'an identifier gives its entry')
    seen.clear()
    run('search', 'pdb', '--formula', 'O2N4C8H10', **here)
    check('"C8H10N4O2"' in seen[0][3], 'formula in the order the service uses')

    seen.clear()
    rc, out, err = run('search', 'cod', 'ferrocene', '--formula', 'FeC10H10', '--limit', '2',
                       '--json', **here)
    found = json.loads(out)
    check(rc == 0 and len(found['results']) == 2 and found['total'] == -1
          and found['results'][0]['formula'] == 'C10 H10 Fe'
          and found['results'][0]['space_group'] == 'P 1 21/a 1', 'COD search')
    check('formula=C10+H10+Fe' in seen[0][1], 'COD formula')
    seen.clear()
    run('search', 'cod', '--elements', 'na, Cl', '--only', **here)
    check('el1=Na&el2=Cl&strictmin=2&strictmax=2' in seen[0][1], 'COD elements')

    for source in ('pdb', 'cod'):
        rc, out, err = run('search', source, 'nothinghere', **here)
        check(rc == 2 and 'nothing that matches' in err, source + ': nothing found')
        rc, out, err = run('search', source, 'broken', **here)
        check(rc == 4 and 'answered with an error (HTTP 50' in err, source + ': service error')
    rc, out, err = run('search', 'cod', 'page', **here)
    check(rc == 4 and 'cannot be read' in err, 'a web page in place of the answer')
    began = time.monotonic()
    rc, out, err = run('search', 'cod', 'slow', '--timeout', '1', **here)
    check(rc == 5 and 'within 1 seconds' in err and time.monotonic() - began < 2.8, 'time limit')
    rc, out, err = run('search', 'cod', 'x', ECCE_FETCH_SERVER='http://127.0.0.1:9')
    check(rc == 3 and 'No connection to the Crystallography' in err, 'no connection')
    drops[0] = 2
    rc, out, err = run('search', 'cod', 'ferrocene', **here)
    check(rc == 0 and '2101932' in out, 'dropped connections are tried again')

    rc, out, err = run('get', 'cod', '9008667', '--dir', work, '--json', **here)
    made = json.loads(out)
    with open(os.path.join(work, '9008667.cif'), encoding='utf-8') as f:
        text = f.read()
    check(rc == 0 and made['file'] == os.path.join(work, '9008667.cif')
          and text.endswith(stored('9008667.cif').decode()), 'COD file is kept whole')
    check(text.startswith('# Source: the Crystallography Open Database') and '# Licence: ' in text
          and 'Crystal Structures. 1963' in made['citation'], 'source, citation and licence in the file')
    rc, out, err = run('get', 'pdb', '1ejg', '--assembly', '1', '--dir', work, **here)
    with open(os.path.join(work, '1EJG-assembly1.cif'), encoding='utf-8') as f:
        text = f.read()
    check(rc == 0 and '_atom_site.' in text and '10.2210/pdb1ejg/pdb' in text, 'PDB assembly')
    rc, out, err = run('get', 'pdb', '1ejg', '--assembly', '7', '--dir', work, **here)
    check(rc == 2 and 'no biological assembly 7 of 1EJG' in err, 'no such assembly')
    rc, out, err = run('get', 'cod', '9999999', '--dir', work, **here)
    check(rc == 2 and 'no entry 9999999' in err, 'no such entry')
    rc, out, err = run('get', 'cod', '1000001', '--dir', work, **here)
    check(rc == 3 and not os.path.exists(os.path.join(work, '1000001.cif')),
          'half a file is not kept')
    rc, out, err = run('get', 'cod', '9008667', '--out', os.path.join(work, 'no', 'x.cif'), **here)
    check(rc == 6 and 'cannot be written' in err, 'folder that does not exist')
    seen.clear()
    for args, what in ((('get', 'pdb', '../x'), 'identifier'), (('search', 'pdb'), 'nothing given'),
                       (('search', 'cod', '--formula', 'Xx2'), 'formula'),
                       (('search', 'pdb', '--elements', 'C'), 'elements in the PDB'),
                       (('get', 'icsd', '1'), 'source')):
        check(run(*args, **here)[0] == 1, 'refused: ' + what)
    check(not seen, 'a refused request is not sent')

    run('search', 'pdb', 'crambin', **here)
    run('get', 'cod', '9008667', '--dir', work, **here)
    agents = set(re.findall(r'User-Agent: (.*)', ''.join(h for _, _, h, _ in seen)))
    check(agents == {'structure-fetch/1.0'}, 'generic client name')
    said = ''.join(' '.join(s) for s in seen)
    check(SECRET not in said and os.path.expanduser('~') not in said, 'nothing about the user is sent')


def live(work):
    rc, out, err = run('search', 'pdb', '1CRN', '--json')
    if rc in (3, 5):
        print('SKIP ' + err.strip())
        sys.exit(77)
    check(rc == 0 and json.loads(out)['results'][0]['id'] == '1CRN', 'live: PDB search')
    check(run('get', 'pdb', '1CRN', '--assembly', '1', '--dir', work)[0] == 0, 'live: PDB file')
    rc, out, err = run('get', 'cod', '9008667', '--dir', work)
    if rc in (3, 5):
        print('SKIP the COD: ' + err.strip())
    else:
        check(rc == 0, 'live: COD file')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(dir=os.environ.get('ECCE_TEST_TMP')) as folder:
        (live if '--live' in sys.argv else local)(folder)
    print('%d failures' % len(failures))
    sys.exit(1 if failures else 0)
