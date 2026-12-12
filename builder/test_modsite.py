"""modsite.py against made-up answers of GameBanana's: no connection is made."""
import hashlib
import io
import json
import os
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import modsite


def site(answers):
    def opener(url):
        for part, said in answers.items():
            if part in url:
                return io.BytesIO(said if isinstance(said, bytes) else json.dumps(said).encode())
        raise OSError(url)
    return opener


def games(*names):
    return site({'Search/Results': {'_aRecords': [{'_idRow': i + 1, '_sName': n} for i, n in enumerate(names)]}})


class ModSite(unittest.TestCase):
    def test_the_right_game(self):
        for name, theirs, want in (
                ('The Legend of Zelda Ocarina of Time 3D', ('The Legend of Zelda: Ocarina of Time', 'The Legend of Zelda: Ocarina of Time 3D'), 2),
                ("Luigi's Mansion", ("Luigi's Mansion", "Luigi's Mansion (3DS)"), 2),
                ('Pokémon Sun', ('Pokemon Ultra Sun and Ultra Moon', 'Pokemon Sun and Moon'), 2),
                ('Pokémon Ultra Sun', ('Pokemon Sun and Moon', 'Pokemon Ultra Sun and Ultra Moon'), 2),
                ('Donkey Kong Country Returns 3D', ('Donkey Kong Country Returns',), None)):
            found, sure = modsite.games([name], games(*theirs))
            self.assertEqual(sure, want, name)
            self.assertEqual(len(found), len(theirs))

    def test_lists_leave_out_what_the_site_marks(self):
        ok = {'_idRow': 1, '_sName': 'Good', '_bHasFiles': True, '_aSubmitter': {'_sName': 'Someone'}}
        said = {'_aMetadata': {'_bIsComplete': True}, '_aRecords': [ok, dict(ok, _bHasContentRatings=True), dict(ok, _bHasFiles=False), dict(ok, _sInitialVisibility='warn')]}
        found, more = modsite.page(7, opener=site({'Mod/Index': said}))
        self.assertEqual(([m['name'] for m in found], more), (['Good'], False))
        f = {'_idRow': 5, '_sFile': 'a.zip', '_nFilesize': 3, '_sMd5Checksum': 'x', '_sAvResult': 'clean', '_sAnalysisResult': 'ok'}
        said = {'_aFiles': [f, dict(f, _sAvResult='infected'), dict(f, _sFile='a.exe'), dict(f, _bIsArchived=True), dict(f, _nFilesize=modsite.BIGGEST + 1)]}
        self.assertEqual([x['id'] for x in modsite.files(1, site({'ProfilePage': said}))], [5])

    def test_download(self):
        buf = io.BytesIO()
        with zipfile.ZipFile(buf, 'w') as z:
            z.writestr('romfs/a.bin', b'a')
        data = buf.getvalue()
        f = dict(id=5, file='../../my mod.zip', size=len(data), md5=hashlib.md5(data).hexdigest())
        with tempfile.TemporaryDirectory() as d:
            seen = []
            path = modsite.download(f, d, seen.append, opener=site({'dl/5': data}))
            self.assertEqual((os.path.relpath(path, d), seen[-1]), (os.path.join('5', 'my_mod.zip'), 100))
            self.assertTrue(zipfile.is_zipfile(path))
            self.assertEqual(modsite.download(f, d, opener=site({})), path)
            os.remove(path)
            for wrong in (data[:-1], data + b'x', b'y' * len(data)):
                with self.assertRaises(modsite.SiteError):
                    modsite.download(f, d, opener=site({'dl/5': wrong}))
                self.assertEqual(os.listdir(os.path.join(d, '5')), [])
            with self.assertRaises(modsite.Stopped):
                modsite.download(f, d, stopped=lambda: True, opener=site({'dl/5': data}))
            broken = dict(f, file='a.7z')
            with self.assertRaises(modsite.SiteError):
                modsite.download(broken, d, opener=site({'dl/5': data[:4] * 0 + b'y' * len(data)}))

    def test_only_the_site_itself(self):
        for url, want in (('https://files.gamebanana.com/x', True), ('http://gamebanana.com/x', False), ('https://gamebanana.com.example.org/', False), ('https://notgamebanana.com/', False)):
            self.assertEqual(modsite.ours(url), want, url)
        with self.assertRaises(modsite.SiteError):
            modsite.ask('x', site({}))


if __name__ == '__main__':
    unittest.main()
