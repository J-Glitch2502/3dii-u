"""3Dii U Builder: turns your own 3DS game dumps into games for your Wii U, installed with WUP Installer GX2.

Double-click "3Dii U Builder.pyw", or run the standalone app make_app.py builds. The window is gui.py and ui/Main.qml; the build is pipeline.py.
The standalone app is one program for all of it: run with --pipeline it's the build, and given a .py file it runs that script, the way the build
runs a few of the repository's tools with sys.executable."""
import json
import os
import runpy
import sys

FROZEN = getattr(sys, 'frozen', False)
HERE = os.path.dirname(os.path.abspath(__file__))


def app_folder():
    """where the standalone app keeps its engine and _internal: beside its executable, or on a Mac in the .app's Resources (as updater.running_from)"""
    folder = os.path.dirname(os.path.abspath(sys.executable))
    if sys.platform == 'darwin' and os.path.basename(folder) == 'MacOS':
        return os.path.join(os.path.dirname(folder), 'Resources')
    return folder


def find_root():
    """the build engine: this source tree, the standalone app's own engine/ folder (make_app.py), or else the 3DS-WiiU-Recomp folder it sits in"""
    if not FROZEN:
        return os.path.dirname(HERE)
    d = app_folder()
    if os.path.isfile(os.path.join(d, 'engine', 'tools', 'win', 'build3ds.py')):
        return os.path.join(d, 'engine')
    for _ in range(8):
        if os.path.isfile(os.path.join(d, 'tools', 'win', 'build3ds.py')):
            return d
        d = os.path.dirname(d)
    return ''


def plain_path(path):
    """devkitPPC's gcc and assembler open files through Windows' ANSI functions: a character outside the PC's code page (a user name such as
    Łukasz or 山田, in every path under C:\\Users\\<name>) reaches them as '?', and the build can't find its own files. A folder whose path
    isn't plain ASCII can use 8.3 names for those components, or its original name if it survives the ANSI code page. An empty result
    means neither name works. Look up each component because GetShortPathNameW can keep a short Unicode name as it is."""
    if os.name != 'nt' or path.isascii():
        return path
    try:
        import ctypes
        from ctypes import wintypes
        os.makedirs(path, exist_ok=True)

        class Found(ctypes.Structure):
            _fields_ = [('attributes', wintypes.DWORD), ('times', wintypes.FILETIME * 3), ('size', wintypes.DWORD * 2),
                        ('reserved', wintypes.DWORD * 2), ('name', ctypes.c_wchar * 260), ('short', ctypes.c_wchar * 14)]
        kernel = ctypes.windll.kernel32
        kernel.FindFirstFileW.argtypes = [wintypes.LPCWSTR, ctypes.POINTER(Found)]
        kernel.FindFirstFileW.restype = wintypes.HANDLE
        kernel.FindClose.argtypes = [wintypes.HANDLE]
        full = os.path.abspath(path)
        drive, rest = os.path.splitdrive(full)
        plain = drive + os.sep
        for name in [n for n in rest.split(os.sep) if n]:
            if not name.isascii():
                found = Found()
                handle = kernel.FindFirstFileW(os.path.join(plain, name), ctypes.byref(found))
                if handle in (None, wintypes.HANDLE(-1).value):
                    break
                kernel.FindClose(handle)
                name = found.short
                if not name:
                    break
            plain = os.path.join(plain, name)
        else:
            if plain.isascii() and os.path.samefile(full, plain):
                return plain
    except (AttributeError, OSError, ValueError):
        pass
    if path.encode('mbcs', errors='replace').decode('mbcs') == path:
        return path
    return ''


def short_path(engine, work):
    """devkitPPC's gcc can't open a header whose path passes 260 characters, and it reaches its C++ headers through bin/../lib/gcc/...
    ../../../../, some 140 characters past the app's folder: an app kept in a deep folder couldn't compile. So the build goes through a
    directory junction in the work folder, which needs no administrator and moves with the app. Without one, the app's own path."""
    if os.name != 'nt' or 'THREEDII_ROOT' in os.environ:  # a build the app started inherits the window's choice
        return engine
    import hashlib
    name = 'e' + hashlib.sha256(os.fsencode(os.path.normcase(os.path.realpath(engine)))).hexdigest()[:6]
    link = os.path.join(work, name)
    try:
        if not os.path.lexists(link):
            os.makedirs(work, exist_ok=True)
            import _winapi
            _winapi.CreateJunction(engine, link)
        if os.path.isdir(link) and os.path.samefile(engine, link):
            return link
    except OSError:
        pass
    return engine


def fresh_cache(engine, work):
    """The work folder keeps the compiled runtime for the next game, and build3ds recompiles a file only when its source is newer than its
    object. A newer app's sources can be older than objects an earlier app compiled there, so with another engine the cache starts over."""
    try:
        with open(os.path.join(engine, 'stamp.txt')) as f:  # make_app.py writes one into each engine
            stamp = f.read()
    except FileNotFoundError:  # older/source engines without a stamp keep their existing behavior
        return
    # This runs before pipeline's output checks, including when changing the selected build folder.
    sys.path.insert(0, os.path.join(find_root(), 'tools', 'win'))
    from objcache import _checked
    work, _ = _checked(work, directory=True)
    mark, _ = _checked(work / 'engine_stamp.txt')
    cache, existing = _checked(work / 'build_win_builder', directory=True)
    if os.path.isfile(mark):
        with open(mark) as f:
            if f.read() == stamp:
                return
    import shutil
    import tempfile
    # Check the entire old tree before deletion: a nested alias must not escape this cache.
    pending = [cache] if existing is not None else []
    while pending:
        folder = pending.pop()
        _checked(folder, directory=True)
        with os.scandir(folder) as entries:
            for entry in entries:
                directory = entry.is_dir(follow_symlinks=False)
                _checked(entry.path, directory=directory)
                if directory:
                    pending.append(entry.path)
    _checked(cache, directory=True)
    shutil.rmtree(cache, ignore_errors=True)
    if os.path.lexists(cache):
        raise OSError(f'Old compiled files are still in {cache}. Close other Builder windows and try again.')
    _checked(work, directory=True)
    os.makedirs(work, exist_ok=True)
    fd, temporary = tempfile.mkstemp(prefix='engine_stamp.', suffix='.tmp', dir=work)
    try:
        with os.fdopen(fd, 'w') as f:
            f.write(stamp)
        _checked(mark)
        os.replace(temporary, mark)
    finally:
        if os.path.lexists(temporary):
            os.unlink(temporary)


def chosen_build():
    """the folder the player chose for building games (the window's settings, gui.py's settings_file), if it is still there"""
    try:
        base = os.environ.get('APPDATA') if os.name == 'nt' else os.path.join(os.path.expanduser('~'), '.config')  # as gui.settings_file
        with open(os.path.join(base or HERE, '3Dii U Builder', 'settings.json'), encoding='utf-8') as f:
            p = json.load(f).get('build_folder') or ''
        return p if os.path.isdir(p) else ''
    except (OSError, ValueError, AttributeError):
        return ''


def use_engine(root):
    """With its own engine the app brings its toolchain too, and builds in a folder of the user's: its own folder may be read-only."""
    if root and os.path.basename(root) == 'engine':
        base = os.environ.get('LOCALAPPDATA') or os.path.join(os.path.expanduser('~'), '.local', 'share')
        work = os.path.join(base, '3Dii U Builder')
        work = os.environ.setdefault('THREEDII_WORK', plain_path(work) or work)  # the engine's junction (short_path) goes in it
        build = chosen_build()
        os.environ.setdefault('THREEDII_BUILD', (plain_path(build) or build) if build else work)  # the big build files, pipeline.BUILD
        root = short_path(root, work)
        os.environ.setdefault('THREEDII_DEVKITPRO', os.path.join(root, 'devkitpro').replace('\\', '/'))
        os.environ.setdefault('THREEDII_SHADERGEN', os.path.join(root, 'bin', 'shadergen' + ('.exe' if os.name == 'nt' else '')))
    os.environ.setdefault('THREEDII_ROOT', root)  # pipeline.py reads these, and the build's own processes inherit them


PYTHON_FLAGS = ('-B', '-E', '-I', '-O', '-OO', '-P', '-S', '-s', '-u')  # python.exe's own options, which the build's scripts pass along


def hand_over():
    """An app with a downloaded update opens that version's window instead (updater.py), so the folder the person unzipped is never changed.
    Holding Shift while it starts opens this one."""
    if not FROZEN:
        return
    try:
        import updater
        args = sys.argv[1:]
        while args and args[0] in PYTHON_FLAGS:
            args = args[1:]
        shift = False
        if os.name == 'nt':
            import ctypes
            shift = ctypes.windll.user32.GetAsyncKeyState(0x10) & 0x8000
        if updater.may_hand_over(args, os.environ) and not shift:
            exe = updater.current(updater.own_tag())
            if exe and updater.hand_over(exe, sys.argv[1:]):
                sys.exit(0)
        updater.hold_version()  # a downloaded version, in any mode: its folder mustn't be cleared away while it runs
    except Exception:  # an update must never stop the app starting as itself
        pass


def quiet_children():
    """The standalone app is a windowed program with no console to hand down, so every compiler the build starts would open a console
    window of its own: they're started without one."""
    if os.name != 'nt' or not FROZEN:
        return
    import subprocess
    start = subprocess.Popen.__init__

    def init(self, *args, creationflags=0, **kw):
        start(self, *args, creationflags=creationflags | 0x08000000, **kw)  # CREATE_NO_WINDOW
    subprocess.Popen.__init__ = init


def run_script(argv):
    """python.exe's part for the standalone app: the script runs as __main__ with its own folder first on the path"""
    sys.argv = list(argv)
    sys.path.insert(0, os.path.dirname(os.path.abspath(argv[0])))
    runpy.run_path(argv[0], run_name='__main__')


def headless(work):
    """The build and the scripts write to the window's log, never to the screen: an error is printed and ends the process. Left alone, the
    standalone app would show it in a box of its own and wait there for someone to close it, with the build hanging behind it."""
    try:
        quiet_children()
        # The window reads this as UTF-8. Left to Windows, Python writes the PC's own code page, and the first character that lacks (the ★
        # in Kumamon's name, the ™ in Street Fighter's: two testers, 2026-11-11) ends the build with an encoding error.
        for s in (sys.stdout, sys.stderr):
            if s:
                s.reconfigure(encoding='utf-8', errors='backslashreplace')
        work()
    except SystemExit:
        raise
    except BaseException:
        import traceback
        traceback.print_exc()
        sys.stdout and sys.stdout.flush()
        sys.exit(1)


def unpacked_whole():
    """A zip unpacked only in part (Windows' Extract All stops at a path it finds too long, an antivirus takes a file) makes an app that fails
    in ways no tester can read. make_app.py writes down how many files the app has; fewer here means some never arrived."""
    if not FROZEN:
        return True
    app = app_folder()
    try:
        with open(os.path.join(app, '_internal', 'files.txt')) as f:
            want = int(f.read())
    except (OSError, ValueError):
        return False
    return sum(len(fs) for _, _, fs in os.walk(app)) >= want  # more is fine: the build's scripts may leave caches


def one_version():
    """A new app unzipped over an older one, or its .exe copied into the old folder, runs the new build steps on the old engine, and fails in
    ways no tester can read (a tester's Bloo Kid 2, 2026-11-11). make_app.py gives the app and its engine the same stamp."""
    app = app_folder()
    if not FROZEN or not os.path.isdir(os.path.join(app, 'engine')):
        return True
    try:
        with open(os.path.join(app, '_internal', 'stamp.txt')) as f, open(os.path.join(app, 'engine', 'stamp.txt')) as g:
            return f.read() == g.read()
    except OSError:
        return False


MISSING = ('Some of its files are missing.\n\nUnzip the whole zip again, into a short folder such as C:\\Games: Windows can\'t unzip into deep '
           'folders and skips files there. If it happens again, check whether your antivirus removed any of them.')
MIXED = ('This folder holds parts of two versions of the app.\n\nDelete the folder, then unzip the whole new zip into an empty one: don\'t unzip '
         'a new version over an old one. Your games and settings are kept elsewhere and stay.')
DAMAGED = ('The downloaded update is damaged, so it was set aside.\n\nStart 3Dii U Builder again: the version you had opens, and can download '
           'the update afresh.')


def cannot_start(why=MISSING):
    """said before Qt loads, as Qt may be what's missing. A downloaded update that is damaged is set aside, so the app the person unzipped
    opens next time instead of handing over to it again."""
    try:
        import updater
        if FROZEN and updater.runs_from_home() and updater.set_aside():
            why = DAMAGED
    except Exception:  # the damage may include updater.py itself
        pass
    title = '3Dii U Builder can\'t start'
    if os.name == 'nt':
        import ctypes
        ctypes.windll.user32.MessageBoxW(None, why, title, 0x10)
    elif sys.platform == 'darwin':
        import subprocess
        subprocess.run(['/usr/bin/osascript', '-e', 'on run argv', '-e', 'display alert (item 1 of argv) message (item 2 of argv) as critical',
                        '-e', 'end run', title, why])
    else:  # Linux: the terminal it was started from, and a dialog where the desktop has one
        print(why, file=sys.stderr)
        import shutil
        import subprocess
        for argv in (['zenity', '--error', '--title', title, '--text', why], ['kdialog', '--title', title, '--error', why]):
            if shutil.which(argv[0]):
                subprocess.run(argv)
                break
    sys.exit(1)


# where Linux distributions keep their trusted certificates: Debian, Ubuntu, Arch and Manjaro; Fedora and RHEL; Arch, Manjaro and Alpine;
# openSUSE; CentOS; OpenELEC. macOS has /etc/ssl/cert.pem
CA_BUNDLES = ('/etc/ssl/certs/ca-certificates.crt', '/etc/pki/tls/certs/ca-bundle.crt', '/etc/ssl/cert.pem', '/etc/ssl/ca-bundle.pem',
              '/etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem', '/etc/pki/tls/cacert.pem')
CA_DIRS = ('/etc/ssl/certs', '/etc/pki/tls/certs')


def system_certificates(environ=None, exists=os.path.exists):
    """The Linux app carries the OpenSSL of the PC it was built on (Fedora), which looks for the trusted certificates where Fedora keeps
    them: on Manjaro every HTTPS download (the compatibility list, covers, SteamGridDB) failed its certificate check (a tester, 2026-12-05).
    So the system's own certificates are named in SSL_CERT_FILE and SSL_CERT_DIR, which OpenSSL reads, unless the person set them. The app
    and every process it starts inherit them. Windows' Python asks Windows itself, and a source checkout uses the system's own Python."""
    environ = os.environ if environ is None else environ
    if os.name == 'nt' or not FROZEN:
        return
    if 'SSL_CERT_FILE' not in environ:
        found = next((p for p in CA_BUNDLES if exists(p)), None)
        if found:
            environ['SSL_CERT_FILE'] = found
    if 'SSL_CERT_DIR' not in environ:
        found = next((p for p in CA_DIRS if exists(p)), None)
        if found:
            environ['SSL_CERT_DIR'] = found


SAFE_MODE = '(safe mode)'  # in the name of the copy of the app that starts without the graphics card (make_app.py)
CS_WINDOW = '3Dii U Builder (C#).exe'  # service.WINDOW_EXE: the window on Windows since 2.1.0


def open_cs_window():
    """On Windows the C# window is the app's window: "3Dii U Builder.exe" opens the one beside it and ends, so a desktop shortcut, the
    folder a person unzipped, and an older Qt app's in-app update (its hand-over starts this exe and sees it end cleanly) all land in it.
    The window starts this exe again with --service for the building. Safe mode ("3Dii U Builder (safe mode).exe", for a PC where the C#
    window draws badly), a missing C# window, or one that won't start: the Qt window."""
    if os.name != 'nt' or not FROZEN or SAFE_MODE in os.path.basename(sys.executable).lower():
        return
    cs = os.path.join(os.path.dirname(os.path.abspath(sys.executable)), CS_WINDOW)
    if not os.path.isfile(cs):
        return
    try:
        import subprocess
        import updater
        env = updater.fresh_env()  # not this exe's bootloader state, which the window's own Builder must not inherit
        if updater.HANDED_OVER in os.environ:
            env[updater.HANDED_OVER] = os.environ[updater.HANDED_OVER]  # so it doesn't hand over again
        subprocess.Popen([cs] + [a for a in sys.argv[1:] if a not in PYTHON_FLAGS], env=env, creationflags=0x00000008)  # DETACHED_PROCESS
    except Exception:  # the Qt window then opens instead
        return
    sys.exit(0)


def main():
    system_certificates()
    hand_over()
    use_engine(find_root())
    while len(sys.argv) > 1 and sys.argv[1] in PYTHON_FLAGS:
        del sys.argv[1]
    if len(sys.argv) > 1 and sys.argv[1] == '--pipeline':
        if sys.stdout:
            sys.stdout.reconfigure(line_buffering=True)
        sys.argv = [os.path.join(HERE, 'pipeline.py')] + sys.argv[2:]

        def build():
            import pipeline
            pipeline.main()
        headless(build)
    elif len(sys.argv) > 1 and sys.argv[1] == '--service':  # the Builder for the C# window (service.py): no Qt window of its own
        if not unpacked_whole():
            cannot_start()
        import service
        sys.exit(service.serve())
    elif len(sys.argv) > 1 and sys.argv[1].endswith('.py'):
        argv = sys.argv[1:]
        headless(lambda: run_script(argv))
    else:
        open_cs_window()
        if FROZEN and SAFE_MODE in os.path.basename(sys.executable).lower():
            # "3Dii U Builder (safe mode).exe": drawn by Qt's software painter, which never asks the graphics card's driver (a white,
            # "Not Responding" window on players' AMD cards, 2026-12-01). A variable set by hand still wins, and Settings can change it.
            os.environ.setdefault('QT_QUICK_BACKEND', 'software')
        if not unpacked_whole():
            cannot_start()
        if not one_version():
            cannot_start(MIXED)
        try:
            import gui
        except ImportError as e:  # a file the count can't miss: one an antivirus emptied, say
            if not FROZEN:
                raise
            cannot_start(f'{MISSING}\n\n({e})')
        sys.exit(gui.run())


if __name__ == '__main__':
    main()
