# package_check.py FOLDER [--server]: looks through everything that is about to be given to others and fails (exit 1) on private keys, logs, databases,
# game files, addresses in the server's settings other than 127.0.0.1, and names or folders of the PC it runs on, in text and in programs.
# What it looks for of this PC (user, computer, git identity, where the sources are) is asked from the PC: none of it is written here.
import hashlib, ipaddress, json, os, re, struct, subprocess, sys, zipfile, zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import invitation

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
BAD_NAME = [  # (what, pattern on the lower-case path)
    ('private key or certificate', r'\.(pfx|p12|key|jks|snk|ppk)$|privkey|private_?key'),
    ('log', r'\.(log|etl|dmp|mdmp)$|(^|/)logs?/'),
    ('database', r'\.(db|sqlite3?|db-wal|db-shm)$'),
    ('players or addresses of a host', r'(^|/)(players|host)\.json$|\.k2invite$|(^|/)online\.cfg$'),
    ('account of a player', r'\.k2account$'),
    ('debug symbols', r'\.pdb$'),
    ('game file', r'\.(psarc|self|sprx|pkg|iso|rap|edat)$|(^|/)(eboot\.\w+|param\.sfo|k2xpc_game\.dll|kz2_game[^/]*)$'),
    ('saves or settings of a player', r'(^|/)userdata/|(^|/)k2xpc\.cfg$'),
]
# The numbers MultiServer3 has in its source for the PS3's old login protocol: the same in every copy, so not a secret.
PUBLIC_D_SHA = {'72dc044bccf9de718d9836f689e88c1655a350f5e1f64c0115fe7eaf65a44b37'}  # SHA-256 of each

def pc_names():
    """[(what, bytes pattern)] of this PC: user, computer, git identity, the folders of the sources."""
    found = {}
    def add(what, s):
        s = (s or '').strip()
        if len(s) >= 4: found.setdefault(s.lower(), what)
    add('user name', os.environ.get('USERNAME')); add('user name', os.path.basename(os.path.expanduser('~')))
    add('computer name', os.environ.get('COMPUTERNAME'))
    for k in ('user.name', 'user.email'):
        for scope in ([], ['--global']):
            r = subprocess.run(['git', '-C', ROOT, 'config', *scope, k], capture_output=True, text=True)
            if not r.stdout.strip().endswith('users.noreply.github.com'): add('git ' + k, r.stdout)
    folders = {ROOT} | set(filter(None, os.environ.get('CHECK_FOLDERS', '').split(';')))
    r = subprocess.run(['git', '-C', ROOT, 'worktree', 'list', '--porcelain'], capture_output=True, text=True)
    folders |= {l[9:] for l in r.stdout.splitlines() if l.startswith('worktree ')}
    for f in folders:
        p = [x for x in re.split(r'[\\/]+', f) if x]
        if len(p) >= 2: add('folder of this PC', '/'.join(p[:2] if p[1].lower() != 'users' else p[:3]))
    out = []
    for s, what in found.items():
        if what.startswith('folder'):
            d, rest = s.split('/', 1); rest = [re.escape(x.encode()) for x in rest.split('/')]; needle = s.split('/')[1]
            pat = rb'(?:' + d[0].encode() + rb':|/' + d[0].encode() + rb')' + b''.join(rb'[\\/]{1,2}' + x for x in rest) + rb'(?=[\\/"\s\x00]|$)'
        else:  # the owner's name may stand in the address of the fork itself, which links lead to: only there
            needle = s; n = re.escape(s.encode()); home = b''.join(rb'(?!(?<=' + h + rb'/)' + n + rb'/K2XPC-MP(?![a-z0-9-]))' for h in (rb'github\.com', rb'githubusercontent\.com')) if what == 'git user.name' else b''
            pat = rb'(?<![a-z0-9])' + home + n + rb'(?![a-z0-9])'
        out.append((what, needle, re.compile(pat, re.I)))
    return out

PEM = re.compile(rb'-----BEGIN ((?:[A-Z0-9]+ )*PRIVATE KEY)-----[\\rn\s"+@]*(?:(?:Proc-Type|DEK-Info)[^\n]*\s+)*[A-Za-z0-9+/=]{40}')

def look(data, names):
    """[(what, sample)] in one file's bytes, as 8-bit and as UTF-16 text. The plain search comes first: it is quick, and nearly always finds nothing."""
    hits = []; low = data.lower()
    for wide in (False, True):
        def texts(s):  # the text around the first places that hold s, as 8-bit
            n = s.lower().encode('utf-16-le' if wide else 'utf-8'); at = low.find(n)
            while at >= 0:
                lo = max(0, at - 400) if not wide else at - 2 * min(200, at // 2)
                piece = data[lo:at + 8000]
                yield piece[::2] if wide else piece
                at = low.find(n, at + 1)
        for what, needle, p in names:
            for t in texts(needle):
                m = p.search(t)
                if m: hits.append((what, t[m.start():m.end() + 60].split(b'\0')[0].decode('latin-1'))); break
        for t in texts('PRIVATE KEY-----'):
            m = PEM.search(t)
            if m: hits.append(('private key inside', m.group(1).decode())); break
    return list(dict.fromkeys(hits))

def embedded(data):
    """The resources inside a .NET program (Costura keeps the libraries there, deflated), each unpacked."""
    try:
        pe = struct.unpack_from('<I', data, 60)[0]
        if data[:2] != b'MZ' or data[pe:pe + 4] != b'PE\0\0': return
        nsec, opt = struct.unpack_from('<H', data, pe + 6)[0], struct.unpack_from('<H', data, pe + 20)[0]
        o = pe + 24; dirs = o + (112 if struct.unpack_from('<H', data, o)[0] == 0x20b else 96)
        secs = [struct.unpack_from('<4I', data, o + opt + 40 * i + 8) for i in range(nsec)]
        def at(rva):
            for vs, va, rs, raw in secs:
                if va <= rva < va + max(vs, rs): return raw + rva - va
        cli = struct.unpack_from('<I', data, dirs + 14 * 8)[0]
        if not cli: return
        rva, size = struct.unpack_from('<II', data, at(cli) + 24)
        if not size: return
        p = at(rva); end = p + size
    except (struct.error, TypeError): return
    def one(p):  # the resource at p, or None when none starts there
        if p + 4 > end: return None
        n = struct.unpack_from('<I', data, p)[0]
        if not n or n > end - p - 4: return None
        b = data[p + 4:p + 4 + n]
        try: return p + 4 + n, zlib.decompress(b, -15), True
        except zlib.error: return p + 4 + n, b, False
    r = one(p)
    while r:
        yield r[1]
        tries = [one((r[0] + a - 1) // a * a if a > 1 else r[0]) for a in (8, 4, 1)] + [one(r[0] + (-(r[0] - p) & 7))]  # compilers and Cecil pad differently
        r = next((x for x in tries if x and x[2]), None) or next((x for x in tries if x), None)

def settings(path, data):
    """Problems of one settings file of the server: addresses other than 127.0.0.1, passwords and keys."""
    out = []
    try: j = json.loads(data.decode('utf-8-sig'))
    except ValueError as e: return [('settings', 'not JSON: %s' % e)]
    def walk(v, key):
        if isinstance(v, dict):
            for k, x in v.items(): walk(x, k)
        elif isinstance(v, list):
            for x in v: walk(x, key)
        elif isinstance(v, str) and v:
            for a in re.findall(r'(?<![\d.])\d{1,3}(?:\.\d{1,3}){3}(?![\d.])', v):
                try: ipaddress.ip_address(a)
                except ValueError: continue
                if a != '127.0.0.1' and 'version' not in key.lower(): out.append(('address other than 127.0.0.1', '%s: %s' % (key, a)))
            if re.search(r'listen|address|(^|_|[a-z])ip$|^ip$|endpoint', key, re.I) and not re.search(r'127\.0\.0\.1|^localhost', v):
                out.append(('address other than 127.0.0.1', '%s: %s' % (key, v)))
            if key != 'certificate_password' and re.search(r'password|secret|access_?key|api_?key|token$', key, re.I): out.append(('password or key', key))
            if key == 'd' and v.isdigit() and hashlib.sha256(v.encode()).hexdigest() not in PUBLIC_D_SHA: out.append(('private key', 'RSA number d'))
    walk(j, '')
    return out

def listen_ok(folder):
    """A listen address in the settings must be 127.0.0.1. Without the file the programs listen there by themselves; a file without the line is not taken as that."""
    out = []
    for p in ('Horizon', 'SVO'):
        f = os.path.join(folder, p, 'static', 'MultiServerLibrary.json')
        if not os.path.exists(f): continue
        try: v = json.load(open(f, encoding='utf-8-sig')).get('listen_ip')
        except (OSError, ValueError): v = None
        if v != '127.0.0.1': out.append((p + '/static/MultiServerLibrary.json', 'listen address', repr(v)))
    return out

def check(folder, server='server', names=None):
    """[(file, what, sample)] of a folder. server: the sub-folder that has the game server, '' when it is the folder itself."""
    names = pc_names() if names is None else names; bad = []
    for d, sub, files in os.walk(folder):
        for f in files:
            p = os.path.join(d, f); rel = os.path.relpath(p, folder).replace('\\', '/')
            given = server and rel == invitation.NAME  # the one invitation that is meant for everybody
            for what, pat in BAD_NAME:
                if re.search(pat, rel.lower()) and not given: bad.append((rel, what, ''))
            for what, _, pat in names:
                if pat.search(rel.encode()): bad.append((rel, what + ' in the file name', ''))
            data = open(p, 'rb').read()
            if given and invitation.wrong(data): bad.append((rel, 'invitation that is not for everybody', invitation.wrong(data)))
            bad += [(rel, w, s) for w, s in look(data, names)]
            for i, b in enumerate(embedded(data) if f.lower().endswith(('.dll', '.exe')) else ()):
                bad += [('%s (inside, no. %d)' % (rel, i), w, s) for w, s in look(b, names)]
            if zipfile.is_zipfile(p):
                with zipfile.ZipFile(p) as z:
                    for n in z.namelist(): bad += [(rel + '!' + n, w, s) for w, s in look(z.read(n), names)]
            if re.match((re.escape(server) + '/' if server else '') + r'(Horizon|SVO)/static/[^/]+\.json$', rel): bad += [(rel, w, s) for w, s in settings(rel, data)]
    s = os.path.join(folder, server)
    if os.path.isdir(os.path.join(s, 'Horizon')): bad += listen_ok(s)
    if server and os.path.isfile(os.path.join(folder, 'K2XPC.exe')):  # a player's package says under which license the fork's changes are
        said = lambda p: open(p, 'rb').read().replace(b'\r', b'')
        p = os.path.join(folder, 'LICENSE.txt')
        if not os.path.isfile(p) or said(p) != said(ROOT + '/LICENSE'): bad.append(('LICENSE.txt', 'missing, or not the LICENSE of the sources', ''))
        else: bad = [b for b in bad if b[:2] != ('LICENSE.txt', 'git user.name')]  # its copyright line names the owner, who chose to; only there, and only word for word
    g = os.path.join(folder, 'game')
    if server and os.path.isdir(g) and os.listdir(g): bad.append(('game/', 'built game code', ', '.join(os.listdir(g))[:80]))
    return bad

def report(bad):
    for f, what, s in bad: print('  %s: %s%s' % (f, what, ' [' + s + ']' if s else ''))
    return 1 if bad else 0

if __name__ == '__main__':
    if len(sys.argv) < 2: sys.exit('usage: package_check.py FOLDER [--server]')
    b = check(sys.argv[1], '' if '--server' in sys.argv else 'server')
    print('%s: %s' % (sys.argv[1], '%d problem(s)' % len(b) if b else 'nothing found')); sys.exit(report(b))
