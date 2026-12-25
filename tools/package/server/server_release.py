# The game server for online play (Horizon and SVO of MultiServer3, changed for Killzone 2; GPLv3), made ready to give to others.
#   server_release.py build REPO COMMIT OUT [--settings DIR]   exports the two programs' source from that commit, builds it into OUT and writes OUT/BUILD.json
#   server_release.py release REPO BUILD DIR                   makes DIR/<name>.zip (programs, notices) and DIR/<name>-source.zip (exactly their source)
#   server_release.py lay SERVER DEST                          copies a released server folder into a package (make_package.sh, SERVER=)
#   server_release.py source SRC OUT                           builds from an unpacked source archive (what others use; needs the .NET SDK only)
# Only files on the list in kind() go out. Keys, logs, databases or addresses in the folder stop everything: they mean it was used, not just built.
import hashlib, json, os, re, shutil, subprocess, sys, tempfile, xml.etree.ElementTree as ET, zipfile

HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE, os.path.dirname(HERE)]
import package_check as pc

PROGRAMS = ('Horizon', 'SVO'); UPSTREAM = 'https://github.com/GitHubProUser67/MultiServer3'
SETTINGS = {'Horizon': ('MultiServerLibrary', 'db.config', 'horizon', 'medius', 'dme', 'muis', 'nat', 'bwps', 'ebootdefs'), 'SVO': ('MultiServerLibrary', 'db.config', 'svo')}
TOP = ('BUILD.json', 'LICENSE', 'README.txt', 'CHANGES.txt', 'NOTICES.txt', 'k2mp-admin', 'k2mp-admin.cmd')
SETTINGS_DIR = 'K2XPC/static'  # in the server's repository: <this>/Horizon/*.json and <this>/SVO/*.json

def stop(*lines): sys.exit('\n'.join(['server_release: ' + lines[0]] + ['  ' + l for l in lines[1:]]))
def sha(p): return hashlib.sha256(open(p, 'rb').read()).hexdigest()
def write(p, t): os.makedirs(os.path.dirname(p), exist_ok=True); open(p, 'w', encoding='utf-8', newline='\n').write(t)
def files(d): return sorted(os.path.relpath(os.path.join(a, f), d).replace('\\', '/') for a, _, fs in os.walk(d) for f in fs)
def git(repo, *a, raw=False):
    r = subprocess.run(['git', '-C', repo, *a], capture_output=True)
    if r.returncode: stop('git %s: %s' % (a[0], r.stderr.decode(errors='replace').strip()))
    return r.stdout if raw else r.stdout.decode('utf-8', 'replace')

def deps(folder, prog): return json.load(open('%s/%s/%s.deps.json' % (folder, prog, prog), encoding='utf-8-sig'))
def owners(d):
    """{file name, lower case: package or project it comes from} of a deps.json."""
    out = {}
    for target in d['targets'].values():
        for lib, v in target.items():
            for k in ('runtime', 'native', 'resources', 'runtimeTargets'):
                for f in v.get(k, ()): out.setdefault(f.split('/')[-1].lower(), lib)
    return out

def kind(rel, own):
    """Is this file one that goes out? own: {program: owners()}."""
    if rel in TOP: return True
    p = rel.split('/')
    if p[0] == 'licenses' and len(p) <= 4 and rel.endswith('.txt'): return True
    if p[0] not in PROGRAMS: return False
    if len(p) == 3 and p[1] == 'static': return p[2].endswith('.json') and p[2][:-5] in SETTINGS[p[0]]
    if len(p) != 2: return False
    return p[1] in [p[0] + x for x in ('.exe', '.dll', '.deps.json', '.runtimeconfig.json')] or p[1].endswith(('.dll', '.exe')) and p[1].lower() in own[p[0]]

def choose(folder):
    """The files of a server folder that go out; stops on anything that must never be there."""
    for p in PROGRAMS:
        for f in ('%s/%s.exe', '%s/%s.dll', '%s/%s.deps.json'):
            if not os.path.isfile(os.path.join(folder, f % (p, p))): stop('%s is missing in %s' % (f % (p, p), folder))
    own = {p: owners(deps(folder, p)) for p in PROGRAMS}; all_ = files(folder)
    os.environ['CHECK_FOLDERS'] = os.environ.get('CHECK_FOLDERS', '') + ';' + os.path.dirname(os.path.abspath(folder))
    bad = pc.check(folder, '')
    if bad: stop('%s is not fit to be given to others:' % folder, *['%s: %s%s' % (f, w, ' [%s]' % s[:100] if s else '') for f, w, s in bad])
    keep = [f for f in all_ if kind(f, own)]; left = [f for f in all_ if f not in keep]
    if left: print('left out, not on the list: ' + ', '.join(left[:20]) + (' and %d more' % (len(left) - 20) if len(left) > 20 else ''))
    return keep

def built_from(folder, keep=None):
    """BUILD.json of a build, after comparing every file with what was built."""
    try: b = json.load(open(folder + '/BUILD.json', encoding='utf-8'))
    except OSError: stop('%s has no BUILD.json: it was not built by "server_release.py build", so nobody can say which source it is' % folder)
    wrong = [f for f, h in b['files'].items() if not os.path.isfile(folder + '/' + f) or sha(folder + '/' + f) != h]
    wrong += [f for f in (keep or ()) if f.split('/')[0] in PROGRAMS and f not in b['files']]
    if wrong: stop('changed since it was built from %s:' % b['commit'][:12], *wrong[:20])
    for p in PROGRAMS:  # the compiler wrote the commit into the program itself
        data = open('%s/%s/%s.dll' % (folder, p, p), 'rb').read()
        if b['commit'].encode() not in data: stop('%s.dll does not name commit %s' % (p, b['commit'][:12]))
    return b

# ---- source ----
def projects(repo, commit):
    """The folders of the two programs and of every project they use, from the project files of that commit."""
    todo = ['Servers/%s/%s.csproj' % (p, p) for p in PROGRAMS]; done = []; single = set()
    while todo:
        f = todo.pop()
        if f in done: continue
        done.append(f)
        for tag, r in re.findall(r'<(\w+)\s+(?:Include|Project)="((?:\.\.[\\/])[^"]+)"', git(repo, 'show', '%s:%s' % (commit, f))):
            r = os.path.normpath(os.path.join(os.path.dirname(f), r.replace('\\', '/'))).replace('\\', '/')
            if tag == 'ProjectReference': todo.append(r)
            else: single.add(r.split('*')[0].rstrip('/'))  # a file or folder of another project, compiled or copied by this one
    folders = {os.path.dirname(f) for f in done}
    return sorted(folders | {f for f in single if not any(f.startswith(d + '/') for d in folders)})

def source_paths(repo, commit):
    top = git(repo, 'ls-tree', '--name-only', commit).split('\n')
    return projects(repo, commit) + [f for f in top if f in ('LICENSE', 'README.md', 'K2XPC', 'global.json', 'Directory.Build.props', 'Directory.Build.targets', 'Directory.Packages.props') or f.lower() == 'nuget.config']

def changes(repo, commit):
    base = git(repo, 'merge-base', commit, 'origin/main').strip()
    log = git(repo, 'log', '--reverse', '--date=short', '--format=%ad  %h  %s', '%s..%s' % (base, commit)).strip()
    stat = git(repo, 'diff', '--name-status', base, commit, '--', *source_paths(repo, commit)).strip()
    if not log: stop('commit %s has no changes over MultiServer3 %s' % (commit[:12], base[:12]))
    return ('This is a modified version of MultiServer3 (%s), commit %s.\nIt was changed for Killzone 2 and K2XPC-MP; it is not the original, and its authors have nothing to do with the changes.\n'
            'Source of this version: commit %s, in the -source archive that belongs to it. License: GNU GPL version 3, see LICENSE.\n\nChanges, by date:\n%s\n\nFiles changed (A added, M modified, D deleted):\n%s\n'
            % (UPSTREAM, base, commit, log, stat))

def export(repo, commit, out):
    """The source archive as git makes it: only what is in the commit, the commit's name in the archive's comment."""
    subprocess.run(['git', '-C', repo, 'archive', '--format=zip', '-o', out, commit, '--', *source_paths(repo, commit)], check=True)
    with zipfile.ZipFile(out) as z: assert z.comment.decode() == commit

# ---- build ----
def publish(src, out, commit, settings=None):
    if os.path.isdir(out) and os.listdir(out): stop('%s is not empty' % out)
    src = os.path.abspath(src); out = os.path.abspath(out); os.makedirs(out, exist_ok=True); jobs = []; tmp = tempfile.mkdtemp(prefix='k2srv')
    for p in PROGRAMS:  # each in a copy, so that both can run at once
        s = os.path.join(tmp, p); shutil.copytree(src, s)
        # no names of folders in the programs, no debug symbols, the commit in the version
        jobs.append((p, subprocess.Popen(['dotnet', 'publish', 'Servers/%s/%s.csproj' % (p, p), '-c', 'Release', '-r', 'win-x64', '--self-contained', '-p:DebugType=none',
            '-p:DebugSymbols=false', '-p:Deterministic=true', '-p:PathMap=%s=/src' % s, '-p:SourceRevisionId=' + commit, '-p:IncludeSourceRevisionInInformationalVersion=true', '-p:EnableSourceControlManagerQueries=false', '-p:UseSharedCompilation=false', '-nodeReuse:false', '-o', os.path.join(tmp, 'out' + p)],
            cwd=s, stdout=open(os.path.join(tmp, p + '.txt'), 'w'), stderr=subprocess.STDOUT)))
    for p, j in jobs:
        if j.wait(): stop('%s did not build, see %s' % (p, os.path.join(tmp, p + '.txt')), *re.findall(r'.*\berror\b.*', open(os.path.join(tmp, p + '.txt'), errors='replace').read())[:5])
    for p in PROGRAMS:
        own = {p: owners(json.load(open(os.path.join(tmp, 'out' + p, p + '.deps.json'), encoding='utf-8-sig')))}
        for f in files(os.path.join(tmp, 'out' + p)):
            if '/' not in f and kind(p + '/' + f, own): os.makedirs(out + '/' + p, exist_ok=True); shutil.copy(os.path.join(tmp, 'out' + p, f), out + '/' + p)
        s = os.path.join(settings or os.path.join(src, SETTINGS_DIR), p); s = os.path.join(s, 'static') if os.path.isdir(os.path.join(s, 'static')) else s
        if not os.path.isdir(s) and (settings or not os.path.isdir(os.path.dirname(s))): stop('no settings for %s in %s of the source: give --settings (for a test)' % (p, SETTINGS_DIR))
        os.makedirs(out + '/' + p + '/static')
        for f in SETTINGS[p]:
            if os.path.isfile('%s/%s.json' % (s, f)): shutil.copy('%s/%s.json' % (s, f), '%s/%s/static/' % (out, p))
    sdk = subprocess.run(['dotnet', '--version'], capture_output=True, text=True, cwd=src).stdout.strip()
    write(out + '/BUILD.json', json.dumps({'commit': commit, 'upstream': UPSTREAM, 'dotnet_sdk': sdk, 'settings': 'not from the commit, test only' if settings else 'commit', 'files': {f: sha(out + '/' + f) for f in files(out)}}, indent=1))
    shutil.rmtree(tmp, ignore_errors=True)  # made by this call
    print('built %s from %s' % (out, commit[:12]))

def build(repo, commit, out, settings=None):
    commit = git(repo, 'rev-parse', '--verify', commit + '^{commit}').strip(); tmp = tempfile.mkdtemp(prefix='k2src')
    export(repo, commit, tmp + '/s.zip')
    with zipfile.ZipFile(tmp + '/s.zip') as z: z.extractall(tmp + '/s')
    publish(tmp + '/s', out, commit, settings); shutil.rmtree(tmp, ignore_errors=True)

# ---- notices ----
FAMILY = [('SQLitePCLRaw.', 'Apache-2.0'), ('Microsoft.EntityFrameworkCore', 'Microsoft.EntityFrameworkCore'), ('Microsoft.Data.Sqlite', 'Microsoft.EntityFrameworkCore'), ('DotNetty.', 'DotNetty'), ('SimdJsonSharp.', 'SimdJsonSharp.Bindings')]
ALSO = {'KeraLua': ('Lua', 'lua54.dll is Lua 5.4'), 'SimdJsonSharp.Bindings': ('SimdJsonNative', 'SimdJsonNative.dll is simdjson')}
def package_notice(lib, cache):
    """(licence, copyright, [(file name, text)]) of a NuGet package, from the package itself; its own text from licenses/ when it has none; None when neither is there."""
    name, ver = lib.split('/'); d = os.path.join(cache, name.lower(), ver.lower()); spec = [f for f in (os.listdir(d) if os.path.isdir(d) else ()) if f.endswith('.nuspec')]
    if not spec: return None
    meta = {e.tag.split('}')[-1]: e for e in ET.parse(os.path.join(d, spec[0])).iter()}; text = lambda k: (meta[k].text or '').strip() if k in meta else ''
    texts = [(f, open(os.path.join(d, f), encoding='utf-8-sig', errors='replace').read()) for f in sorted(os.listdir(d)) if re.match(r'(licen[sc]e|third-?party-?notices?|copying|notice)', f, re.I) and os.path.isfile(os.path.join(d, f))]
    expr = text('license') if 'license' in meta and meta['license'].get('type') == 'expression' else ''
    if not any(re.match('licen|copying', f, re.I) for f, _ in texts):
        own = next((os.path.join(HERE, 'licenses', n + '.txt') for n in [name] + [b for a, b in FAMILY if name.startswith(a)] if os.path.isfile(os.path.join(HERE, 'licenses', n + '.txt'))), None)
        if own: texts.append(('LICENSE', open(own, encoding='utf-8').read()))
        elif expr in ('MIT', 'Apache-2.0'): texts.append(('LICENSE', '%s\n\n%s' % (text('copyright') or 'Copyright: ' + text('authors'), open('%s/licenses/%s.txt' % (HERE, expr), encoding='utf-8').read())))
        else: return None
    if name in ALSO: texts.append(('LICENSE-' + ALSO[name][0], ALSO[name][1] + ':\n\n' + open('%s/licenses/%s.txt' % (HERE, ALSO[name][0]), encoding='utf-8').read()))
    return expr or text('licenseUrl').replace('https://aka.ms/deprecateLicenseUrl', '') or 'see its text', text('copyright') or text('authors'), texts

def source_notices(src):
    """Licence files and the different copyright headers of the source the two programs are made of."""
    heads = {}
    for f in files(src):
        if not f.endswith('.cs'): continue
        t = open(os.path.join(src, f), encoding='utf-8-sig', errors='replace').read(6000)
        blocks = re.findall(r'/\*.*?\*/|(?:^[ \t]*//[^\n]*\n)+', t, re.S | re.M)
        for b in blocks:
            if re.search(r'copyright|SPDX|licen[sc]ed? (to|under)', b, re.I): heads.setdefault(re.sub(r'\s+', ' ', b), (b.strip(), []))[1].append(f)
    lic = [f for f in files(src) if '/' in f and re.search(r'(^|/)licen[sc]e[^/]*$', f, re.I) and not f.endswith('.cs')]
    return lic, list(heads.values())

def notices(folder, keep, src, out):
    """Writes licenses/ and NOTICES.txt; stops when a shipped library, also one packed inside a program, has none."""
    cache = os.environ.get('NUGET_PACKAGES') or os.path.expanduser('~/.nuget/packages'); used = {}; missing = []
    for p in PROGRAMS:
        d = deps(folder, p); own = owners(d); libs = d['libraries']; data = open('%s/%s/%s.dll' % (folder, p, p), 'rb').read()
        names = [f.split('/')[1] for f in keep if f.startswith(p + '/') and f.count('/') == 1 and f.endswith(('.dll', '.exe'))]
        packed = [x.decode() for x in set(re.findall(rb'costura\.([a-z0-9_.\-]+?\.dll)\.compressed', data))]
        if data.count(b'costura.') and not packed: stop('cannot read the names of the libraries packed in %s.dll' % p)
        for n in names + packed:
            lib = own.get(n.lower())
            if n.lower() == 'costura.dll': lib = 'Costura.Fody/' + costura_version(src, p)
            elif not lib and n.lower() in (p.lower() + '.dll', p.lower() + '.exe'): lib = p + '/'
            if not lib:  # projects that DepsFixer.ps1 takes out of the list
                lib = next((k for k in libs if k.split('/')[0].lower() == n[:-4].lower()), None) or next((os.path.basename(x) + '/' for x in source_projects(src) if assembly(src, x).lower() == n[:-4].lower()), None)
            if lib and lib.split('/')[0] in PROGRAMS: lib = lib.split('/')[0] + '/'
            if not lib: missing.append('%s/%s: which library is it?' % (p, n)); continue
            used.setdefault(lib, set()).add(n)
    rows = []; own_projects = {assembly(src, x).lower() for x in source_projects(src)} | {os.path.basename(x).lower() for x in source_projects(src)}
    for lib in sorted(used, key=str.lower):
        name, ver = lib.split('/')
        if name.lower() in own_projects: rows.append((name, '', 'part of this server\'s source (GPLv3; parts of others: licenses/source)', '')); continue
        if name.startswith('runtimepack.'): lib = name[12:] + '/' + ver; name = lib.split('/')[0]
        n = package_notice(lib, cache)
        if not n or not any(t.strip() for _, t in n[2]): missing.append('%s (%s): no licence text' % (lib, ', '.join(sorted(used.get(lib, ['runtime']))[:3]))); continue
        for f, t in n[2]: write('%s/licenses/%s/%s.txt' % (out, name, re.sub(r'\.(txt|md)$', '', f, flags=re.I)), t)
        rows.append((name, ver, n[0], n[1]))
    if missing: stop('shipped without a notice:', *missing)
    lic, heads = source_notices(src)
    for f in lic: write('%s/licenses/source/%s.txt' % (out, re.sub(r'[/ ]', '_', re.sub(r'\.(txt|md)$', '', f, flags=re.I))), open(os.path.join(src, f), encoding='utf-8-sig', errors='replace').read())
    write(out + '/licenses/source/copyright_headers.txt', '\n\n'.join('%s\n\n%s' % ('In: ' + ', '.join(fs[:3]) + (' and %d more files' % (len(fs) - 3) if len(fs) > 3 else ''), b) for b, fs in heads) + '\n')
    write(out + '/NOTICES.txt', 'The game server (Horizon and SVO) is under the GNU General Public License, version 3: LICENSE. What was changed: CHANGES.txt.\nIt contains these works of others. Their texts are in licenses/<name>/; those of parts taken over in source form in licenses/source/.\n\n'
        + ''.join('%s %s\n    %s%s\n' % (a, v, l, '\n    ' + c if c else '') for a, v, l, c in rows)
        + '\nThe .NET runtime is Microsoft\'s. The .NET SDK may have cut out of its libraries what a program does not use; nothing else in it was changed. Most of it is under the MIT License. On Windows a few of its files, among them coreclr.dll and\nMicrosoft.DiaSymReader.Native.amd64.dll, and the Universal C Runtime (ucrtbase.dll, api-ms-win-*.dll) are under Microsoft\'s own terms:\n'
        'https://github.com/dotnet/core/blob/main/license-information-windows.md and https://dotnet.microsoft.com/dotnet_library_license.htm\n')
    return len(rows)

def source_projects(src): return [os.path.dirname(f) for f in files(src) if f.endswith('.csproj')]
def project_file(src, folder): d = os.path.join(src, folder); return os.path.join(d, next(f for f in os.listdir(d) if f.endswith('.csproj')))
def assembly(src, folder):
    m = re.search(r'<AssemblyName>([^<]+)', open(project_file(src, folder), encoding='utf-8-sig').read()); return m.group(1) if m else os.path.basename(project_file(src, folder))[:-7]
def costura_version(src, p): return re.search(r'Costura\.Fody"\s+Version="([^"]+)', open(project_file(src, 'Servers/' + p), encoding='utf-8-sig').read()).group(1)

README = '''Game server for Killzone 2 online, for K2XPC-MP: Horizon and SVO of MultiServer3, changed (CHANGES.txt).
A separate program under the GNU General Public License, version 3 (LICENSE), without any warranty. Works of others in it: NOTICES.txt.

K2XPC-MP starts and stops it. It listens on 127.0.0.1, this PC only, until its owner changes that in the launcher.
Without the launcher: k2mp-admin makes invitations, lists, removes and bans players, opens and closes the server.
Its keys and certificates are made on this PC at the first start. Never give them, or this folder after use, to others.

Source: commit %s, in the archive %s
offered in the same place as this one, with the script that builds it.
'''
BUILDING = '''Source of the game server for K2XPC-MP: MultiServer3 %s
Only the two programs used, Horizon and SVO, and the projects they are made of. What was changed: CHANGES.txt.

To build it on Windows you need the .NET SDK %s (dotnet.microsoft.com) and Python 3. In this folder:

    python build/server_release.py source . ..\\server

The libraries come from nuget.org, in the versions the project files name. The result is ..\\server, as in the binary archive
without NOTICES.txt and licenses/.
'''

def release(repo, folder, out, test=False):
    keep = choose(folder); b = built_from(folder, keep); commit = b['commit']
    if b['settings'] != 'commit' and not test: stop('the settings are not from the commit, so the source would not be complete (--test makes archives named TEST)')
    if git(repo, 'rev-parse', '--verify', commit + '^{commit}').strip() != commit: stop('commit?')
    date = git(repo, 'show', '-s', '--format=%cd', '--date=format:%Y%m%d', commit).strip()
    name = ('TEST-' if test else '') + 'K2XPC-MP-server-%s-%s' % (date, commit[:8]); os.makedirs(out, exist_ok=True); done = [os.path.join(out, name + x) for x in ('.zip', '-source.zip')]
    for f in done:
        if os.path.exists(f): stop('%s exists already' % f)
    tmp = tempfile.mkdtemp(prefix='k2rel')
    export(repo, commit, tmp + '/source.zip')
    with zipfile.ZipFile(tmp + '/source.zip') as z: z.extractall(tmp + '/src')
    top = tmp + '/bin/' + name
    for f in keep:
        if f.split('/')[0] in PROGRAMS or f == 'BUILD.json': os.makedirs(os.path.dirname(top + '/' + f), exist_ok=True); shutil.copy(folder + '/' + f, top + '/' + f)
    shutil.copy(tmp + '/src/LICENSE', top + '/LICENSE')
    for f in ('k2mp-admin', 'k2mp-admin.cmd'):  # the commands for a host without the launcher
        if os.path.exists(tmp + '/src/K2XPC/' + f): shutil.copy(tmp + '/src/K2XPC/' + f, top + '/' + f)
    if 'GNU GENERAL PUBLIC LICENSE' not in open(top + '/LICENSE', encoding='utf-8').read(400) or os.path.getsize(top + '/LICENSE') < 30000: stop('LICENSE is not the full text of the GPLv3')
    ch = changes(repo, commit); write(top + '/CHANGES.txt', ch); write(top + '/README.txt', README % (commit, name + '-source.zip')); n = notices(folder, keep, tmp + '/src', top)
    extra = tmp + '/extra'; write(extra + '/CHANGES.txt', ch); write(extra + '/BUILDING.txt', BUILDING % (commit, b['dotnet_sdk'])); write(extra + '/COMMIT', commit + '\n')
    shutil.copytree(HERE + '/licenses', extra + '/build/licenses')
    for f in (os.path.abspath(__file__), pc.__file__): shutil.copy(f, extra + '/build/')
    bad = pc.check(top, '') + pc.check(extra, '') + [(f, w, s) for f, w, s in pc.check(tmp + '/src', '') if 'this PC' in w or 'name' in w or 'git' in w]
    if bad: stop('found in what would be given out:', *['%s: %s [%s]' % x for x in bad[:20]])
    with zipfile.ZipFile(done[0], 'w', zipfile.ZIP_DEFLATED) as z:
        z.comment = commit.encode()
        for f in files(tmp + '/bin'): z.write(tmp + '/bin/' + f, f)
    with zipfile.ZipFile(tmp + '/source.zip') as a, zipfile.ZipFile(done[1], 'w', zipfile.ZIP_DEFLATED) as z:
        z.comment = commit.encode()
        for i in a.infolist():
            if not i.is_dir() and i.filename not in files(extra): z.writestr(name + '-source/' + i.filename, a.read(i))
        for f in files(extra): z.write(extra + '/' + f, name + '-source/' + f)
    verify(*done); shutil.rmtree(tmp, ignore_errors=True)
    print('%d libraries with notices, commit %s' % (n, commit[:12])); [print('%s  %.1f MB  %s' % (f, os.path.getsize(f) / 1e6, sha(f))) for f in done]

def verify(binary, source):
    """Both archives name one commit, and the program inside the first does too."""
    with zipfile.ZipFile(binary) as b, zipfile.ZipFile(source) as s:
        f = lambda z, e: z.read(next(n for n in z.namelist() if n.split('/', 1)[1] == e))
        c = {b.comment.decode(), s.comment.decode(), json.loads(f(b, 'BUILD.json'))['commit'], f(s, 'COMMIT').decode().strip()}
        if len(c) != 1 or any(c_.encode() not in f(b, '%s/%s.dll' % (p, p)) for p in PROGRAMS for c_ in c): stop('the archives do not name the same commit: %s' % ', '.join(c))

def lay(folder, dest):
    keep = choose(folder); built_from(folder, keep)
    for f in ('LICENSE', 'CHANGES.txt', 'NOTICES.txt', 'README.txt'):
        if f not in keep: stop('%s is missing in %s: unpack the archive "release" made and give that folder' % (f, folder))
    for f in keep: os.makedirs(os.path.dirname(os.path.join(dest, f)), exist_ok=True); shutil.copy(os.path.join(folder, f), os.path.join(dest, f))
    print('server: %d files' % len(keep))

if __name__ == '__main__':
    a = sys.argv[1:]; st = None; test = '--test' in a
    if test: a.remove('--test')
    if '--settings' in a: i = a.index('--settings'); st = os.path.abspath(a[i + 1]); del a[i:i + 2]
    if a[:1] == ['build'] and len(a) == 4: build(*a[1:], st)
    elif a[:1] == ['release'] and len(a) == 4: release(*a[1:], test)
    elif a[:1] == ['lay'] and len(a) == 3: lay(*a[1:])
    elif a[:1] == ['verify'] and len(a) == 3: verify(*a[1:]); print('same commit')
    elif a[:1] == ['source'] and len(a) == 3: publish(a[1], a[2], open(os.path.join(a[1], 'COMMIT')).read().strip(), st)
    else: sys.exit('usage: server_release.py build REPO COMMIT OUT [--settings DIR] | release REPO BUILD DIR [--test] | lay SERVER DEST | verify ZIP SOURCEZIP | source SRC OUT')
