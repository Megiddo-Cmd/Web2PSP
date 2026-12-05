import os
import stat
import tempfile
import unittest
import warnings
import zipfile
from pathlib import Path

from scripts.prepare_submission import SubmissionError, extract_archive


class PrepareSubmissionTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.archive = self.root / 'upload.zip'
        self.destination = self.root / 'unpacked'

    def tearDown(self):
        self.temp.cleanup()

    def write_zip(self, entries, compression=zipfile.ZIP_STORED):
        with warnings.catch_warnings():
            warnings.simplefilter('ignore', UserWarning)
            with zipfile.ZipFile(self.archive, 'w', compression=compression) as zf:
                for name, data, mode in entries:
                    info = zipfile.ZipInfo(name)
                    info.compress_type = compression
                    if mode is not None:
                        info.create_system = 3
                        info.external_attr = (mode & 0xFFFF) << 16
                    zf.writestr(info, data)

    def test_accepts_project_at_archive_root(self):
        self.write_zip([('index.html', b'<canvas></canvas>', None), ('assets/ok.txt', b'ok', None)])
        project = extract_archive(self.archive, self.destination)
        self.assertEqual(project, self.destination.resolve())
        self.assertEqual((project / 'assets/ok.txt').read_bytes(), b'ok')

    def test_accepts_project_in_one_top_level_directory(self):
        self.write_zip([('game/index.html', b'<h1>game</h1>', None), ('game/src/main.js', b'', None)])
        project = extract_archive(self.archive, self.destination)
        self.assertEqual(project, (self.destination / 'game').resolve())

    def test_rejects_parent_traversal_and_cleans_partial_output(self):
        self.write_zip([('index.html', b'ok', None), ('../outside.txt', b'no', None)])
        with self.assertRaises(SubmissionError):
            extract_archive(self.archive, self.destination)
        self.assertFalse((self.root / 'outside.txt').exists())
        self.assertFalse(self.destination.exists())

    def test_rejects_backslash_and_absolute_paths(self):
        for entry in ('..\\outside.txt', '/absolute.txt', 'C:/drive.txt'):
            with self.subTest(entry=entry):
                self.write_zip([('index.html', b'ok', None), (entry, b'no', None)])
                with self.assertRaises(SubmissionError):
                    extract_archive(self.archive, self.destination)
                self.assertFalse(self.destination.exists())

    def test_rejects_symlink_entries(self):
        symlink_mode = stat.S_IFLNK | 0o777
        self.write_zip([('index.html', b'ok', None), ('link', b'../../outside', symlink_mode)])
        with self.assertRaises(SubmissionError):
            extract_archive(self.archive, self.destination)
        self.assertFalse(self.destination.exists())

    def test_rejects_special_file_entries(self):
        fifo_mode = stat.S_IFIFO | 0o600
        self.write_zip([('index.html', b'ok', None), ('pipe', b'', fifo_mode)])
        with self.assertRaises(SubmissionError):
            extract_archive(self.archive, self.destination)

    def test_rejects_duplicate_case_insensitive_paths(self):
        self.write_zip([('index.html', b'ok', None), ('Assets/data.txt', b'a', None), ('assets/data.txt', b'b', None)])
        with self.assertRaises(SubmissionError):
            extract_archive(self.archive, self.destination)

    def test_rejects_conflicting_file_and_directory_paths(self):
        self.write_zip([('index.html', b'ok', None), ('assets', b'file', None), ('assets/data.txt', b'nested', None)])
        with self.assertRaises(SubmissionError):
            extract_archive(self.archive, self.destination)

    def test_rejects_high_compression_ratio(self):
        payload = b'0' * (2 * 1024 * 1024)
        self.write_zip([('index.html', b'ok', None), ('bomb.bin', payload, None)], zipfile.ZIP_DEFLATED)
        with self.assertRaises(SubmissionError):
            extract_archive(self.archive, self.destination)

    def test_rejects_multiple_project_indexes(self):
        self.write_zip([('index.html', b'root', None), ('second/index.html', b'second', None)])
        with self.assertRaises(SubmissionError):
            extract_archive(self.archive, self.destination)

    def test_rejects_deep_project_root(self):
        self.write_zip([('one/two/index.html', b'deep', None)])
        with self.assertRaises(SubmissionError):
            extract_archive(self.archive, self.destination)


if __name__ == '__main__':
    unittest.main()
