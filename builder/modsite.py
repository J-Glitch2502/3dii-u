"""Mods from GameBanana (gamebanana.com), looked up and downloaded from the window through the site's open API: nothing is sent but the game's
name, what the player searches for and the numbers of what they click. A mod the site marks for its content (nudity, gore and such) isn't
listed, nor is a file its virus check didn't pass. A download is checked against the size and MD5 the site gives, and one that isn't a .zip is
unpacked with the system's own tar (Windows and macOS have libarchive's, which reads .7z and .rar; the Linux app
brings its own, as many distributions have none)."""
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import unicodedata
import urllib.error
import urllib.parse
import urllib.request
from concurrent.futures import ThreadPoolExecutor

import covers

API = 'https://gamebanana.com/apiv11/'
HEADERS = {'User-Agent': '3DiiU-Builder'}
TIMEOUT = 20
BIGGEST = 2 << 30
KINDS = ('.zip', '.7z', '.rar')
UNSAID = {'the', 'a', 'for', 'nintendo', '3ds', 'and'}  # words a name may have on one side alone


class SiteError(Exception):
    """what went wrong, in words for the player"""


class Stopped(Exception):
    pass


def ours(url):
    """whether an address is GameBanana's own, over https"""
    u = urllib.parse.urlsplit(url)
    host = (u.hostname or '').lower()
    return u.scheme == 'https' and (host == 'gamebanana.com' or host.endswith('.gamebanana.com'))


class OnSite(urllib.request.HTTPRedirectHandler):
    """a download is passed on to one of the site's file servers: to no one else's"""
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        if not ours(newurl):
            raise SiteError('GameBanana passed the download on to another site, so it was stopped.')
        return super().redirect_request(req, fp, code, msg, headers, newurl)


def open_url(url):
    if not ours(url):
        raise SiteError('That address isn\'t GameBanana\'s.')
    return urllib.request.build_opener(OnSite).open(urllib.request.Request(url, headers=HEADERS), timeout=TIMEOUT)


def ask(path, opener=open_url, **query):
    try:
        with opener(API + path + ('?' + urllib.parse.urlencode(query) if query else '')) as r:
            said = json.loads(r.read(16 << 20))
    except (OSError, ValueError) as e:
        raise SiteError('GameBanana can\'t be reached. Check the internet connection and try again.') from e
    if not isinstance(said, dict):
        raise SiteError('GameBanana answered something the Builder doesn\'t know.')
    return said


def words(name):
    plain = ''.join(c for c in unicodedata.normalize('NFKD', name) if not unicodedata.combining(c)).lower()
    return re.findall(r'[a-z0-9]+', re.sub(r"['’™®]", '', plain))


def same_game(name, theirs):
    """how surely the site's game is this one: 2 for a name that also says 3DS, 1 for the same name, 0 otherwise. A pair that shares a page
    (Pokemon Omega Ruby and Alpha Sapphire) is each of the two."""
    a, b = set(words(name)) - UNSAID, set(words(theirs)) - UNSAID
    if not a:
        return 0
    pair = a < b and 'pokemon' in a and len(a) > 1 and 'and' in words(theirs) and (len(a) > 2 or not a & {'sun', 'moon'} or 'ultra' not in b)
    return (2 if '3ds' in words(theirs) else 1) if a == b or pair else 0


def games(names, opener=open_url):
    """the site's games these names may mean, as dicts of id and name, best first; and the id of the one it surely is, or None"""
    found = {}
    for name in names:
        for r in ask('Util/Search/Results', opener, _sModelName='Game', _sOrder='best_match', _sSearchString=' '.join(words(name)), _nPage=1).get('_aRecords', []):
            found.setdefault(r['_idRow'], r['_sName'])
        best = max(found, key=lambda i: same_game(name, found[i]), default=None)
        if best is not None and same_game(name, found[best]):
            return [dict(id=i, name=found[i]) for i in sorted(found, key=lambda i: i != best)][:8], best
    return [dict(id=i, name=n) for i, n in found.items()][:8], None


def picture(record, folder, opener=open_url):
    """the path of a mod's first screenshot, small, downloaded once; '' without one"""
    for image in (record.get('_aPreviewMedia') or {}).get('_aImages', []):
        name = image.get('_sFile220') or image.get('_sFile100')
        if not name:
            continue
        stem = os.path.join(folder, 'gb_' + re.sub(r'\W', '_', name.rsplit('.', 1)[0]))
        try:
            kept = covers.kept(stem)
            if not kept:
                with opener(image['_sBaseUrl'] + '/' + name) as r:
                    kept = covers.keep(r.read(4 << 20), stem)
            return kept or ''
        except (OSError, SiteError, KeyError):
            return ''
    return ''


def page(game, number=1, search='', folder=None, opener=open_url):
    """one page of a game's mods, the most downloaded first (or the best match for a search): (mods, whether there are more)"""
    if search:
        said = ask('Util/Search/Results', opener, _sModelName='Mod', _sOrder='best_match', _idGameRow=game, _sSearchString=search, _nPage=number)
    else:
        said = ask('Mod/Index', opener, **{'_nPerpage': 15, '_nPage': number, '_sSort': 'Generic_MostDownloaded', '_aFilters[Generic_Game]': game})
    records = [r for r in said.get('_aRecords', []) if r.get('_bHasFiles') and not r.get('_bHasContentRatings') and r.get('_sInitialVisibility', 'show') == 'show']
    with ThreadPoolExecutor(6) as pool:
        pictures = list(pool.map(lambda r: picture(r, folder, opener), records)) if folder else [''] * len(records)
    mods = [dict(id=r['_idRow'], name=r['_sName'], by=(r.get('_aSubmitter') or {}).get('_sName', ''), kind=(r.get('_aRootCategory') or {}).get('_sName', ''),
                 picture=p) for r, p in zip(records, pictures)]
    return mods, not (said.get('_aMetadata') or {}).get('_bIsComplete', True)


def files(mod, opener=open_url):
    """a mod's downloads the Builder can open: dicts of id, file, size, md5, about"""
    found = []
    for f in ask(f'Mod/{int(mod)}/ProfilePage', opener).get('_aFiles') or []:
        if (f.get('_sAvResult') == 'clean' and f.get('_sAnalysisResult') == 'ok' and not f.get('_bIsArchived')
                and f['_sFile'].lower().endswith(KINDS) and 0 < f['_nFilesize'] <= BIGGEST):
            found.append(dict(id=f['_idRow'], file=f['_sFile'], size=f['_nFilesize'], md5=f['_sMd5Checksum'], about=f.get('_sDescription') or f.get('_sVersion') or ''))
    return found


def unpacker():
    """libarchive's tar, or None, and the environment to run it in (None: this process's own)"""
    if os.name == 'nt':
        return os.path.join(os.environ.get('SystemRoot', r'C:\Windows'), 'System32', 'tar.exe'), None
    if sys.platform == 'darwin':
        return shutil.which('bsdtar') or '/usr/bin/tar', None
    env = dict(os.environ, LC_ALL='C.UTF-8')  # without a UTF-8 locale it stops at a name with an accent
    inside = getattr(sys, '_MEIPASS', None)
    own = os.path.join(inside, 'bsdtar') if inside else ''  # make_app.py: with the libraries it needs beside it
    if os.path.isfile(own):
        env['LD_LIBRARY_PATH'] = inside
        return own, env
    return shutil.which('bsdtar'), env


def unpack(path, to):
    """a .7z or .rar into the folder to"""
    tar, env = unpacker()
    os.makedirs(to)
    try:
        ok = bool(tar) and subprocess.run([tar, '-xf', path, '-C', to], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=900, env=env,
                                          creationflags=0x08000000 if os.name == 'nt' else 0).returncode == 0
    except (OSError, subprocess.TimeoutExpired):
        ok = False
    if not ok:
        raise SiteError(f'{os.path.basename(path)} can\'t be unpacked on this computer. Download it from gamebanana.com, unpack it and add its folder.')
    for d, folders, names in os.walk(to):  # a link could lead out of the mod's folder
        for n in folders + names:
            if os.path.islink(os.path.join(d, n)):
                os.unlink(os.path.join(d, n))


def download(f, folder, progress=lambda percent: None, stopped=lambda: False, opener=open_url):
    """one of files() in folder: the path of its .zip, or of the folder a .7z or .rar was unpacked to"""
    name = re.sub(r'[^\w.+-]+', '_', os.path.basename(f['file'].replace('\\', '/'))).lstrip('.')
    stem, kind = os.path.splitext(name)
    to = os.path.join(folder, str(int(f['id'])), name if kind.lower() == '.zip' else stem)
    if os.path.exists(to):
        return to
    os.makedirs(os.path.dirname(to), exist_ok=True)
    part = os.path.join(os.path.dirname(to), 'download' + kind.lower())
    half = to + '.part'
    shutil.rmtree(half, ignore_errors=True)
    try:
        digest, got, said = hashlib.md5(usedforsecurity=False), 0, -1
        try:
            with opener(f'https://gamebanana.com/dl/{int(f["id"])}') as r, open(part, 'wb') as out:
                while block := r.read(1 << 18):
                    got += len(block)
                    if stopped():
                        raise Stopped
                    if got > f['size']:
                        break
                    digest.update(block)
                    out.write(block)
                    if got * 10 // f['size'] != said:
                        said = got * 10 // f['size']
                        progress(said * 10)
        except OSError as e:
            raise SiteError(f'The download stopped: {e}') from e
        if got != f['size'] or digest.hexdigest() != f['md5']:
            raise SiteError('The download didn\'t arrive whole. Try again.')
        if kind.lower() == '.zip':
            os.replace(part, to)
        else:
            unpack(part, half)
            os.replace(half, to)
        return to
    finally:
        shutil.rmtree(half, ignore_errors=True)
        if os.path.exists(part):
            os.remove(part)


def forget(path, folder):
    """a download that turned out to be no mod for this game, off the disk again"""
    own = os.path.dirname(os.path.abspath(path))
    if os.path.dirname(own) == os.path.abspath(folder):
        shutil.rmtree(own, ignore_errors=True)
