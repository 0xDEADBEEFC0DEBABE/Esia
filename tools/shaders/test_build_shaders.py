"""Exercise shader staging and publication on disk with only the external compilers stubbed."""
from contextlib import ExitStack
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

import build_shaders as shaders


def snapshot(root):
    return {p.relative_to(root): p.read_bytes() if p.is_file() else None for p in root.rglob('*')}


class ShaderPaths(unittest.TestCase):
    def setUp(self):
        stack = ExitStack()
        self.addCleanup(stack.close)
        root = Path(stack.enter_context(tempfile.TemporaryDirectory())).resolve()
        self.cwd, self.library = root / 'work', root / 'output'
        self.cwd.mkdir()
        stack.callback(os.chdir, Path.cwd())
        os.chdir(self.cwd)
        for stage in ('vs', 'ps'):
            for fmt, _ in shaders.FORMATS:
                folder = self.cwd / stage / fmt
                folder.mkdir(parents=True)
                (folder / 'keep.txt').write_bytes(b'unrelated')
            (self.cwd / stage / 'esia_shader_table.cpp').write_bytes(b'not a generated table')
        self.original = snapshot(self.cwd)
        stack.enter_context(patch.object(shaders, 'tool', side_effect=lambda name, *args: name != 'spirv-val'))
        stack.enter_context(patch.object(shaders, 'compile_spirv', return_value=('stub', b'binary')))
        stack.enter_context(patch.object(shaders, 'cross', return_value='shader source'))
        stack.enter_context(patch.object(shaders, 'validate_glsl'))

    def build(self, *args):
        with patch.object(sys, 'argv', ['build_shaders.py', '--out', str(self.library), *args]):
            shaders.main()

    def test_generate_preserves_unrelated_files_and_optional_formats(self):
        keep = self.library / 'spirv' / 'personal.txt'
        keep.parent.mkdir(parents=True)
        keep.write_bytes(b'keep')
        existing = self.library / 'dxil' / shaders.blob_file('dxil', 0, 0)
        existing.parent.mkdir()
        existing.write_bytes(b'previous')
        self.build()
        self.assertTrue((self.library / 'esia_shader_table.cpp').is_file())
        self.assertEqual(keep.read_bytes(), b'keep')
        self.assertEqual(existing.read_bytes(), b'previous')
        self.assertEqual(snapshot(self.cwd), self.original)

    def test_check_never_installs_even_when_reference_is_missing_or_stale(self):
        with patch.object(shaders, 'install', side_effect=AssertionError('check called install')):
            with self.assertRaisesRegex(SystemExit, 'out of date'):
                self.build('--check')
            self.assertFalse(self.library.exists())
            self.assertEqual(snapshot(self.cwd), self.original)
        self.build()
        before = snapshot(self.library)
        with patch.object(shaders, 'install', side_effect=AssertionError('check called install')):
            self.build('--check')
            self.assertEqual(snapshot(self.library), before)
            (self.library / 'esia_shader_table.cpp').write_bytes(b'stale')
            before = snapshot(self.library)
            with self.assertRaisesRegex(SystemExit, 'esia_shader_table.cpp'):
                self.build('--check')
            self.assertEqual(snapshot(self.library), before)
        self.assertEqual(snapshot(self.cwd), self.original)

    def test_failure_before_publication_leaves_no_staged_files(self):
        self.build()
        before = snapshot(self.library)
        with patch.object(shaders, 'write_table', side_effect=OSError('simulated write failure')):
            for args in [(), ('--check',)]:
                with self.assertRaisesRegex(OSError, 'simulated write failure'):
                    self.build(*args)
        self.assertEqual(snapshot(self.library), before)
        self.assertEqual(snapshot(self.cwd), self.original)


if __name__ == '__main__':
    unittest.main()
