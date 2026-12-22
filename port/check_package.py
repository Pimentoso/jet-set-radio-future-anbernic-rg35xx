"""Non-graphical archive tests. Run from the repository root."""
from pathlib import Path
import subprocess
import tempfile
from zipfile import ZipFile

with tempfile.TemporaryDirectory(prefix='Ports Test ') as tmp:
    with ZipFile('build/jsrf-knulli-test.zip') as archive:
        assert archive.testzip() is None
        # A diagnostic binary must never be shipped, even when stripped.
        binary = archive.read('jetsetradiofuture/jsrf')
        for token in (b'jsrf.log', b'.jsrfinput', b'JSRF_INPUTLOG', b'JSRF_CRASH',
                      b'JSRF_SHOT', b'JSRF_RECORD', b'JSRF_REPORT', b'JSRF_CAPTURE',
                      b'JSRF_TRACE', b'JSRF_NET_KEEP', b'JSRF_NET_NORELAUNCH', b'JSRF_EXIT', b'JSRF_START', b'JSRF_SOUNDSTATS',
                      b'JSRF_SOUNDDUMP', b'JSRF_TEST_', b'JSRF_DUMP', b'.debug_info'):
            assert token not in binary, token
        assert b'JSRF_' not in archive.read('Jet Set Radio Future.sh')
        for item in archive.infolist():
            assert not item.filename.lower().endswith(('.iso', '.xbe', '.sav', '.log', '.jsrfinput', '.bmp', '.hlsl', '.o', '.debug'))
            if item.filename.endswith(('.sh', '/jsrf')):
                assert (item.external_attr >> 16) & 0o111
        archive.extractall(tmp)
    root = Path(tmp)
    game = root / 'jetsetradiofuture'

    def reject(reason):
        result = subprocess.run(['bash', str(root / 'Jet Set Radio Future.sh')],
                                capture_output=True, text=True)
        assert result.returncode and reason in result.stderr, result
        assert not (game / 'game').exists()
        print(result.stderr.strip())

    (game / '._disc.iso').touch()
    reject('exactly one')
    image = game / 'Wrong Disc.ISO'
    image.write_bytes(b'wrong')
    reject('XDVDFS')
    with next(Path('gamedata').glob('*.iso')).open('rb') as src, image.open('wb') as out:
        for base in (0, 0x18300000, 0x0FD90000, 0x02080000):
            src.seek(base + 65536)
            header = src.read(2048)
            if header.startswith(b'MICROSOFT*XBOX*MEDIA'):
                out.seek(base + 65536)
                out.write(header)
                break
    reject('truncated')
    (game / 'Second.iso').touch()
    reject('exactly one')
