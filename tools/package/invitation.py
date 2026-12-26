# invitation.py FILE OUT: takes an invitation of a server that is open to everybody (.k2invite, made with INVITE in the launcher or k2mp-admin) for a package
# (make_package.sh, INVITATION=FILE). Every new player is offered that server at the first start (docs/ONLINE.md, "A server that comes with the package").
# The code and the last day are left out: an open server needs no code, and with one only so many players would get in.
import json, sys

NAME = 'invitations/K2XPC-MP.k2invite'  # packaged() in launcher_online.cpp

def wrong(data):
    """What speaks against giving this file to everybody; empty: nothing."""
    try: j = json.loads(data.decode('utf-8-sig')); s = j['server']; v, code, until, entry = j['k2invite'], j['code'], j['until'], s['entry']
    except (ValueError, KeyError, TypeError): return 'not an invitation of version 2'
    if v != 2: return 'not an invitation of version 2'
    if entry != 'open': return 'its server is not open to everybody'
    return 'it has a code or a last day' if code or until else ''

if __name__ == '__main__':
    if len(sys.argv) != 3: sys.exit('usage: invitation.py FILE OUT')
    data = open(sys.argv[1], 'rb').read()
    try: j = json.loads(data.decode('utf-8-sig')); j['code'] = ''; j['until'] = 0; data = (json.dumps(j, indent=2, ensure_ascii=False) + '\n').encode()
    except (ValueError, TypeError): pass
    if w := wrong(data): sys.exit('%s: %s' % (sys.argv[1], w))
    open(sys.argv[2], 'wb').write(data); print('invitation: %s at %s' % (j['server'].get('name'), j['server'].get('address')))
