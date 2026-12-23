#!/usr/bin/env python3
"""ecce-fetch-structure: find and download structures from open databases.

    ecce-fetch-structure search pdb|cod [TEXT] [--formula F] [--elements A,B [--only]]
                                [--limit N] [--json] [--out FILE]
    ecce-fetch-structure get pdb|cod ID [--assembly N] [--out FILE | --dir DIR] [--json]

Sources: pdb = Protein Data Bank (PDBx/mmCIF), cod = Crystallography Open
Database (CIF). One structure per call. A request carries the search text or the
identifier and a generic client name, nothing about the user or the computer.

Exit codes: 0 done, 1 wrong arguments, 2 nothing found, 3 no connection,
4 the service answered with an error, 5 time limit reached, 6 file not written.
"""
import argparse
import datetime
import json
import os
import re
import socket
import ssl
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

OK, USAGE, NOT_FOUND, NETWORK, SERVICE, TIMEOUT, WRITE = range(7)

CLIENT = 'structure-fetch/1.0'
# Neither search needs more; a larger answer is cut off, not collected.
MAX_LIMIT = 100
MAX_SEARCH_BYTES = 20 * 1000 * 1000

PDB_SEARCH = 'https://search.rcsb.org/rcsbsearch/v2/query'
PDB_DATA = 'https://data.rcsb.org/graphql'
PDB_FILES = 'https://files.rcsb.org/download/'
COD = 'https://www.crystallography.net/cod/'

NAMES = {'pdb': 'the Protein Data Bank', 'cod': 'the Crystallography Open Database'}
LICENCE = {
    'pdb': 'PDB data files are in the public domain (CC0 1.0). Cite the entry and '
           'its original publication.',
    'cod': 'COD data are in the public domain (CC0 1.0). Cite the publication the data '
           'come from and the COD entry.',
}
ELEMENTS = set('''H He Li Be B C N O F Ne Na Mg Al Si P S Cl Ar K Ca Sc Ti V Cr Mn Fe Co
Ni Cu Zn Ga Ge As Se Br Kr Rb Sr Y Zr Nb Mo Tc Ru Rh Pd Ag Cd In Sn Sb Te I Xe Cs Ba La Ce
Pr Nd Pm Sm Eu Gd Tb Dy Ho Er Tm Yb Lu Hf Ta W Re Os Ir Pt Au Hg Tl Pb Bi Po At Rn Fr Ra Ac
Th Pa U Np Pu Am Cm Bk Cf Es Fm Md No Lr D'''.split())


class FetchError(Exception):
    def __init__(self, code, message):
        Exception.__init__(self, message)
        self.code = code


# ---- requests ---------------------------------------------------------------

def address(url):
    """ECCE_FETCH_SERVER=http://host:port sends every request there (tests)."""
    server = os.environ.get('ECCE_FETCH_SERVER')
    if not server:
        return url
    parts = urllib.parse.urlsplit(url)
    return server.rstrip('/') + parts.path + ('?' + parts.query if parts.query else '')


def tls():
    context = ssl.create_default_context()
    # A Python bundled on macOS has no certificates of its own.
    if sys.platform == 'darwin' and not context.cert_store_stats()['x509_ca'] \
            and os.path.exists('/etc/ssl/cert.pem'):
        context.load_verify_locations('/etc/ssl/cert.pem')
    return context


def request(source, url, limit, body=None, enough=None):
    """The answer's bytes, None for 404. `limit`: seconds for everything.

    enough(bytes) -> True stops reading early. The proxy is the one of the
    environment (https_proxy) or of the system, as urllib finds it.
    """
    who = NAMES[source]
    end = time.monotonic() + limit
    late = FetchError(TIMEOUT, '%s did not answer within %g seconds. Try again later.'
                      % (who[0].upper() + who[1:], limit))
    headers = {'User-Agent': CLIENT}
    if body is not None:
        headers['Content-Type'] = 'application/json'
        body = json.dumps(body).encode()
    # The COD drops a good part of its connections; a new one usually works.
    for attempt in (1, 2, 3, 4):
        left = end - time.monotonic()
        if left <= 0.01:
            raise late
        try:
            req = urllib.request.Request(address(url), data=body, headers=headers)
            # Half of the time first: a connection that hangs gets a second try.
            wait = left / 2 if attempt == 1 else left
            with urllib.request.urlopen(req, timeout=wait, context=tls()) as answer:
                if answer.status == 204:
                    return b''
                length = answer.headers.get('Content-Length')
                data = b''
                while True:
                    if time.monotonic() > end:
                        raise late
                    piece = answer.read1(1 << 16)
                    data += piece
                    if not piece or (enough and enough(data)):
                        break
                if not enough and length and len(data) < int(length):
                    raise ConnectionResetError('the answer is incomplete')
                return data
        except urllib.error.HTTPError as e:
            if e.code == 404:
                return None
            raise FetchError(SERVICE, '%s answered with an error (HTTP %d). Try again later.'
                             % (who[0].upper() + who[1:], e.code))
        except (OSError, ssl.SSLError, EOFError) as e:
            reason = getattr(e, 'reason', e)
            if isinstance(reason, (socket.timeout, TimeoutError)):
                continue        # the time left is checked above
            unknown = isinstance(reason, (socket.gaierror, ssl.SSLCertVerificationError))
            if unknown or attempt == 4 or end - time.monotonic() < 1:
                raise FetchError(NETWORK, 'No connection to %s (%s). Check the network '
                                 'connection.' % (who, getattr(reason, 'strerror', None) or reason))
            time.sleep(min(attempt, 2) * 0.5)
        except Exception as e:      # http.client: an answer that is not HTTP
            raise FetchError(SERVICE, '%s gave an answer that cannot be read (%s).'
                             % (who[0].upper() + who[1:], type(e).__name__))
    raise late


def as_json(source, data):
    try:
        return json.loads(data.decode('utf-8', 'replace'))
    except ValueError:
        raise FetchError(SERVICE, 'The answer of %s cannot be read. Try again later.'
                         % NAMES[source])


# ---- what the user typed ----------------------------------------------------

def hill(text):
    """'C10H10Fe', 'Fe C10 H10' -> 'C10 H10 Fe', the order both databases use."""
    count = {}
    rest = re.sub(r'[\s-]', '', text)
    for symbol, number in re.findall(r'([A-Z][a-z]?)(\d*\.?\d*)', rest):
        if symbol not in ELEMENTS:
            raise FetchError(USAGE, '"%s" is not an element: write the formula as C10H10Fe.'
                             % symbol)
        count[symbol] = count.get(symbol, 0) + float(number or 1)
    if not count or re.sub(r'([A-Z][a-z]?)(\d*\.?\d*)', '', rest):
        raise FetchError(USAGE, 'The formula "%s" cannot be read: write it as C10H10Fe.' % text)
    first = [s for s in ('C', 'H') if s in count] if 'C' in count else []
    order = first + sorted(s for s in count if s not in first)
    return ' '.join(s + ('' if count[s] == 1 else '%g' % count[s]) for s in order)


def element_list(text):
    found = [s.capitalize() for s in re.split(r'[\s,;]+', text.strip()) if s]
    for symbol in found:
        if symbol not in ELEMENTS:
            raise FetchError(USAGE, '"%s" is not an element: write the elements as Na,Cl.' % symbol)
    if len(found) > 8:
        raise FetchError(USAGE, 'At most 8 elements can be searched for.')
    return found


def identifier(source, text):
    """The identifier in the source's spelling, or None when text is not one."""
    text = text.strip()
    if source == 'cod':
        return text if re.match(r'^[1-9]\d{6}$', text) else None
    m = re.match(r'^(?:pdb_0000)?([0-9][A-Za-z0-9]{3})$', text, re.I)
    if m:
        # 2023 alone is more likely a year or a name's number than an entry,
        # but the database decides: such entries exist.
        return m.group(1).upper()
    return text.lower() if re.match(r'^pdb_[0-9a-z]{8}$', text, re.I) else None


# ---- the Protein Data Bank ----------------------------------------------------

PDB_FIELDS = '''{entries(entry_ids:%s){rcsb_id struct{title} exptl{method}
rcsb_accession_info{initial_release_date} rcsb_entry_info{resolution_combined assembly_count}
rcsb_primary_citation{title journal_abbrev year pdbx_database_id_DOI rcsb_authors}}}'''


def pdb_rows(ids, limit):
    if not ids:
        return []
    answer = as_json('pdb', request('pdb', PDB_DATA, limit,
                                    {'query': PDB_FIELDS % json.dumps(ids)}) or b'')
    entries = ((answer.get('data') or {}).get('entries') if isinstance(answer, dict) else None)
    if entries is None:
        raise FetchError(SERVICE, 'The answer of %s cannot be read. Try again later.' % NAMES['pdb'])
    rows = {}
    for entry in entries:
        if not entry:
            continue
        info = entry.get('rcsb_entry_info') or {}
        cite = entry.get('rcsb_primary_citation') or {}
        rows[entry['rcsb_id'].upper()] = {
            'source': 'pdb', 'id': entry['rcsb_id'],
            'title': (entry.get('struct') or {}).get('title') or '',
            'method': ', '.join(m['method'].capitalize() for m in entry.get('exptl') or []
                                if m.get('method')),
            'resolution': (info.get('resolution_combined') or [None])[0],
            'assemblies': info.get('assembly_count') or 0,
            'year': cite.get('year') or int(((entry.get('rcsb_accession_info') or {})
                                             .get('initial_release_date') or '0')[:4]),
            'citation': citation(cite.get('rcsb_authors'), cite.get('title'),
                                 cite.get('journal_abbrev'), cite.get('year'),
                                 cite.get('pdbx_database_id_DOI')),
            'coordinates': True,
        }
    return [rows[i.upper()] for i in ids if i.upper() in rows]


def pdb_search(args):
    if args.elements:
        raise FetchError(USAGE, 'The Protein Data Bank cannot be searched by elements: '
                         'give a name, an identifier or the formula of a ligand.')
    own = identifier('pdb', args.text) if args.text else None
    if own and not args.formula:
        rows = pdb_rows([own], args.timeout)
        if rows:
            return rows, len(rows)
    nodes = []
    if args.text:
        nodes.append({'type': 'terminal', 'service': 'full_text',
                      'parameters': {'value': args.text}})
    if args.formula:
        nodes.append({'type': 'terminal', 'service': 'chemical', 'parameters': {
            'value': hill(args.formula).replace(' ', ''), 'type': 'formula',
            'match_subset': False}})
    query = nodes[0] if len(nodes) == 1 else {
        'type': 'group', 'logical_operator': 'and', 'nodes': nodes}
    data = request('pdb', PDB_SEARCH, args.timeout, {
        'query': query, 'return_type': 'entry',
        'request_options': {'paginate': {'start': 0, 'rows': args.limit}}})
    if not data:
        return [], 0
    answer = as_json('pdb', data)
    ids = [hit['identifier'] for hit in answer.get('result_set') or []]
    return pdb_rows(ids, args.timeout), answer.get('total_count') or len(ids)


# ---- the Crystallography Open Database ----------------------------------------

def leading_objects(data, most):
    """The first `most` complete objects of a JSON list that may be cut off."""
    text = data.decode('utf-8', 'ignore')
    decoder, found, at = json.JSONDecoder(), [], text.find('[') + 1
    while at and len(found) < most:
        while at < len(text) and text[at] in ' \r\n\t,':
            at += 1
        try:
            item, at = decoder.raw_decode(text, at)
        except ValueError:
            break
        found.append(item)
    return found


def cod_search(args):
    query = {}
    own = identifier('cod', args.text) if args.text else None
    if own:
        query['id'] = own
    elif args.text:
        query['text'] = args.text
    if args.formula:
        query['formula'] = hill(args.formula)
    if args.elements:
        wanted = element_list(args.elements)
        for n, symbol in enumerate(wanted, 1):
            query['el%d' % n] = symbol
        if args.only:
            query['strictmin'] = query['strictmax'] = len(wanted)
    query['format'] = 'json'

    # The COD has no limit on the number of rows, and one row is 1 to 2 kB:
    # reading stops when there are enough of them.
    most, seen = args.limit + 1, [0]

    def enough(data):
        if len(data) > MAX_SEARCH_BYTES:
            return True
        if len(data) - seen[0] < 100000:
            return False
        seen[0] = len(data)
        return data.count(b'{"file"') > most

    data = request('cod', COD + 'result?' + urllib.parse.urlencode(query), args.timeout,
                   enough=enough) or b''
    if data.strip() and not data.lstrip().startswith(b'['):
        raise FetchError(SERVICE, 'The answer of %s cannot be read. Try again later.' % NAMES['cod'])
    if data.strip().startswith(b'[') and not data.rstrip().endswith(b']') \
            and data.count(b'{"file"') <= most and len(data) <= MAX_SEARCH_BYTES:
        raise FetchError(NETWORK, 'The connection to %s was cut off. Try again.' % NAMES['cod'])
    found = leading_objects(data, most)
    rows = []
    for item in found[:args.limit]:
        def field(name):
            return ' '.join(str(item.get(name) or '').split())
        names = [field(n) for n in ('commonname', 'chemname', 'mineral') if field(n)]
        rows.append({
            'source': 'cod', 'id': field('file'),
            'title': names[0] if names else field('title'),
            'formula': field('formula').strip('- '),
            'space_group': field('sg'),
            'year': int(field('year')) if field('year').isdigit() else 0,
            'citation': citation(field('authors'), field('title'), field('journal'),
                                 field('year'), field('doi')),
            'assemblies': 0,
            'coordinates': 'has coordinates' in field('flags'),
        })
    # -1: more than were read, the number is not known.
    return rows, len(rows) if len(found) <= args.limit else -1


# ---- one file -----------------------------------------------------------------

def citation(authors, title, journal, year, doi):
    if isinstance(authors, list):
        authors = '; '.join(authors)
    parts = [str(p).strip().rstrip('.') for p in (authors, title, journal, year) if p]
    if doi:
        parts.append('https://doi.org/' + doi)
    return '. '.join(parts)


TOKEN = re.compile(r"""^;(.*?)^;|(?<!\S)'(.*?)'(?!\S)|(?<!\S)"(.*?)"(?!\S)|(?<!\S)#[^\n]*|(\S+)""",
                   re.M | re.S)


def cif_first(text, wanted):
    """The values of the wanted tags, the first row of a loop. Reads no further
    than the atoms, which are most of the file."""
    stop = re.search(r'^_atom_site[._]', text, re.M)
    values, tags, waiting, pending, in_loop = {}, [], [], None, False
    for m in TOKEN.finditer(text[:stop.start()] if stop else text):
        bare = m.group(4)
        if bare is None and m.group(1) is None and m.group(2) is None and m.group(3) is None:
            continue
        if bare is not None and bare.startswith('_'):
            if in_loop:
                tags.append(bare)
            else:
                pending = bare
            continue
        if bare is not None and (bare.lower() == 'loop_' or bare.lower().startswith('data_')):
            in_loop, tags, pending = bare.lower() == 'loop_', [], None
            continue
        value = ' '.join(next(g for g in m.groups() if g is not None).split())
        if in_loop:
            pending, in_loop = None, False
            row, tags = tags, []
            if row:
                values.setdefault(row[0], value)
            waiting = row[1:]
        elif pending:
            values.setdefault(pending, value)
            pending, waiting = None, []
        elif waiting:
            values.setdefault(waiting.pop(0), value)
    return {t: values[t] for t in wanted if values.get(t) not in (None, '?', '.')}


def file_citation(source, text):
    tags = {'pdb': ('_citation_author.name', '_citation.title', '_citation.journal_abbrev',
                    '_citation.year', '_citation.pdbx_database_id_DOI'),
            'cod': ('_publ_author_name', '_publ_section_title', '_journal_name_full',
                    '_journal_year', '_journal_paper_doi')}[source]
    got = cif_first(text, tags)
    authors = got.get(tags[0])
    return citation(authors + ' and others' if authors else '', *[got.get(t) for t in tags[1:]])


def get(args):
    source, own = args.source, identifier(args.source, args.text)
    if not own:
        raise FetchError(USAGE, '"%s" is not an identifier of %s: %s.' % (
            args.text, NAMES[source],
            'it has 4 characters, for example 1CRN' if source == 'pdb'
            else 'it has 7 digits, for example 9008667'))
    if args.assembly and source != 'pdb':
        raise FetchError(USAGE, 'Biological assemblies are only in the Protein Data Bank.')
    if source == 'pdb':
        name = own + ('-assembly%d' % args.assembly if args.assembly else '') + '.cif'
        url, page = PDB_FILES + name, 'https://www.rcsb.org/structure/' + own
    else:
        name = own + '.cif'
        url, page = COD + name, COD + own + '.html'
    data = request(source, url, args.timeout)
    if data is None:
        raise FetchError(NOT_FOUND, '%s has no %s%s.' % (
            NAMES[source][0].upper() + NAMES[source][1:],
            'biological assembly %d of ' % args.assembly if args.assembly else 'entry ', own))
    text = data.decode('utf-8', 'replace')
    if not re.search(r'^data_', text, re.M):
        raise FetchError(SERVICE, '%s did not send a structure file. Try again later.'
                         % (NAMES[source][0].upper() + NAMES[source][1:]))
    cited = file_citation(source, text)
    if source == 'pdb' and not own.startswith('pdb_'):
        cited = (cited + '. ' if cited else '') + 'PDB entry https://doi.org/10.2210/pdb%s/pdb' % own.lower()
    notes = ['Source: %s, %s' % (NAMES[source], page),
             'Downloaded: ' + datetime.date.today().isoformat(),
             'Citation: ' + (cited or 'see the source page'),
             'Licence: ' + LICENCE[source]]
    head = ''.join('# %s\n' % ' '.join(n.split()) for n in notes)
    # A CIF's version line has to stay the first one.
    first = re.match(r'#\\#CIF[^\n]*\n', text)
    cut = first.end() if first else 0
    path = args.out or os.path.join(args.dir or '.', name)
    try:
        if args.dir:
            os.makedirs(args.dir, exist_ok=True)
        with open(path + '.part', 'w', encoding='utf-8', newline='\n') as f:
            f.write(text[:cut] + head + text[cut:])
        os.replace(path + '.part', path)
    except OSError as e:
        raise FetchError(WRITE, 'The file %s cannot be written (%s).' % (path, e.strerror))
    return {'source': source, 'id': own, 'assembly': args.assembly or 0,
            'file': os.path.abspath(path), 'page': page, 'citation': cited,
            'licence': LICENCE[source]}


# ---- output -------------------------------------------------------------------

def listing(rows):
    lines = []
    for r in rows:
        if r['source'] == 'pdb':
            about = [r['method'], '%g Å' % r['resolution'] if r['resolution'] else '']
        else:
            about = [r['formula'], r['space_group'], '' if r['coordinates'] else 'no coordinates']
        about.append(str(r['year'] or ''))
        lines.append('%-8s %s\n         %s' % (r['id'], r['title'], ', '.join(a for a in about if a)))
    return '\n'.join(lines) + '\n'


class Parser(argparse.ArgumentParser):
    def error(self, message):
        self.print_usage(sys.stderr)
        print('%s: %s' % (self.prog, message), file=sys.stderr)
        sys.exit(USAGE)


def main():
    p = Parser(prog='ecce-fetch-structure', description=__doc__,
               formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest='command', required=True, parser_class=Parser)
    s = sub.add_parser('search', help='list the entries that match')
    s.add_argument('source', choices=('pdb', 'cod'))
    s.add_argument('text', nargs='?', default='', help='name, words or identifier')
    s.add_argument('--formula', help='C10H10Fe; in the PDB the formula of a ligand')
    s.add_argument('--elements', help='Na,Cl (COD only)')
    s.add_argument('--only', action='store_true', help='no other elements than these')
    s.add_argument('--limit', type=int, default=25, help='rows to show, at most %d' % MAX_LIMIT)
    s.add_argument('--out', help='write the list to this file')
    g = sub.add_parser('get', help='download one structure')
    g.add_argument('source', choices=('pdb', 'cod'))
    g.add_argument('text', metavar='ID')
    g.add_argument('--assembly', type=int, default=0, metavar='N',
                   help='PDB: biological assembly N in place of the asymmetric unit')
    g.add_argument('--out', help='the file to write')
    g.add_argument('--dir', help='the folder to write to (default: the current one)')
    for q in (s, g):
        q.add_argument('--json', action='store_true')
        q.add_argument('--timeout', type=float, default=60, help='seconds for one request')
    args = p.parse_args()
    # Å in a title must not stop the program on a console with another encoding.
    for stream in (sys.stdout, sys.stderr):
        stream.reconfigure(encoding='utf-8', errors='replace')
    try:
        if args.timeout <= 0:
            raise FetchError(USAGE, 'The time limit must be longer than 0 seconds.')
        if args.command == 'get':
            if args.assembly < 0:
                raise FetchError(USAGE, 'Assemblies are numbered from 1.')
            made = get(args)
            print(json.dumps(made, indent=1, ensure_ascii=False) if args.json else
                  '%s\nCitation: %s\nLicence: %s' % (made['file'], made['citation'], made['licence']))
            return OK
        args.limit = max(1, min(args.limit, MAX_LIMIT))
        if not (args.text.strip() or args.formula or args.elements):
            raise FetchError(USAGE, 'Give a name, an identifier, a formula or elements to search for.')
        rows, total = (pdb_search if args.source == 'pdb' else cod_search)(args)
        text = json.dumps({'source': args.source, 'total': total, 'results': rows}, indent=1,
                          ensure_ascii=False) + '\n' if args.json else listing(rows) if rows else ''
        if args.out:
            try:
                with open(args.out, 'w', encoding='utf-8') as f:
                    f.write(text)
            except OSError as e:
                raise FetchError(WRITE, 'The file %s cannot be written (%s).' % (args.out, e.strerror))
        else:
            sys.stdout.write(text)
        if not rows:
            raise FetchError(NOT_FOUND, '%s has nothing that matches.'
                             % (NAMES[args.source][0].upper() + NAMES[args.source][1:]))
        if total != len(rows) and not args.json:
            print(('The first %d of %d entries' % (len(rows), total) if total > 0 else
                   'The first %d entries, there are more' % len(rows))
                  + '; add words to the search, or use --limit.', file=sys.stderr)
        return OK
    except FetchError as e:
        print(e, file=sys.stderr)
        return e.code


if __name__ == '__main__':
    sys.exit(main())
