"""wiiu_logs.py against a fake ftpiiu: crash reports and game logs come off the "console" into a folder and a zip, empty reports and other games'
saves are left, a server that hides the system storage gets the sentence about ftpiiu's setting, and the library names the folders. Nothing
reaches a network. Run: python builder/test_wiiu_logs.py"""
import ftplib
import os
import posixpath
import sys
import tempfile
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import wiiu_ftp
import wiiu_logs

CARD = '/fs/vol/external01'
GAME = '000500001d054500'  # wup_update.native_base_id of 3DS 0004000000054500


def console(system=True):
    files = {
        f'{CARD}/wiiu/3dii-u/reports/0004000000054500_0000000000000001.bin': b'',  # made at a start that went well
        f'{CARD}/wiiu/3dii-u/reports/0004000000054500_0000000000000002.bin': b'3DSAFE1 crash',
        f'{CARD}/3dii-u/000500001d030800/log.txt': b'measured',
    }
    if system:
        files.update({
            f'/storage_mlc/usr/save/00050000/{GAME[8:]}/user/common/log.txt': b'[loader] this run',
            f'/storage_mlc/usr/save/00050000/{GAME[8:]}/user/common/log.txt.prev': b'[loader] the run before',
            '/storage_mlc/usr/save/00050000/10101c00/user/common/save.dat': b'another game',
            f'/storage_usb/usr/save/00050000/1d123400/user/common/log.txt': b'on USB',
        })
    return files


class FakeFTP:
    files = {}

    def __init__(self, timeout=None):
        self.where = '/'

    def connect(self, host, port):
        if host == 'nowhere':
            raise OSError('no route to host')

    def login(self):
        pass

    def folders(self):
        out = set()
        for path in self.files:
            while path != '/':
                path = posixpath.dirname(path)
                out.add(path)
        return out

    def cwd(self, path):
        if path not in self.folders():
            raise ftplib.error_perm('550 no such folder')
        self.where = path

    def mlsd(self, path, facts=()):
        if path not in self.folders():
            raise ftplib.error_perm('550 no such folder')
        names = {}
        for f, data in self.files.items():
            if f.startswith(path + '/'):
                first = f[len(path) + 1:].split('/')[0]
                deeper = '/' in f[len(path) + 1:]
                names[first] = {'type': 'dir'} if deeper else {'type': 'file', 'size': str(len(data))}
        return iter(names.items())

    def retrbinary(self, cmd, callback):
        path = cmd[5:]
        if path not in self.files:
            raise ftplib.error_perm('550 no such file')
        callback(self.files[path])

    def quit(self):
        pass

    def close(self):
        pass


def main():
    wiiu_ftp.ftplib.FTP = FakeFTP
    names = wiiu_logs.wiiu_names([{'id': '0004000000054500', 'name': 'Kirby: A Game?'}])
    assert names[GAME] == 'Kirby: A Game?' and names['000500003d000545'] == 'Kirby: A Game?', names

    with tempfile.TemporaryDirectory() as dest:
        FakeFTP.files = console()
        seen = []
        got = wiiu_logs.fetch('10.0.0.2', dest, names, progress=seen.append)
        assert got.reports == 1 and got.logs == 4 and got.system, (got.reports, got.logs, got.system)
        assert seen and all(isinstance(s, str) for s in seen)
        reports = os.listdir(os.path.join(got.folder, 'crash reports'))
        assert reports == ['0004000000054500_0000000000000002.bin'], reports  # the empty one stays behind
        kirby = os.path.join(got.folder, f'Kirby A Game [{GAME}] (NAND)')
        assert open(os.path.join(kirby, 'log.txt'), 'rb').read() == b'[loader] this run'
        assert open(os.path.join(kirby, 'log.txt.prev'), 'rb').read() == b'[loader] the run before'
        assert os.path.isfile(os.path.join(got.folder, '000500001d123400 (USB)', 'log.txt'))
        assert os.path.isfile(os.path.join(got.folder, '000500001d030800', 'log.txt'))  # a measuring build's, on the card
        assert not any('10101c00' in d for d in os.listdir(got.folder))  # a game without a log
        assert not any(f.endswith('.part') for _, _, fs in os.walk(got.folder) for f in fs)
        with zipfile.ZipFile(got.zip) as z:
            assert len(z.namelist()) == 5 and all(n.startswith(os.path.basename(got.folder)) for n in z.namelist()), z.namelist()
        assert got.sentences() == ['Fetched 4 game logs and 1 crash reports.']

        FakeFTP.files = console(system=False)  # ftpiiu without "Allow access to system files"
        got = wiiu_logs.fetch('10.0.0.2', dest, names)
        assert not got.system and got.logs == 1 and got.reports == 1
        assert len(got.sentences()) == 2 and 'Allow access to system files' in got.sentences()[1]

        FakeFTP.files = {f'{CARD}/wiiu/3dii-u/reports/a.bin': b''}
        got = wiiu_logs.fetch('10.0.0.2', dest, names)
        assert not got.zip and got.sentences()[0].startswith('No game logs')

        try:
            wiiu_logs.fetch('nowhere', dest)
            raise AssertionError('a console that does not answer')
        except wiiu_ftp.SendError:
            pass
    print('wiiu logs: fetched, skipped, zipped and named right')


if __name__ == '__main__':
    main()
