#!/usr/bin/env python3
"""Windows x64 binary package: GraphicsUI::Core + GraphicsUI::SdkRenderer + the GXML AOT compiler on one GraphicsSDK.

An engine that links GraphicsSDK::Core itself and draws its UI with GraphicsUI::SdkRenderer needs both libraries built
against the same SDK (one SDK per process — EXTERNAL mode). This script takes the GraphicsSDK Windows combined package
(D3D12 + Vulkan, Debug + Release — GraphicsSDK tools/windows_combined_package.py), builds GraphicsUI in EXTERNAL mode
against it and installs both into one prefix, so the consumer needs a single CMAKE_PREFIX_PATH:

    find_package(GraphicsUI 1.0.0 EXACT CONFIG REQUIRED COMPONENTS SdkRenderer)   # also finds GraphicsSDK 0.0.1 EXACT

    python tools/package_windows_sdk_renderer.py build --sdk-zip <GraphicsSDK-…zip> --sdk-sha256 <hex> --output <dir>
    python tools/package_windows_sdk_renderer.py check --zip <package.zip> --sha256 <hex>

The build refuses a dirty source tree, builds Debug (/MDd, `d` postfix, /Z7) and Release (/MD), installs the Core,
SdkRenderer and Compilers components, adds the licenses and a provenance file, and checks the ZIP from another path
containing a space: a consumer runs the installed gxmlc.py --compile-core, compiles the header and links the renderer
and GraphicsSDK in both configurations. No GPU work — rendering is verified by the renderer tests and the consumer.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CONFIGS = ('Debug', 'Release')
GENERATOR = ['-G', 'Visual Studio 17 2022', '-A', 'x64']
SOURCE_PATHS = ['include', 'src', 'cmake', 'CMakeLists.txt', 'tools', 'third_party', 'LICENSE', 'THIRD_PARTY_NOTICES.md']
COMPONENTS = ('Core', 'SdkRenderer', 'Compilers')
LIBRARIES = ('GraphicsUICore', 'GraphicsUISdkRenderer')

PROBE_GXML = """<?xml version="1.0" encoding="UTF-8"?>
<Window xmlns="urn:graphics-ui:gxml" id="probe" width="200"><Panel id="main"><TextBlock id="label" text="package"/></Panel></Window>
"""

CONSUMER_CMAKE = """cmake_minimum_required(VERSION 3.25)
project(GraphicsUIPackageConsumer LANGUAGES CXX)
find_package(GraphicsUI {version} EXACT CONFIG REQUIRED COMPONENTS SdkRenderer)
add_executable(consumer main.cpp)
target_include_directories(consumer PRIVATE "${{CMAKE_CURRENT_SOURCE_DIR}}/generated")
target_link_libraries(consumer PRIVATE GraphicsUI::SdkRenderer GraphicsSDK::Core)
target_compile_features(consumer PRIVATE cxx_std_23)
target_compile_options(consumer PRIVATE /permissive- /utf-8)
"""

CONSUMER_MAIN = """#include <probe.hpp>

#include <graphics-ui/core/version.hpp>
#include <graphics-ui/sdk/renderer.hpp>
#include <graphics/Graphics.hpp>

#include <iostream>
#include <string>
#include <string_view>

int main(int argc, char** argv) {
    namespace gui = graphics_ui;
    if (argc != 3)
        return 2;
    // Keep a reference so the linker must resolve the renderer and everything it pulls in (GraphicsSDK, DirectWrite).
    auto* volatile create = &gui::sdk::Renderer::create;
    const auto ui = std::to_string(gui::core::version.major) + '.' + std::to_string(gui::core::version.minor) + '.' +
                    std::to_string(gui::core::version.patch);
    const auto document = gui::generated::document_probe();
    (void)document;
    if (create == nullptr || ui != argv[1] || gfx::version != std::string_view(argv[2]) ||
        !gfx::backendCompiled(gfx::Backend::D3D12) || !gfx::backendCompiled(gfx::Backend::Vulkan))
        return 1;
    std::cout << "PASS graphics-ui " << ui << " sdk " << gfx::version << " d3d12+vulkan " << gfx::buildFingerprint()
              << '\\n';
}
"""


def fail(message: str) -> None:
    raise SystemExit(f'package_windows_sdk_renderer: {message}')


def run(log: Path, command: list) -> str:
    result = subprocess.run([str(c) for c in command], capture_output=True, text=True, encoding='utf-8', errors='replace')
    log.write_text(result.stdout + result.stderr, encoding='utf-8')
    if result.returncode != 0:
        fail(f'{" ".join(str(c) for c in command)} failed ({result.returncode}) — see {log}')
    return result.stdout


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open('rb') as f:
        for block in iter(lambda: f.read(1 << 20), b''):
            digest.update(block)
    return digest.hexdigest()


def git(*args: str) -> str:
    return subprocess.run(['git', '-C', str(ROOT), *args], capture_output=True, text=True, check=True).stdout.strip()


def files_of(prefix: Path) -> dict:
    return {p.relative_to(prefix).as_posix(): dict(bytes=p.stat().st_size, sha256=sha256(p))
            for p in sorted(prefix.rglob('*')) if p.is_file()}


def extract_single_root(archive: Path, destination: Path) -> Path:
    """Extracts a package ZIP whose entries share one top folder and returns that folder."""
    with zipfile.ZipFile(archive) as z:
        roots = {name.split('/', 1)[0] for name in z.namelist()}
        if len(roots) != 1:
            fail(f'{archive.name}: expected one top folder, found {sorted(roots)}')
        z.extractall(destination)
    return destination / roots.pop()


def consumer(work: Path, prefix: Path, version: str, sdk_version: str) -> list:
    source = work / 'consumer'
    (source / 'generated').mkdir(parents=True)
    (source / 'probe.gxml').write_text(PROBE_GXML, encoding='utf-8')
    # The installed compiler must run on its own (its imports sit beside it).
    run(work / 'consumer-gxmlc.log', [sys.executable, '-X', 'utf8', prefix / 'share/GraphicsUI/compilers/gxmlc.py',
                                      '--compile-core', '--markup', source / 'probe.gxml',
                                      '--output', source / 'generated/probe.hpp'])
    (source / 'CMakeLists.txt').write_text(CONSUMER_CMAKE.format(version=version), encoding='utf-8')
    (source / 'main.cpp').write_text(CONSUMER_MAIN, encoding='utf-8')
    build = work / 'consumer-build'
    run(work / 'consumer-configure.log', ['cmake', '-S', source, '-B', build, *GENERATOR, f'-DCMAKE_PREFIX_PATH={prefix}'])
    results = []
    for config in CONFIGS:
        run(work / f'consumer-build-{config}.log', ['cmake', '--build', build, '--config', config])
        output = run(work / f'consumer-run-{config}.log', [build / config / 'consumer.exe', version, sdk_version]).strip()
        if not output.startswith('PASS graphics-ui'):
            fail(f'{config} consumer: {output!r}')
        results.append(dict(config=config, output=output))
    return results


def build(args: argparse.Namespace) -> None:
    dirty = git('status', '--porcelain', '--', *SOURCE_PATHS)
    if dirty:
        fail(f'source tree is dirty:\n{dirty}')
    commit = git('rev-parse', 'HEAD')
    sdk_zip = Path(args.sdk_zip).resolve()
    sdk_digest = sha256(sdk_zip)
    if sdk_digest != args.sdk_sha256.lower():
        fail(f'{sdk_zip.name}: sha256 {sdk_digest} != {args.sdk_sha256}')
    output = Path(args.output).resolve()
    if output.exists():
        fail(f'{output} exists — choose a new output directory')
    work = output / 'work'
    work.mkdir(parents=True)
    # The SDK package becomes the base of the combined prefix.
    prefix = extract_single_root(sdk_zip, work / 'sdk')
    sdk_package = json.loads((prefix / 'share/GraphicsSDK/package.json').read_text(encoding='utf-8'))
    if sorted(sdk_package.get('backends', [])) != ['d3d12', 'vulkan'] or sdk_package.get('platform') != 'windows-x64':
        fail(f'{sdk_zip.name}: not a Windows x64 D3D12 + Vulkan package')

    ui_build = work / 'ui-build'
    configured = run(work / 'ui-configure.log', [
        'cmake', '-S', ROOT, '-B', ui_build, *GENERATOR, '-DGUI_SDK_MODE=EXTERNAL', '-DGUI_BUILD_SDK_ADAPTER=ON',
        '-DBUILD_TESTING=OFF', f'-DCMAKE_PREFIX_PATH={prefix}', '-DCMAKE_DEBUG_POSTFIX=d',
        '-DCMAKE_MSVC_DEBUG_INFORMATION_FORMAT=Embedded'])
    compiler = re.search(r'CXX compiler identification is MSVC ([0-9.]+)', configured)
    windows_sdk = re.search(r'Selecting Windows SDK version ([0-9.]+)', configured)
    cache = (ui_build / 'CMakeCache.txt').read_text(encoding='utf-8')
    version, = re.findall(r'^CMAKE_PROJECT_VERSION:STATIC=(\d+\.\d+\.\d+)$', cache, re.MULTILINE)
    for config in CONFIGS:
        run(work / f'ui-build-{config}.log',
            ['cmake', '--build', ui_build, '--config', config, '--parallel', '--target', *LIBRARIES])
        for component in COMPONENTS:
            run(work / f'ui-install-{config}-{component}.log',
                ['cmake', '--install', ui_build, '--config', config, '--prefix', prefix, '--component', component])
    for name in LIBRARIES:
        for suffix in ('', 'd'):
            if not (prefix / 'lib' / f'{name}{suffix}.lib').exists():
                fail(f'install is missing lib/{name}{suffix}.lib')
    share = prefix / 'share/GraphicsUI'
    shutil.copy2(ROOT / 'LICENSE', share / 'LICENSE')
    shutil.copy2(ROOT / 'THIRD_PARTY_NOTICES.md', share / 'THIRD_PARTY_NOTICES.md')
    package = dict(schema_version=1, name='GraphicsUI', version=version, platform='windows-x64',
                   components=['Core', 'SdkRenderer', 'Compilers'], configurations=list(CONFIGS),
                   crt=dict(Debug='MDd', Release='MD'), source_commit=commit,
                   msvc=compiler[1] if compiler else None, windows_sdk=windows_sdk[1] if windows_sdk else None,
                   graphics_sdk=dict(version=sdk_package['version'], source_commit=sdk_package['source_commit'],
                                     backends=sdk_package['backends'], zip=sdk_zip.name, zip_sha256=sdk_digest))
    (share / 'package.json').write_text(json.dumps(package, indent=2) + '\n', encoding='utf-8')

    name = f'GraphicsUI-{version}-windows-x64-{commit[:12]}-sdk-{sdk_package["version"]}-{sdk_package["source_commit"][:12]}'
    archive = output / f'{name}.zip'
    with zipfile.ZipFile(archive, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for path in sorted(prefix.rglob('*')):
            if path.is_file():
                z.write(path, f'{name}/{path.relative_to(prefix).as_posix()}')
    # 공백이 든 다른 경로에 풀어 소비자를 빌드한다 — 설치 경로가 박혀 있지 않은지 본다
    with tempfile.TemporaryDirectory(prefix='gui package ') as temp:
        relocated = extract_single_root(archive, Path(temp) / 'relocated package')
        smoke = consumer(work, relocated, version, sdk_package['version'])
    digest = sha256(archive)
    (output / f'{name}.zip.sha256').write_text(f'{digest}  {archive.name}\n', encoding='utf-8')
    manifest = dict(package=package, zip=dict(name=archive.name, bytes=archive.stat().st_size, sha256=digest),
                    files=files_of(prefix), relocated_consumer=smoke)
    (output / f'{name}.manifest.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
    print(f'{archive}\nsha256 {digest}')
    for row in smoke:
        print(f'{row["config"]}: {row["output"]}')


def check(args: argparse.Namespace) -> None:
    archive = Path(args.zip)
    digest = sha256(archive)
    if digest != args.sha256.lower():
        fail(f'{archive.name}: sha256 {digest} != {args.sha256}')
    with zipfile.ZipFile(archive) as z:
        names = z.namelist()
    needs = [f'lib/{n}{s}.lib' for n in (*LIBRARIES, 'GraphicsSDKCore') for s in ('', 'd')]
    needs += ['lib/cmake/GraphicsUI/GraphicsUIConfig.cmake', 'lib/cmake/GraphicsUI/GraphicsUISdkRendererTargets.cmake',
              'lib/cmake/GraphicsSDK/GraphicsSDKConfig.cmake', 'share/GraphicsUI/compilers/gxmlc.py',
              'share/GraphicsUI/package.json', 'share/GraphicsSDK/package.json']
    for need in needs:
        if not any(n.endswith('/' + need) for n in names):
            fail(f'{archive.name}: missing {need}')
    print(f'{archive.name}: OK ({len(names)} files)')


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = parser.add_subparsers(dest='command', required=True)
    b = sub.add_parser('build')
    b.add_argument('--sdk-zip', required=True)
    b.add_argument('--sdk-sha256', required=True)
    b.add_argument('--output', required=True)
    c = sub.add_parser('check')
    c.add_argument('--zip', required=True)
    c.add_argument('--sha256', required=True)
    args = parser.parse_args()
    (build if args.command == 'build' else check)(args)


if __name__ == '__main__':
    sys.exit(main())
