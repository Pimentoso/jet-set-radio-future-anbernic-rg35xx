"""Read the standalone US XDVDFS image into Jet2's game directory."""
import hashlib
import os
from pathlib import Path
import shutil
import struct
import sys
import tempfile

XBE = 'fd19055756719893c466302809b433b785ecf5732df0441286f3f605f0f3ef9c'
MAGIC = b'MICROSOFT*XBOX*MEDIA'


def index(f):
    length = os.fstat(f.fileno()).st_size

    def read(offset, size):
        if offset + size > length:
            raise ValueError('truncated disc')
        f.seek(offset)
        buf = f.read(size)
        if len(buf) != size:
            raise ValueError('short read')
        return buf

    for base in (0, 0x18300000, 0x0FD90000, 0x02080000):
        if base + 33 * 2048 > length:
            continue
        header = read(base + 32 * 2048, 2048)
        if header.startswith(MAGIC) and header.endswith(MAGIC):
            break
    else:
        raise ValueError('expected an Xbox XDVDFS image')

    files, seen, paths = {}, set(), set()
    todo = [('', *struct.unpack_from('<II', header, 20))]
    while todo:
        prefix, sector, size = todo.pop()
        if sector in seen or size > 8388608 or len(prefix) > 512:
            raise ValueError('invalid directory')
        seen.add(sector)
        data = read(base + sector * 2048, size)
        stack, visited = [0], set()
        while stack:
            pos = stack.pop()
            if pos in visited or pos + 14 > size:
                raise ValueError('invalid directory entry')
            visited.add(pos)
            left, right, start, n, flags, count = struct.unpack_from('<HHIIBB', data, pos)
            stack.extend(x * 4 for x in (left, right) if x)
            name = data[pos+14:pos+14+count].decode('ascii')
            if (not name or len(name) != count or name in ('.', '..') or
                    not name.isprintable() or any(c in name for c in '/\\:')):
                raise ValueError('unsafe filename')
            path = prefix + name
            key = path.lower()
            if key in paths or len(paths) >= 100000:
                raise ValueError('invalid file tree')
            paths.add(key)
            if flags & 16:
                if prefix or key == 'media':
                    todo.append(((path if prefix else 'Media') + '/', start, n))
            elif prefix or key == 'default.xbe':
                offset = base + start * 2048
                if offset + n > length:
                    raise ValueError('truncated ' + path)
                files[path if prefix else key] = offset, n
    if 'default.xbe' not in files or len(files) < 2:
        raise ValueError('missing default.xbe or Media')
    offset, n = files['default.xbe']
    if n > 16777216 or hashlib.sha256(read(offset, n)).hexdigest() != XBE:
        raise ValueError('expected Jet Set Radio Future standalone USA')
    return files


def unpack(image, dest, check=False):
    with image.open('rb') as f:
        files = index(f)
        total = sum(size for _, size in files.values())
        print(f'JSRF USA, {len(files)} files, {total} bytes, XBE SHA-256 {XBE}', flush=True)
        if check:
            return
        if dest.exists() or dest.is_symlink():
            raise ValueError(f'refusing to overwrite {dest}')
        if shutil.disk_usage(dest.parent).free < total + 67108864:
            raise ValueError('insufficient free space')
        temp = Path(tempfile.mkdtemp(dir=dest.parent, prefix='game.partial-'))
        try:
            for name, (offset, size) in sorted(files.items(), key=lambda item: item[1]):
                out = temp / name
                out.parent.mkdir(parents=True, exist_ok=True)
                f.seek(offset)
                with out.open('xb') as w:
                    while size:
                        block = f.read(min(size, 1048576))
                        if not block:
                            raise ValueError('short read')
                        w.write(block)
                        size -= len(block)
            (temp / '.jsrf-usa').write_text(XBE)
            temp.rename(dest)
        finally:
            if temp.exists():
                shutil.rmtree(temp)


if __name__ == '__main__':
    try:
        unpack(Path(sys.argv[1]), Path('game'), '--check' in sys.argv)
    except (OSError, ValueError, IndexError) as error:
        sys.exit(f'Disc setup failed - {error}')
