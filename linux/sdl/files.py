# from the sysroot's archive: the desktop's libraries by the names programs ask for, a D-Bus header, and the old wayland-scanner (a newer one writes calls that Wayland before 1.20 does not have)
import re, shutil, sys, tarfile
B = 'build/linux/sdl3/'; W = re.compile(r'(?:^|/)lib/x86_64-linux-gnu/(lib(?:X11|Xext|Xcursor|Xi|Xfixes|Xrandr|Xss|Xtst|wayland-client|wayland-cursor|wayland-egl|decor-0|xkbcommon|pulse|asound|pipewire-0\.3|dbus-1|udev|fribidi|thai|drm|gbm|EGL)\.so\.\d+)(?:\.[\d.]+)?$')
with tarfile.open('build/linux/dl/sysroot/sniper-sysroot.tar.gz', 'r|gz') as t:
    for m in t:
        if not m.isreg(): continue
        g = W.search(m.name); to = B + 'sys/' + g[1] if g else B + 'inc/dbus/dbus-arch-deps.h' if m.name.endswith('x86_64-linux-gnu/dbus-1.0/include/dbus/dbus-arch-deps.h') else B + 'wp/wayland-scanner' if m.name.endswith('bin/wayland-scanner') else None
        if to: open(to, 'wb').write(t.extractfile(m).read())
shutil.copyfile('build/linux/sysroot/lib/x86_64-linux-gnu/libgcc_s.so.1', B + 'sys/libgcc_s.so')
