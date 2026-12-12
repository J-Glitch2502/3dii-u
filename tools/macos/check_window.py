"""Opens a packaged Builder's window on this Mac's real screen and saves what it draws, page by page: there is no Mac here to look at it on.
  "<app's executable>" tools/macos/check_window.py <folder for the pictures>
The settings are a throwaway copy."""
import os
import sys
import tempfile
import time

out = os.path.abspath(sys.argv[1])
os.makedirs(out, exist_ok=True)
import gui  # noqa: E402
import shiboken6  # noqa: E402
from PySide6.QtCore import QCoreApplication  # noqa: E402
from PySide6.QtQuick import QQuickWindow  # noqa: E402

settings = os.path.join(tempfile.mkdtemp(), 'settings.json')
gui.settings_file = lambda: settings
gui.save_settings({'language': 'en', 'setup_done': True, 'news_seen': gui.NEWS_VERSION})
qt, engine, state = gui.create(['check'])
assert engine.rootObjects(), 'the window did not load'
win = shiboken6.wrapInstance(shiboken6.getCppPointer(engine.rootObjects()[0])[0], QQuickWindow)
win.show()


def wait(seconds):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        QCoreApplication.processEvents()
        time.sleep(0.01)


wait(4)
for page in ('games', 'game', 'builds', 'compat', 'settings', 'help'):
    win.setProperty('page', page)
    wait(1.5)
    assert win.grabWindow().save(os.path.join(out, page + '.png')), page
print('drawn with', win.rendererInterface().graphicsApi().name, 'on', qt.platformName(), '; cards:', gui.sd_cards(), flush=True)
os._exit(0)
