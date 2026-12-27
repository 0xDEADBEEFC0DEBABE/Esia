"""Exercise the CI verdict against small JUnit reports without a GPU or a configured build."""
import contextlib
import io
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import xml.etree.ElementTree as ET

import ctest_report as report


class ReportTests(unittest.TestCase):
    def verdict(self, names, *args, skipped=(), failures=None, output=None):
        root = ET.Element('testsuite')
        for name in sorted(names):
            case = ET.SubElement(root, 'testcase', name=name)
            if name in skipped:
                ET.SubElement(case, 'skipped')
            if name in (failures or ()):
                ET.SubElement(case, 'failure')
            if name in (output or ()):
                ET.SubElement(case, 'system-out').text = output[name]
        with tempfile.TemporaryDirectory() as directory:
            xml = Path(directory) / 'ctest.xml'
            ET.ElementTree(root).write(xml)
            stream = io.StringIO()
            with patch.dict(os.environ, GITHUB_STEP_SUMMARY=''), patch.object(sys, 'argv', ['report', str(xml), *args]):
                with contextlib.redirect_stdout(stream):
                    code = report.main()
            return code, stream.getvalue()

    def test_different_backends_cannot_cover_for_each_other(self):
        partial = {'esia_conformance_null', 'esia_rhi_d3d10_tests', 'esia_rhi_opengl_tests', 'esia_text_ft_tests'}
        code, summary = self.verdict(partial, '--suite', 'windows')
        self.assertEqual(code, 1)
        for name in ('esia_conformance_d3d11', 'esia_conformance_d3d12_frames', 'esia_conformance_gles_frames',
                     'esia_rhi_d3d9_tests', 'esia_csharp_check'):
            self.assertIn(name + ' is missing', summary)

    def test_each_suite_requires_its_own_tests(self):
        for suite, required in [('linux', 'esia_conformance_vulkan_renderpass_frames'),
                                ('macos', 'esia_conformance_metal_frames'),
                                ('windows', 'esia_csharp_check'),
                                ('tsan', 'esia_c_api_render_vulkan'),
                                ('asan', 'esia_render_tests')]:
            with self.subTest(suite=suite):
                names = report.required_tests(suite)
                self.assertEqual(self.verdict(names, '--suite', suite)[0], 0)
                self.assertEqual(self.verdict(names - {required}, '--suite', suite)[0], 1)
                self.assertEqual(self.verdict(names, '--suite', suite, skipped={required})[0], 1)

    def test_optional_skip_and_explicit_requirement(self):
        names = report.required_tests('linux') | {'esia_conformance_metal'}
        skip = {'esia_conformance_metal'}
        self.assertEqual(self.verdict(names, '--suite', 'linux', skipped=skip)[0], 0)
        self.assertEqual(self.verdict(names, '--suite', 'linux', '--require', 'esia_conformance_metal', skipped=skip)[0], 1)

    def test_no_c_api_device_is_a_skip(self):
        name = 'esia_c_api_render_opengl'
        self.assertEqual(self.verdict({name}, '--require', name, output={name: '  0 backends compared\n'})[0], 1)
        self.assertEqual(self.verdict({name}, '--require', name, output={name: '  1 backends compared\n'})[0], 0)

    def test_csharp_needs_a_rendered_queue(self):
        name = 'esia_csharp_check'
        self.assertEqual(self.verdict({name}, '--require', name, output={name: 'queue no device\n'})[0], 1)
        self.assertEqual(self.verdict({name}, '--require', name, output={name: 'queue 7457e17a1e721c6a\n'})[0], 0)

    def test_known_scene_does_not_excuse_other_failures(self):
        name = 'esia_conformance_d3d12'
        fail = 'FAIL d3d12 glow_layer known driver issue\n'
        args = ({name}, '--require', name, '--known-failure', name + ':glow_layer:WARP')
        self.assertEqual(self.verdict(*args, failures={name}, output={name: fail})[0], 0)
        self.assertEqual(self.verdict(*args, failures={name}, output={name: fail + 'FAIL d3d12 glass_reused'})[0], 1)


if __name__ == '__main__':
    unittest.main()
