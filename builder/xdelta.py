"""xdelta patches (VCDIFF, RFC 3284, as xdelta3 writes it) applied to a whole game file: how hacks and translations that aren't made for Luma3DS
often come. Secondary compression with LZMA, xdelta3's own choice, is read too. Each window's checksum is checked, so a patch for another dump says so."""
import lzma
import mmap
import zlib

BIGGEST_WINDOW = 256 << 20


class PatchError(Exception):
    pass


class WrongSource(PatchError):
    """the patch is sound, but made for another file"""


def is_patch(head):
    return head[:3] == b'\xd6\xc3\xc4'


def code_table():
    """RFC 3284's default table: for each code, two of (kind, size, mode)"""
    none, table = (None, 0, 0), [(('run', 0, 0), (None, 0, 0))]
    table += [(('add', n, 0), none) for n in range(18)]
    table += [(('copy', n, mode), none) for mode in range(9) for n in (0, *range(4, 19))]
    table += [(('add', a, 0), ('copy', c, mode)) for mode in range(6) for a in range(1, 5) for c in range(4, 7)]
    table += [(('add', a, 0), ('copy', 4, mode)) for mode in range(6, 9) for a in range(1, 5)]
    table += [(('copy', 4, mode), ('add', 1, 0)) for mode in range(9)]
    return table


TABLE = code_table()


class Bytes:
    """a section of the patch, read from front to back"""
    def __init__(self, data):
        self.data, self.at = data, 0

    def byte(self):
        if self.at >= len(self.data):
            raise PatchError('The patch ends early.')
        self.at += 1
        return self.data[self.at - 1]

    def take(self, n):
        if self.at + n > len(self.data):
            raise PatchError('The patch ends early.')
        self.at += n
        return self.data[self.at - n:self.at]

    def num(self):
        value = 0
        for _ in range(10):
            b = self.byte()
            value = value << 7 | b & 127
            if not b & 128:
                return value
        raise PatchError('The patch has an invalid number.')


def window(source, start, length, size, data, inst, addr):
    """one window's output; source[start:start + length] is what it may copy from"""
    out, near, next_near, same = bytearray(), [0] * 4, 0, [0] * 768
    while inst.at < len(inst.data):
        for kind, n, mode in TABLE[inst.byte()]:
            if kind is None:
                continue
            n = n or inst.num()
            if len(out) + n > size:
                raise PatchError('The patch writes beyond its window.')
            if kind == 'add':
                out += data.take(n)
                continue
            if kind == 'run':
                out += data.take(1) * n
                continue
            here = length + len(out)
            if mode == 0:
                at = addr.num()
            elif mode == 1:
                at = here - addr.num()
            elif mode < 6:
                at = near[mode - 2] + addr.num()
            else:
                at = same[(mode - 6) * 256 + addr.byte()]
            near[next_near], next_near = at, (next_near + 1) % 4
            same[at % 768] = at
            if not 0 <= at < here:
                raise PatchError('The patch copies from nowhere.')
            if at < length:
                part = min(n, length - at)
                out += source[start + at:start + at + part]
                at, n = length, n - part
            at -= length
            while n > 0:  # a copy may overlap what it writes
                part = out[at:at + n]
                out += part
                at, n = at + len(part), n - len(part)
    if len(out) != size:
        raise PatchError('The patch didn\'t make all it should.')
    return out


def apply(source_path, patch, out_path, progress=lambda done, total: None):
    """the file at source_path with patch (a file open for reading) applied, at out_path"""
    data = Bytes(patch.read())
    if not is_patch(data.take(3)) or data.byte() != 0:
        raise PatchError('This isn\'t an xdelta patch.')
    flags, unpackers = data.byte(), None
    if flags & 1:
        if data.byte() != 2:
            raise PatchError('The patch is compressed in a way the Builder doesn\'t read. Apply it with xdelta, then open the result as the game.')
        unpackers = [lzma.LZMADecompressor(lzma.FORMAT_XZ) for _ in range(3)]
    if flags & 2:
        raise PatchError('The patch has a code table of its own, which the Builder doesn\'t read.')
    if flags & 4:
        data.take(data.num())

    def section(raw, i, packed):
        if not packed:
            return Bytes(raw)
        if not unpackers:
            raise PatchError('The patch is damaged.')
        raw = Bytes(raw)
        size = raw.num()
        if size > BIGGEST_WINDOW:
            raise PatchError('The patch is damaged.')
        try:
            got = unpackers[i].decompress(raw.data[raw.at:], size)
        except (lzma.LZMAError, EOFError):
            raise PatchError('The patch is damaged.') from None
        if len(got) != size:
            raise PatchError('The patch is damaged.')
        return Bytes(got)

    with open(source_path, 'rb') as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as source, open(out_path, 'wb') as out:
        while data.at < len(data.data):
            kind = data.byte()
            start = length = 0
            if kind & 2 or kind & ~7:
                raise PatchError('The patch copies from its own output, which the Builder doesn\'t read.')
            if kind & 1:
                length, start = data.num(), data.num()
                if start + length > len(source):
                    raise WrongSource('The patch was made for another file.')
            whole = data.num()
            end = data.at + whole
            size, packed = data.num(), data.byte()
            sizes = [data.num() for _ in range(3)]
            checksum = int.from_bytes(data.take(4), 'big') if kind & 4 else None
            if size > BIGGEST_WINDOW or data.at + sum(sizes) != end:
                raise PatchError('The patch is damaged.')
            made = window(source, start, length, size, *(section(data.take(n), i, packed >> i & 1) for i, n in enumerate(sizes)))
            if checksum is not None and zlib.adler32(made) != checksum:
                raise WrongSource('The patch was made for another file.')
            out.write(made)
            progress(data.at, len(data.data))
