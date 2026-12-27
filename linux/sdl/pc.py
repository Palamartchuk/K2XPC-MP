# stands in for pkg-config while SDL is configured here: every package of the sysroot is there
import sys,os
P={'wayland-client':('1.22.0','-lwayland-client'),'wayland-cursor':('1.22.0','-lwayland-cursor'),'wayland-egl':('18.1.0','-lwayland-egl'),'egl':('1.5','-lEGL'),'xkbcommon':('1.0.3','-lxkbcommon'),'libdecor-0':('0.2.2','-ldecor-0'),'dbus-1':('1.12.28','-ldbus-1'),'alsa':('1.2.4','-lasound'),'libpulse':('14.2','-lpulse'),'libpipewire-0.3':('0.3.65','-lpipewire-0.3'),'libudev':('247','-ludev'),'fribidi':('1.0.8','-lfribidi'),'libthai':('0.1.28','-lthai')}
I={'libdecor-0':'libdecor-0','dbus-1':'dbus-1.0','libpipewire-0.3':'pipewire-0.3','fribidi':'fribidi'}
a=sys.argv[1:]; o=[x for x in a if x.startswith('-')]; n=[]
import re
for x in a:
    if not x.startswith('-'): n+=re.findall(r'[A-Za-z][\w.\-]*',re.sub(r'[<>=]+\s*[\d.]+','',x))
if '--version' in o: print('0.29.2'); sys.exit()
if any(x not in P for x in n): sys.exit(1)
R=os.environ.get('SDLR','')+'/build/linux/sysroot/usr/'
inc=[R+'include/'+I[x] for x in n if x in I]+([R+'include/spa-0.2'] if 'libpipewire-0.3' in n else [])+([R+'../../sdl3/inc'] if 'dbus-1' in n else [])
s=' '.join(o)
if '--modversion' in s: print('\n'.join(P[x][0] for x in n))
elif '--cflags' in s: print(' '.join('-I'+i for i in inc) if 'only-other' not in s else '')
elif '--libs-only-L' in s: print('-L'+R+'lib/x86_64-linux-gnu')
elif '--libs' in s: print(' '.join(P[x][1] for x in n))
elif '--variable' in s: print('')
