# test_release.py [BUILD]: plants keys, logs, addresses and folders of this PC in a small made-up server folder and in a package, and wants each one caught.
# BUILD, a real server_release.py build, adds the check of libraries packed inside a program. Everything happens in a new temporary folder.
import hashlib, json, os, shutil, subprocess, sys, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); T = ROOT + '/tools/package'
sys.dont_write_bytecode = True; sys.path[:0] = [T, T + '/server']
import package_check as pc, server_release as sr

tmp = tempfile.mkdtemp(prefix='k2test'); failed = 0; C = 'ab' * 20; n = 0
def put(d, f, b): p = os.path.join(d, f); os.makedirs(os.path.dirname(p), exist_ok=True); open(p, 'wb').write(b if isinstance(b, bytes) else b.encode())
def stamp(d): put(d, 'BUILD.json', json.dumps({'commit': C, 'settings': 'commit', 'files': {f: sr.sha(d + '/' + f) for f in sr.files(d) if f.split('/')[0] in sr.PROGRAMS}}))
def server():
    global n; n += 1; d = '%s/s%d/server' % (tmp, n)
    for p in sr.PROGRAMS:
        put(d, p + '/%s.exe' % p, 'MZ'); put(d, p + '/%s.dll' % p, 'MZ 1.0.0+' + C); put(d, p + '/Lib.dll', 'MZ')
        put(d, p + '/%s.deps.json' % p, json.dumps({'targets': {'x': {'Lib/1.0.0': {'runtime': {'lib/Lib.dll': {}}}}}, 'libraries': {}})); put(d, p + '/%s.runtimeconfig.json' % p, '{}')
        put(d, p + '/static/MultiServerLibrary.json', '{"listen_ip": "127.0.0.1"}')
    for f in ('LICENSE', 'CHANGES.txt', 'NOTICES.txt', 'README.txt'): put(d, f, f)
    stamp(d); return d
def run(d): return subprocess.run([sys.executable, '-B', T + '/server/server_release.py', 'lay', d, d + '_out'], capture_output=True, text=True, errors='replace')
def result(name, ok, note=''):
    global failed; failed += not ok; print('%s  %s%s' % ('ok  ' if ok else 'FAIL', name, '' if ok else '\n' + note))
def caught(name, word, change, restamp=True):
    d = server(); change(d)
    if restamp: stamp(d)
    r = run(d); result(name, r.returncode != 0 and word in r.stderr + r.stdout and not os.path.exists(d + '_out'), r.stdout + r.stderr)

d = server(); put(d, 'Horizon/notes.md', 'x'); r = run(d)
result('a clean server goes through, an unknown file stays behind', r.returncode == 0 and not os.path.exists(d + '_out/Horizon/notes.md') and os.path.exists(d + '_out/SVO/Lib.dll'), r.stdout + r.stderr)
PEM = '-----BEGIN RSA %s KEY-----\nMIIEowIBAAKCAQEAt3sYq0c9Vf0y8mXw1mP2n5v7k9d1a2b3c4d5e6f7g8h9i0\n' % 'PRIVATE'
user = os.environ['USERNAME']; here = ROOT.replace('/', '\\')
for name, word, f, b in [
    ('private key by its name', 'private key', 'SVO/static/SSL/MultiServer_rootca_privkey.pem', 'x'), ('private key in a .txt', 'private key inside', 'Horizon/a.txt', PEM),
    ('private key in a program, UTF-16', 'private key inside', 'Horizon/Lib.dll', b'MZ\0' + PEM.encode('utf-16-le')), ('.pfx', 'certificate', 'SVO/static/SSL/SVO.pfx', 'x'),
    ('log', 'log', 'Horizon/logs/Horizon.log', 'x'), ('database', 'database', 'Horizon/static/medius.db', 'x'), ('players', 'players', 'Horizon/static/players.json', '{}'), ('host.json', 'players or addresses', 'host.json', '{}'),
    ('.pdb', 'debug', 'SVO/SVO.pdb', 'x'), ('listens on every address', 'other than 127.0.0.1', 'SVO/static/MultiServerLibrary.json', '{"listen_ip": "0.0.0.0"}'),
    ('listen address not said', 'listen address', 'SVO/static/MultiServerLibrary.json', '{}'), ('address of a PC', 'other than 127.0.0.1', 'Horizon/static/medius.json', '{"MEDIUSIp": "192.168.0.7"}'),
    ('password', 'password', 'Horizon/static/db.config.json', '{"DatabasePassword": "x1"}'), ('RSA number', 'RSA', 'Horizon/static/dme.json', '{"Key": {"d": "123456789"}}'),
    ('folder of this PC in a program', 'folder of this PC', 'Horizon/Lib.dll', b'MZ\0' + (here + '\\obj\\x').encode()), ('the same, UTF-16 at an odd byte', 'folder of this PC', 'Horizon/Lib.dll', b'MZ\0' + (here + '\\obj').encode('utf-16-le')),
    ('the same, as Git Bash writes it', 'folder of this PC', 'Horizon/a.txt', '/' + here[0].lower() + here[2:].replace('\\', '/') + '/x'), ('user name', 'user name', 'Horizon/a.txt', 'C:\\Users\\%s\\x' % user)]:
    caught(name, word, lambda d: put(d, f, b))
caught('library changed after the build', 'changed since', lambda d: put(d, 'SVO/Lib.dll', 'MZ other'), False)
caught('no BUILD.json', 'no BUILD.json', lambda d: os.remove(d + '/BUILD.json'), False)
caught('program that names no commit', 'does not name commit', lambda d: put(d, 'SVO/SVO.dll', 'MZ'))
caught('no notices', 'NOTICES.txt is missing', lambda d: os.remove(d + '/NOTICES.txt'))

# a package: game code, saves
def package(f, b): d = '%s/p%d' % (tmp, len(os.listdir(tmp))); put(d, 'K2XPC.exe', 'MZ'); put(d, 'LICENSE.txt', open(ROOT + '/LICENSE', 'rb').read()); os.makedirs(d + '/game'); f and put(d, f, b); return {w for _, w, _ in pc.check(d)}
result('a clean package goes through', not package('', ''))
result('the name in the license only there', bool(package('README.txt', open(ROOT + '/LICENSE', 'rb').read())))
OWNER = subprocess.run(['git', '-C', ROOT, 'config', 'user.name'], capture_output=True, text=True).stdout.strip()
for t, ok in (('https://github.com/%s/K2XPC-MP#join=', True), ('https://raw.githubusercontent.com/%s/K2XPC-MP/main/online/server.txt', True), ('https://github.com/%s/other', False), ('https://github.com/%s/K2XPC-MP2', False), ('by %s', False), ('https://github.com/x/%s/K2XPC-MP', False)):
    for enc in ('utf-8', 'utf-16-le'): result('the owner in "%s", %s' % (t, enc), (not package('x.dll', b'MZ\0' + (t % OWNER).encode(enc))) == ok)
result('package with another license', bool(package('LICENSE.txt', 'x')))
d = '%s/nolicense' % tmp; put(d, 'K2XPC.exe', 'MZ'); result('package without the license', any(f == 'LICENSE.txt' for f, _, _ in pc.check(d)))
GIVEN = 'invitations/K2XPC-MP.k2invite'; inv = lambda **k: json.dumps({'k2invite': 2, 'server': {'name': 'S', 'address': 'a.example', 'entry': k.pop('entry', 'open')}, 'code': '', 'until': 0} | k)
result('package with an open server for everybody', not package(GIVEN, inv()))
for what, f, b in (('a code', GIVEN, inv(code='A' * 26)), ('a last day', GIVEN, inv(until=2000000000)), ('a closed server', GIVEN, inv(entry='code')), ('no invitation', GIVEN, 'x'), ('another name', 'invitations/x.k2invite', inv())): result('package with an invitation: ' + what, bool(package(f, b)))
take = lambda b: (put(tmp, 'in.k2invite', b), subprocess.run([sys.executable, '-B', T + '/invitation.py', tmp + '/in.k2invite', tmp + '/out.k2invite'], capture_output=True, text=True).returncode)[1]
result('an invitation for the package loses its code', take(inv(code='A' * 26, until=2000000000)) == 0 and not pc.invitation.wrong(open(tmp + '/out.k2invite', 'rb').read())); result('that of a closed server is refused', take(inv(entry='code')) != 0)
for f in ('game/k2xpc_game.dll', 'x/EBOOT.elf', 'x/added_data_ps3.psarc', 'userdata/save.bin', 'k2xpc.cfg'): result('package with ' + f, bool(package(f, 'x')))

# a library without a licence
cache = tmp + '/nuget'; os.environ['NUGET_PACKAGES'] = cache
put(cache, 'lib/1.0.0/lib.nuspec', '<package><metadata><id>Lib</id><authors>A</authors></metadata></package>'); src = tmp + '/src'
for p in sr.PROGRAMS: put(src, 'Servers/%s/%s.csproj' % (p, p), '<Project/>')
d = server(); keep = [f for f in sr.files(d)]
def notices():
    try: return sr.notices(d, keep, src, tmp + '/n')
    except SystemExit as e: return str(e)
r = notices(); result('library without a licence', 'without a notice' in str(r) and 'Lib/1.0.0' in str(r), str(r))
put(cache, 'lib/1.0.0/LICENSE.txt', 'the text'); r = notices(); result('the same library with its licence', isinstance(r, int) and os.path.isfile(tmp + '/n/licenses/Lib/LICENSE.txt'), str(r))
put(d, 'SVO/Extra.dll', 'MZ'); keep.append('SVO/Extra.dll'); r = notices(); result('library nobody knows', 'Extra.dll: which library' in str(r), str(r))

if len(sys.argv) > 1:  # a library inside a real program (Costura)
    data = open(sys.argv[1] + '/Horizon/Horizon.dll', 'rb').read(); k = sum(b[:2] == b'MZ' for b in pc.embedded(data)); print('      %d libraries inside Horizon.dll' % k)
    result('all libraries inside are read', data.count(b'costura.') == 0 or k + 1 >= len({x for x in __import__('re').findall(rb'costura\.[\w.\-]+?\.dll\.compressed', data)}))
shutil.rmtree(tmp, ignore_errors=True)
print('%d failed' % failed); sys.exit(failed > 0)
