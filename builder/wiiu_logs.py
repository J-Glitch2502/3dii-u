"""What 3Dii U games left on the Wii U to find a problem by, fetched over the network (ftpiiu, as wiiu_ftp.py) into a folder and a zip on the PC,
for a playtest or bug report: a photo of a crash screen (Kirby: Planet Robobot's "Out of memory", 2026-12-17) says much less than the log.

- the crash reports on the SD card, sd:/wiiu/3dii-u/reports/<program id>_<time>.bin, each written when a game stops on a CPU exception or a stall
  (frontend_wiiu.cpp recovery_prepare). An empty one is made at every start and left empty when nothing went wrong: those are skipped.
- each game's log, log.txt and the run before's log.txt.prev, which a game keeps in its own save storage (/vol/save/common): on the Wii U's
  NAND or USB storage, which ftpiiu only shows with "Allow access to system files" on in its settings. A measuring build keeps it on the card,
  sd:/3dii-u/<title id>/log.txt.

Nothing on the console is changed or removed."""
import ftplib
import os
import posixpath
import time
import zipfile

import wiiu_ftp

REPORTS = 'wiiu/3dii-u/reports'      # on the card
MEASURED = '3dii-u'                  # on the card: <title id>/log.txt
LOG_NAMES = ('log.txt', 'log.txt.prev')
# where ftpiiu puts the console's own storage when it may show it (its versions differ), each holding usr/save/00050000/<title low>/user
SYSTEM_ROOTS = ('/storage_mlc', '/storage_usb', '/fs/vol/storage_mlc01', '/fs/vol/storage_usb01', '/vol/storage_mlc01', '/vol/storage_usb01')
SAVES = 'usr/save/00050000'


class Result:
    def __init__(self, folder):
        self.folder, self.zip, self.reports, self.logs, self.system = folder, '', 0, 0, False

    def sentences(self):
        """what the window says when it's done, a sentence at a time (each translated on its own: gui.App.translate)"""
        said = ['Fetched {logs} game logs and {reports} crash reports.'.replace('{logs}', str(self.logs)).replace('{reports}', str(self.reports))
                if self.reports or self.logs else 'No game logs or crash reports were found on the Wii U.']
        if not self.system:
            said.append('Game logs are kept in the Wii U\'s own storage: turn on "Allow access to system files" in ftpiiu\'s settings to fetch them too.')
        return said


def listing(ftp, path):
    """the names in a folder on the console, with their sizes where the server says (None where it doesn't); {} for no such folder"""
    try:
        return {posixpath.basename(name): facts.get('size') and int(facts['size']) for name, facts in ftp.mlsd(path, ['size', 'type'])
                if name not in ('.', '..')}
    except ftplib.error_perm as e:
        if not str(e).startswith('500') and not str(e).startswith('502'):
            return {}
    try:  # a server without MLSD
        return {posixpath.basename(name): None for name in ftp.nlst(path) if posixpath.basename(name) not in ('.', '..')}
    except ftplib.error_perm:
        return {}


def download(ftp, path, to):
    """a file of the console's into `to`; its size, 0 for none there"""
    os.makedirs(os.path.dirname(to), exist_ok=True)
    try:
        with open(to + '.part', 'wb') as f:
            ftp.retrbinary('RETR ' + path, f.write)
    except ftplib.error_perm:
        os.remove(to + '.part')
        return 0
    os.replace(to + '.part', to)
    return os.path.getsize(to)


def fetch(host, dest, names=None, progress=None):
    """everything there is into a new folder in `dest`, then that folder zipped beside it; `names` gives a Wii U title id (16 hex digits, lower
    case) the game's name, for the folders. Raises wiiu_ftp.SendError for a console that doesn't answer."""
    names = names or {}
    say = progress or (lambda text: None)
    ftp, card = wiiu_ftp.connect(host)
    folder = os.path.join(dest, time.strftime('Wii U logs %Y-%m-%d %H-%M-%S'))
    got = Result(folder)
    try:
        say('Looking for crash reports...')
        reports = posixpath.join(card, REPORTS)
        for name, size in sorted(listing(ftp, reports).items()):
            if name.endswith('.bin') and size != 0 and download(ftp, posixpath.join(reports, name), os.path.join(folder, 'crash reports', name)):
                got.reports += 1
        for title, _ in sorted(listing(ftp, posixpath.join(card, MEASURED)).items()):
            got.logs += fetch_logs(ftp, posixpath.join(card, MEASURED, title), os.path.join(folder, label(title, names)))
        say('Looking for game logs...')
        for root in SYSTEM_ROOTS:
            titles = listing(ftp, posixpath.join(root, SAVES))
            if not titles:
                continue
            got.system = True
            storage = 'USB' if 'usb' in root else 'NAND'
            for title in sorted(titles):
                common = posixpath.join(root, SAVES, title, 'user', 'common')
                got.logs += fetch_logs(ftp, common, os.path.join(folder, label('00050000' + title, names) + f' ({storage})'))
    finally:
        try:
            ftp.quit()
        except wiiu_ftp.FTP_ERRORS:
            ftp.close()
    if got.reports or got.logs:
        got.zip = folder + '.zip'
        with zipfile.ZipFile(got.zip, 'w', zipfile.ZIP_DEFLATED) as z:
            for here, _, files in os.walk(folder):
                for f in files:
                    z.write(os.path.join(here, f), os.path.relpath(os.path.join(here, f), dest))
    return got


def fetch_logs(ftp, path, to):
    """log.txt and log.txt.prev of one game's folder on the console, if it has them"""
    there = listing(ftp, path)
    return sum(1 for name in LOG_NAMES if name in there and download(ftp, posixpath.join(path, name), os.path.join(to, name)))


def label(title_id, names):
    """a game's folder name: its name where the library knows it, and its Wii U title id"""
    title_id = title_id.lower()
    name = names.get(title_id, '')
    safe = ''.join(c for c in name if c not in '<>:"/\\|?*').strip()
    return f'{safe} [{title_id}]' if safe else title_id


def wiiu_names(library):
    """the Wii U title ids the library's games can have been built with, to their names: wup_update.native_base_id's 1D and 1E ids, which put the
    3DS game's unique number in bits 8..23, and the 3D ids of builds before it, which put it in the low 24 bits"""
    names = {}
    for game in library:
        try:
            tid = int(game.get('id', ''), 16)
        except ValueError:
            continue
        unique = (tid >> 8) & 0xFFFFF
        name = game.get('name', '')
        prefix = 0x1E if unique >= 0xF0000 else 0x1D
        names[f'{0x0005000000000000 | prefix << 24 | (unique & 0xFFFF) << 8:016x}'] = name
        names[f'{0x000500003D000000 | unique:016x}'] = name
    return names
