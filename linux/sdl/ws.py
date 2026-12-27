# stands in for wayland-scanner: its output was made on the Deck (gen/)
import sys,os,shutil
if '--version' in sys.argv: sys.stderr.write('wayland-scanner 1.22.0'); sys.exit()
mode,x,out=sys.argv[-3:]; b=os.path.basename(x)[:-4]; shutil.copyfile(os.path.join(os.environ['SDLR']+'/build/linux/sdl3','gen',b+('-client-protocol.h' if mode=='client-header' else '-protocol.c')),out)
