"""Exercise shader regeneration in a throwaway checkout, including a single incremental rebuild."""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

from build_shaders import EXT


def run(*args):
    subprocess.run(args, check=True)


def main():
    root = Path(__file__).resolve().parents[2]
    with tempfile.TemporaryDirectory() as tmp:
        source, build = Path(tmp) / 'src', Path(tmp) / 'build'
        source.mkdir()
        shutil.copy2(root / 'CMakeLists.txt', source)
        for name in ('src', 'cmake', 'tools', 'include', 'tests'):
            shutil.copytree(root / name, source / name, ignore=shutil.ignore_patterns('bin', 'obj', '__pycache__'))
        shader = source / 'src/esia/shaders/esia_ui.hlsl'
        original = shader.read_text(encoding='utf-8')
        changed = original.replace('float4 c = col * texel;', 'float4 c = col * texel; c.rgb *= 0.8125;')
        if changed == original:
            raise RuntimeError('Update the test edit for the current UiColor source')
        reference = shader.parent / 'generated'
        before = {f.relative_to(reference): f.read_bytes() for f in reference.rglob('*') if f.is_file()}
        run('cmake', '-S', source, '-B', build, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release',
            '-DESIA_SHADERS_REGENERATE=ON', '-DESIA_BUILD_EXAMPLES=OFF', '-DESIA_C_API=OFF',
            '-DESIA_TEXT_FREETYPE=OFF', '-DESIA_INSTALL=OFF', '-DESIA_BACKEND_METAL=OFF',
            '-DESIA_BACKEND_OPENGL=OFF', '-DESIA_BACKEND_VULKAN=OFF', '-DESIA_BACKEND_DIRECTX=OFF')

        def verify():
            run('cmake', '--build', build, '--target', 'esia_shader_tests', '--parallel', '4')
            run('ctest', '--test-dir', build, '-R', '^esia_shader_tests$', '--no-tests=error', '--output-on-failure')
            generated = build / 'src/esia/generated'
            blobs = {}
            for fmt in ('spirv', 'glsl330', 'essl300', 'msl'):
                ext = EXT[fmt]
                blob = (generated / 'shaders' / fmt / ('UiGeometry.ps.' + ext)).read_bytes()
                cpp = (generated / ('esia_embed_' + fmt + '.cpp')).read_text(encoding='utf-8')
                symbol = fmt + '_UiGeometry_ps_' + ext
                array = cpp.split(symbol + '[] = {', 1)[1].split('};', 1)[0]
                actual = bytes(int(b, 16) for b in re.findall('0x([0-9a-fA-F]{2})', array))
                if actual != blob + b'\0':
                    raise RuntimeError('Stale embedded shader: ' + symbol)
                blobs[fmt] = blob
            return blobs

        baseline = verify()
        shader.write_text(changed, encoding='utf-8')
        updated = verify()  # exactly one build after the edit
        for fmt in baseline:
            if updated[fmt] == baseline[fmt]:
                raise RuntimeError('Expected a changed UiGeometry pixel shader for ' + fmt)
        if before != {f.relative_to(reference): f.read_bytes() for f in reference.rglob('*') if f.is_file()}:
            raise RuntimeError('The build modified checked-in shader outputs')
        print('All four embedded formats updated in one build. Checked-in outputs are unchanged.')


if __name__ == '__main__':
    main()
