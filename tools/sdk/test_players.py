import hashlib
import json
from pathlib import Path
import tempfile
import unittest
from unittest import mock
import zlib

import prepare_players as p


class RestoreTests(unittest.TestCase):
    def test_class_library_layouts(self):
        out = {}
        raw = b'MZpayload'
        compressed = zlib.compress(raw)[2:-4]
        chunk = len(compressed).to_bytes(3, 'little') + compressed
        solid = len(raw).to_bytes(8, 'little') + raw
        section = zlib.compress(solid)[2:-4]
        with tempfile.TemporaryDirectory() as tmp:
            file = Path(tmp) / 'range'
            for mode, data in [
                ('plain', (len(compressed) | 1 << 31).to_bytes(4, 'little') + compressed),
                ('chunked', (len(chunk) | 1 << 63).to_bytes(8, 'little') + chunk),
                ('solid', len(section).to_bytes(3, 'little') + section)
            ]:
                file.write_bytes(data)
                out.clear()
                p.unpack_bcl(file, dict(mode=mode, files={'a.dll': 0}), out.__setitem__)
                self.assertEqual(out, {'Bcl/a.dll': raw})

    def test_resume_and_digest(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            data = b'abcdefgh'
            record = dict(url='https://download.unity3d.com/download_unity/test',
                          offset=20, bytes=len(data), sha256=hashlib.sha256(data).hexdigest())
            (root / (record['sha256'] + '.part')).write_bytes(data[:3])
            response = mock.MagicMock()
            response.__enter__.return_value = response
            response.status = 206
            response.headers = {'Content-Range': 'bytes 23-27/500'}
            response.read.side_effect = [data[3:], b'']
            with mock.patch.object(p.urllib.request, 'urlopen', return_value=response) as get:
                self.assertEqual(p.fetch(record, root).read_bytes(), data)
                self.assertEqual(get.call_args.args[0].get_header('Range'), 'bytes=23-27')
                self.assertTrue(p.valid(p.fetch(record, root), record))
                get.assert_called_once()
            (root / record['sha256']).write_bytes(b'badbytes')
            self.assertFalse(p.valid(root / record['sha256'], record))

    def test_pinned_catalog(self):
        catalog = json.loads((p.SDK / 'players.json').read_bytes())
        self.assertEqual(len(catalog['players']), 7)
        self.assertEqual(len(catalog['profiles']), 5)
        for version, player in catalog['players'].items():
            self.assertIn(version, player['android']['url'])
            bcl = catalog['profiles'][player['profile']]
            self.assertIn('mscorlib.dll', bcl['files'])
            for record in [player['android'], bcl]:
                self.assertTrue(record['url'].startswith('https://download.unity3d.com/download_unity/'))
                self.assertRegex(record['sha256'], '^[a-f0-9]{64}$')


if __name__ == '__main__':
    unittest.main()
