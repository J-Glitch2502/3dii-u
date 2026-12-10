"""Homebrew bundles and small executable/shader exports for the Builder."""
from contextlib import ExitStack
from pathlib import Path
import errno
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import tempfile
import time
import zlib

PARTS = ('full', 'binary', 'shaders', 'both')
MANIFEST = '3dii-homebrew.json'
WINDOWS = os.name == 'nt'


def filename(name):
    value = re.sub(r'[<>:"/\\|?*\x00-\x1f]', '_', name).strip(' .') or '3Dii U Game'
    if value.split('.')[0].upper() in {'CON','PRN','AUX','NUL',*[f'COM{i}' for i in range(1,10)],*[f'LPT{i}' for i in range(1,10)]}:
        value = '_' + value
    value = value[:120].rstrip(' .')
    while len(value.encode('utf-8')) > 180: value = value[:-1]
    return value


def copy_digest(source, destination):
    h = hashlib.sha256()
    with Path(source).open('rb') as src, Path(destination).open('wb') as dst:
        while data := src.read(4 << 20):
            dst.write(data);h.update(data)
    return h.hexdigest()


def digest(path):
    h = hashlib.sha256()
    with Path(path).open('rb') as f:
        while data := f.read(4 << 20): h.update(data)
    return h.hexdigest()


def identity(game, program_id, name, root):
    game, root = Path(game), Path(root)
    revision = re.search(r'kShaderGenRevision\s*=\s*(\d+)', (root/'port/wiiu/shadergen.h').read_text())
    if not revision: raise ValueError('The shader compatibility revision is missing')
    return dict(version=1, name=name, program_id=f'{program_id:016x}',
                game_code_sha256=digest(game/'code.bin'), romfs_sha256=digest(game/'romfs.bin'),
                shader_revision=int(revision[1]))


def tga_png(source, destination):
    """Title artwork is uncompressed BGR(A) TGA; WUHB takes PNG, without an extra image dependency."""
    data = Path(source).read_bytes()
    if len(data)<18: raise ValueError('Truncated title artwork')
    ident,cmap,kind,_,_,_,_,_,w,h,bits,flags=struct.unpack_from('<BBBHHBHHHHBB',data)
    channels=bits//8
    if cmap or kind!=2 or channels not in (3,4) or not (0<w<=2048 and 0<h<=2048):
        raise ValueError('Unsupported title artwork')
    pixels=data[18+ident:]
    if len(pixels)<w*h*channels: raise ValueError('Truncated title pixels')
    rows=[]
    for y in range(h):
        sy=y if flags&32 else h-1-y
        row=bytearray()
        for x in range(w):
            sx=w-1-x if flags&16 else x; at=(sy*w+sx)*channels
            b,g,r=pixels[at:at+3];row.extend((r,g,b))
            if channels==4:row.append(pixels[at+3])
        rows.append(b'\0'+row)
    def chunk(tag,payload):
        return struct.pack('>I',len(payload))+tag+payload+struct.pack('>I',zlib.crc32(tag+payload)&0xffffffff)
    png=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',w,h,8,6 if channels==4 else 2,0,0,0))
    Path(destination).write_bytes(png+chunk(b'IDAT',zlib.compress(b''.join(rows)))+chunk(b'IEND',b''))


def bundle(rpx, title, output, name, tool, manifest, guide):
    """Write the WUHB atomically, leaving the original selected until packing succeeds."""
    output = Path(output)
    rpx, title, tool = (Path(path).absolute() for path in (rpx, title, tool))
    if not tool.is_file():raise ValueError('wuhbtool is missing from the bundled devkitPro tools')
    output.parent.mkdir(parents=True,exist_ok=True)
    (title/'content'/MANIFEST).write_bytes((json.dumps(manifest,indent=2)+'\n').encode('utf-8'))  # LF on every OS: same title from Windows and Linux
    artwork = [('iconTex', 'icon'), ('bootTvTex', 'tv-image'), ('bootDrcTex', 'drc-image')]
    for stem, _ in artwork:
        tga_png(title / 'meta' / (stem + '.tga'), title / (stem + '.png'))
    temporary = output.with_name('.wuhb-' + os.urandom(12).hex() + '.new')
    marker=Path(str(output)+'.dev')/'active.txt'
    disabled=marker.with_name('active.disabled-by-full-build.'+os.urandom(12).hex())
    moved=False
    try:
        # The Windows packer decodes narrow arguments as UTF-8. Give it ASCII file paths.
        stage_locally = WINDOWS and not (str(rpx).isascii() and str(title).isascii())
        cwd, assets, source, packed = output.parent, title, rpx, Path(temporary.name)
        with ExitStack() as cleanup:
            if stage_locally:
                folder = cleanup.enter_context(tempfile.TemporaryDirectory(dir=title, prefix='.wuhb-'))
                stage = Path(Path(folder).name)
                cwd, assets, source, packed = title, Path(), stage / 'root.rpx', stage / 'bundle.wuhb'
                try:
                    os.link(rpx.resolve(), title / source)
                except OSError:
                    shutil.copyfile(rpx, title / source)
            images = [f'--{option}={assets / (stem + ".png")}' for stem, option in artwork]
            args = [str(tool), str(source), str(packed), f'--content={assets / "content"}',
                    f'--name={name}', f'--short-name={name}', '--author=3Dii U', *images]
            subprocess.run(args, cwd=cwd, check=True)
            ready = cwd / packed
            with ready.open('rb') as f:
                if f.read(4) != b'WUHB':
                    raise ValueError('wuhbtool did not produce a WUHB')
            if ready.stat().st_size > 0xffffffff:
                raise ValueError('This WUHB exceeds the FAT32 single-file limit')
            if stage_locally:
                try:
                    os.replace(ready, temporary)
                except OSError as e:
                    if e.errno != errno.EXDEV:
                        raise
                    shutil.copyfile(ready, temporary)
        # An old companion must not keep overriding a newly rebuilt full bundle.
        if marker.is_file():os.replace(marker,disabled);moved=True
        try:os.replace(temporary,output)
        except BaseException:
            if moved:os.replace(disabled,marker)
            raise
        output.with_suffix('.wuhb.build.json').write_bytes((json.dumps(manifest,indent=2)+'\n').encode('utf-8'))  # LF on every OS: same title from Windows and Linux
        shutil.copyfile(guide,output.parent/'Homebrew import guide.txt')
        return output
    finally:
        temporary.unlink(missing_ok=True)


def export_update(rpx, shaders, output, name, parts, manifest, guide):
    if parts not in ('binary','shaders','both'):raise ValueError('Choose binary, shaders, or both')
    output=Path(output);output.mkdir(parents=True,exist_ok=True)
    folder=output/(filename(name)+'-update-'+time.strftime('%Y%m%d-%H%M%S')+'-'+os.urandom(12).hex()[:6])
    incoming=folder.with_name('.'+folder.name+'.new');incoming.mkdir()
    try:
        files={}
        if parts in ('binary','both'):
            dest=incoming/'root.rpx';files['root.rpx']=copy_digest(rpx,dest)
        if parts in ('shaders','both'):
            content=incoming/'content';content.mkdir()
            for n in ('shaders.gsh','shaders.idx'):
                src=Path(shaders)/n
                if not src.is_file():raise ValueError('Both shader files are required')
                files['content/'+n]=copy_digest(src,content/n)
        meta=dict(manifest,parts=parts,files=files)
        (incoming/'update.json').write_text(json.dumps(meta,indent=2)+'\n',encoding='utf-8')
        shutil.copyfile(guide,incoming/'Homebrew import guide.txt')
        os.replace(incoming,folder)
        return folder
    finally:
        if incoming.exists():shutil.rmtree(incoming)
