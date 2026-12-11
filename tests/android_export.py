#!/usr/bin/env python3
"""Verify project selection, runtime identity and exclusive APK publication."""
# Malvado 2; SPDX-License-Identifier: Apache-2.0
from pathlib import Path
import sys
import os
import json
import tempfile
import unittest
import shutil
import subprocess
import zipfile
import xml.etree.ElementTree as ET
from unittest.mock import patch
sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import android_export as exporter


class ExportTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.project = self.root / 'game with spaces'
        self.project.mkdir()
        (self.project / 'main.lua').write_text('return {}')

    def test_rust_asset_selection_excludes_sources_manifests_and_target(self):
        (self.project/'main.lua').unlink()
        for name in ('Cargo.toml', 'Cargo.lock', 'main.rs', 'android.rs'):
            (self.project/name).write_text('source')
        (self.project/'target').mkdir()
        (self.project/'target/libgame.a').write_bytes(b'archive')
        (self.project/'value.bin').write_bytes(b'asset')
        self.assertEqual([name for _, name in exporter.project_files(self.project, 'rust')], ['value.bin'])

    def test_rust_missing_probe_runner_is_not_a_skipped_abi_check(self):
        with patch.dict(os.environ, {}, clear=True), patch.object(exporter.subprocess, 'run') as commands:
            with self.assertRaisesRegex(ValueError, 'target ABI verification'):
                exporter.build_rust_game(self.project, self.root, self.root, self.root/'work', False)
        commands.assert_not_called()
        runner = self.project/'runner'
        runner.touch()
        with patch.object(exporter.os, 'access', return_value=True), patch.object(exporter.subprocess, 'run') as commands:
            with self.assertRaisesRegex(ValueError, 'outside the project'):
                exporter.build_rust_game(self.project, self.root, self.root, self.root/'work', False, probe_runner=runner)
        commands.assert_not_called()

    def test_rust_export_requires_one_staticlib_in_the_root_package(self):
        runner = self.root/'runner'
        runner.touch()
        for packages in ([], [dict(manifest_path=str(self.project/'Cargo.toml'), targets=[dict(crate_types=['bin'])])], [dict(manifest_path=str(self.project/'Cargo.toml'), targets=[dict(crate_types=['staticlib'], name='game')], dependencies=[])]):
            catalog = json.dumps(dict(packages=packages))
            with self.subTest(packages=packages), patch.object(exporter.shutil, 'which', return_value='/cargo'), patch.object(exporter.os, 'access', return_value=True), patch.object(exporter.subprocess, 'run', return_value=subprocess.CompletedProcess([], 0, catalog)):
                with self.assertRaises(ValueError):
                    exporter.build_rust_game(self.project, self.root, self.root, self.root/'work', False, probe_runner=runner)

    def test_c_asset_selection_excludes_source_and_build_configuration(self):
        (self.project/'main.lua').unlink()
        (self.project/'CMakeLists.txt').write_text('project(game C)')
        (self.project/'main.c').write_text('int main(void) {return 0;}')
        (self.project/'private.h').write_text('/* source */')
        (self.project/'data.bin').write_bytes(b'\0\xff')
        self.assertEqual([name for _, name in exporter.project_files(self.project, 'c')], ['data.bin'])

    def test_c_build_requires_pinned_ndk_full_sdk_and_release_configuration(self):
        runtime = self.root/'target'
        sdk = self.root/'sdk'
        work = self.root/'build'
        with self.assertRaisesRegex(ValueError, 'NDK r27c'):
            exporter.build_c_game(self.project, runtime, sdk, work, False)
        properties = sdk/'ndk/27.2.12479018/source.properties'
        properties.parent.mkdir(parents=True)
        properties.write_text('Pkg.Revision = 27.2.12479018\n')
        with self.assertRaisesRegex(ValueError, 'full installed'):
            exporter.build_c_game(self.project, runtime, sdk, work, False)
        config = runtime/'lib/cmake/Malvado/MalvadoConfig.cmake'
        config.parent.mkdir(parents=True)
        config.touch()
        with self.assertRaisesRegex(ValueError, 'installed in Release'):
            exporter.build_c_game(self.project, runtime, sdk, work, True)
        (config.parent/'MalvadoGraphicsTargets-release.cmake').touch()
        def run(args):
            if '--build' in args:
                output = work/'native/output/libgame.so'
                output.parent.mkdir(parents=True, exist_ok=True)
                header = bytearray(20)
                header[:7] = b'\x7fELF\x02\x01\x01'
                header[16:18] = b'\x03\x00'
                header[18:20] = b'\xb7\x00'
                output.write_bytes(header)
        inspector = sdk/'ndk/27.2.12479018/toolchains/llvm/prebuilt/host/bin/llvm-readelf'
        inspector.parent.mkdir(parents=True)
        inspector.touch()
        with patch.object(exporter, 'run', side_effect=run) as commands, patch.object(exporter.shutil, 'which', return_value='/cmake'), patch.object(exporter.subprocess, 'run', return_value=subprocess.CompletedProcess([], 0, '(NEEDED) Shared library: [libc.so]')):
            self.assertTrue(exporter.build_c_game(self.project, runtime, sdk, work, True).is_file())
        self.assertIn('-DCMAKE_BUILD_TYPE=Release', commands.call_args_list[0].args[0])
        self.assertIn('--target', commands.call_args.args[0])
        with patch.object(exporter, 'run', side_effect=run), patch.object(exporter.shutil, 'which', return_value='/cmake'), patch.object(exporter.subprocess, 'run', return_value=subprocess.CompletedProcess([], 0, '(NEEDED) Shared library: [libcustom.so]')):
            with self.assertRaisesRegex(ValueError, 'unsupported shared dependencies'):
                exporter.build_c_game(self.project, runtime, sdk, work, False)


    def test_manifest_configuration_and_xml_escaping(self):
        xml = exporter.manifest_xml('org.example.game', version_code=42, version_name='2 & "next"', title='Juego <uno>', orientation='portrait', min_api=30)
        root = ET.fromstring(xml)
        namespace = '{http://schemas.android.com/apk/res/android}'
        self.assertEqual(root.get(namespace+'versionCode'), '42')
        self.assertEqual(root.get(namespace+'versionName'), '2 & "next"')
        self.assertEqual(root.find('application').get(namespace+'label'), 'Juego <uno>')
        self.assertEqual(root.find('.//activity').get(namespace+'screenOrientation'), 'portrait')
        self.assertEqual(root.find('.//activity').get(namespace+'name'), exporter.GAME_ACTIVITY)
        self.assertEqual(root.find('application').get(namespace+'hasCode'), 'true')
        self.assertEqual(root.find('uses-sdk').get(namespace+'minSdkVersion'), '30')

    def test_invalid_manifest_inputs_fail_before_tools_or_output(self):
        for configuration in (dict(version_code=0), dict(version_code=2100000001), dict(version_code=True),
                              dict(min_api=27), dict(min_api=35), dict(orientation='sideways'),
                              dict(title=''), dict(title='x'*129), dict(title='bad\nline'),
                              dict(version_name='bad\x00value')):
            output = self.root / 'never' / 'game.apk'
            with self.subTest(configuration=configuration), patch.object(exporter, 'run') as run:
                with self.assertRaises(ValueError):
                    exporter.export(self.project, self.root, self.root, output, 'org.game', 'test', **configuration)
                run.assert_not_called()
            self.assertFalse(output.parent.exists())

    def test_nested_binary_assets_and_source_selection(self):
        (self.project / 'assets').mkdir()
        (self.project / 'assets/value.bin').write_bytes(b'\0\r\n\xff')
        (self.project / '.hidden').write_text('secret')
        (self.project / 'dist').mkdir()
        (self.project / 'dist/old.apk').write_bytes(b'old')
        files = exporter.project_files(self.project)
        self.assertEqual({name for _, name in files}, {'main.lua', 'assets/value.bin'})

    def test_selected_entry_runtime_payload_and_manifest_exclusion(self):
        (self.project / 'malvado.toml').write_text('[project]\nlanguage="lua"\nentry="game files/start.lua"\n')
        (self.project / 'game files').mkdir()
        (self.project / 'game files/start.lua').write_text('return {}')
        files = exporter.project_files(self.project, 'lua', 'game files/start.lua')
        self.assertIn('game files/start.lua', {name for _, name in files})
        self.assertNotIn('malvado.toml', {name for _, name in files})
        payload = exporter.project_runtime_payload('game files/start.lua', 'v1;w=640;a=617373657473')
        self.assertEqual(payload, b'game files/start.lua\nv1;w=640;a=617373657473\n')
        for entry in ('../outside.lua', '/main.lua', 'folder\\main.lua', 'line\nbreak.lua'):
            with self.subTest(entry=entry), self.assertRaises(ValueError):
                exporter.project_runtime_payload(entry, 'v1')
        self.assertEqual(exporter.project_runtime_payload('v1..2.lua', 'v1'),
                          b'v1..2.lua\nv1\n')
        self.assertEqual(len(exporter.project_runtime_payload('é' * 511 + 'a', 'v1').split(b'\n')[0]), 1023)
        for entry in ('x' * 1024, 'folder//main.lua', 'folder/./main.lua',
                      'folder/CON.lua', 'folder/trailing. /main.lua'):
            with self.subTest(entry=entry), self.assertRaisesRegex(ValueError, r'project\.entry'):
                exporter.project_runtime_payload(entry, 'v1')
        with self.assertRaisesRegex(ValueError, 'startup payload'):
            exporter.project_runtime_payload('main.lua', 'v1;ignored=not allowed')
        with self.assertRaisesRegex(ValueError, 'startup payload'):
            exporter.project_runtime_payload('main.lua', 'v1;t=' + '61' * 4097)
        at_field_limit = 'v1;t=' + '61' * 4096
        self.assertEqual(len(exporter.project_runtime_payload('main.lua', at_field_limit)),
                         len('main.lua\n' + at_field_limit + '\n'))
        over_packet_limit = 'v1;t=' + '61' * 4096 + ';n=' + '62' * 4096 + ';a=' + '63' * 4096
        with self.assertRaisesRegex(ValueError, 'startup payload'):
            exporter.project_runtime_payload('main.lua', over_packet_limit)

    def test_native_game_info_payload_validates_and_preserves_packet(self):
        full = 'v1;n=47616d6520e29883;v=312e32;i=6578616d706c652e6964'
        self.assertEqual(exporter.project_info_payload(full), full.encode('ascii'))
        self.assertEqual(exporter.project_info_payload('v1;i=7061727469616c'), b'v1;i=7061727469616c')
        self.assertEqual(exporter.project_info_payload('v1'), b'v1')
        for packet in (
            'v1;n=61;n=62', 'v1;x=61', 'v1;n=00', 'v1;n=80',
            'v1;n=c280', 'v1;n=c285', 'v1;', 'v1;n=',
            'v1;n=' + '61' * 4097,
        ):
            with self.subTest(packet=packet), self.assertRaisesRegex(ValueError, 'startup payload'):
                exporter.project_info_payload(packet)

    def test_native_assets_sidecar_and_empty_directory_placeholder(self):
        directory = self.project / 'assets'
        directory.mkdir()
        payload, placeholder = exporter.native_assets_payload(self.project, 'assets', [])
        self.assertEqual(payload, b'assets\n')
        self.assertEqual(placeholder, 'assets/.malvado-empty')
        self.assertIsNone(exporter.native_assets_payload(
            self.project, 'assets', [(directory / 'sprite.png', 'assets/sprite.png')])[1])
        for value in ('../assets', '.hidden', 'build/assets', 'assets\\sprites'):
            with self.subTest(value=value), self.assertRaisesRegex(ValueError, 'assets.directory'):
                exporter.native_assets_payload(self.project, value, [])

    def test_android_paths_keep_spaces_and_unicode(self):
        (self.project / 'game files').mkdir()
        entry = self.project / 'game files' / 'été.lua'
        entry.write_text('return {}')
        files = exporter.project_files(self.project, 'lua', 'game files/été.lua')
        self.assertIn('game files/été.lua', {name for _, name in files})

    def test_links_reserved_paths_and_newlines_rejected(self):
        for name in (('licenses', 'malvado-files.txt') if os.name == 'nt' else ('licenses', 'malvado-files.txt', 'line\nbreak', 'back\\slash')):
            path = self.project / name
            path.write_text('bad')
            with self.subTest(name=name), self.assertRaises(ValueError):
                exporter.project_files(self.project)
            path.unlink()
        try:
            (self.project / 'link').symlink_to(self.project / 'main.lua')
        except OSError:
            if os.name == 'nt': return
            raise
        with self.assertRaisesRegex(ValueError, 'links'):
            exporter.project_files(self.project)

    def test_missing_entry_is_explicit(self):
        (self.project / 'main.lua').unlink()
        with self.assertRaisesRegex(ValueError, 'main.lua'):
            exporter.project_files(self.project)

    def test_runtime_version_system_and_elf_identity(self):
        runtime = self.root / 'sdk'
        metadata = runtime / 'share/malvado/malvado-sdk-info.txt'
        metadata.parent.mkdir(parents=True)
        library = runtime / 'libexec/malvado/android/arm64-v8a/libgame.so'
        library.parent.mkdir(parents=True)
        header = bytearray(20)
        header[:7] = b'\x7fELF\x02\x01\x01'
        header[16:18] = b'\x03\x00'
        header[18:20] = b'\xb7\x00'
        library.write_bytes(header)
        metadata.write_text('version=test\nsystem=android\narchitecture=aarch64\n')
        self.assertEqual(exporter.validate_runtime(runtime, 'test'), library)
        with self.assertRaisesRegex(ValueError, 'mismatch'):
            exporter.validate_runtime(runtime, 'wrong')
        for metadata_text in ('version=test\nsystem=linux\narchitecture=aarch64\n',
                              'version=test\nsystem=android\narchitecture=x86_64\n'):
            metadata.write_text(metadata_text)
            with self.assertRaisesRegex(ValueError, 'mismatch'):
                exporter.validate_runtime(runtime, 'test')
        metadata.write_text('version=test\nsystem=android\narchitecture=aarch64\n')
        with self.assertRaisesRegex(ValueError, 'profile metadata'):
            exporter.validate_runtime(runtime, 'test', release=True)
        profile = runtime / 'share/malvado/android-runtime.txt'
        profile.write_text('language=lua\nconfiguration=Debug\nabi=arm64-v8a\n')
        with self.assertRaisesRegex(ValueError, 'built in Release'):
            exporter.validate_runtime(runtime, 'test', release=True)
        profile.write_text('language=lua\nconfiguration=Release\nabi=arm64-v8a\n')
        self.assertEqual(exporter.validate_runtime(runtime, 'test', release=True), library)
        library.write_bytes(b'not a runtime')
        with self.assertRaisesRegex(ValueError, 'ELF'):
            exporter.validate_runtime(runtime, 'test')

    def package_inputs(self):
        runtime = self.root / 'runtime'
        library = runtime / 'libgame.so'
        runtime.mkdir()
        library.write_bytes(b'runtime')
        notices = runtime / 'share/licenses/malvado'
        notices.mkdir(parents=True)
        for name in ('LICENSE', 'Lua-readme.html', 'raylib-LICENSE', 'raylib-NOTICES.txt', 'cJSON-LICENSE', 'yyjson-LICENSE'):
            (notices / name).write_text('notice')
        sdk = self.root / 'sdk'
        for name in ('build-tools/34.0.0/aapt', 'build-tools/34.0.0/zipalign', 'build-tools/34.0.0/apksigner', 'build-tools/34.0.0/d8', 'platforms/android-34/android.jar'):
            path = sdk / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.touch()
        (sdk / 'build-tools/34.0.0/source.properties').write_text('Pkg.Revision=34.0.0\n')
        (sdk / 'platforms/android-34/source.properties').write_text('AndroidVersion.ApiLevel=34\n')
        return runtime, sdk, library

    def test_failed_signing_cleans_staging_without_publishing(self):
        runtime, sdk, library = self.package_inputs()
        def run(args):
            if args[0] == 'javac':
                return
            if Path(args[0]).name == 'd8':
                Path(args[args.index('--output')+1], 'classes.dex').write_bytes(b'DEX')
            elif Path(args[0]).name == 'aapt':
                with zipfile.ZipFile(args[-1], 'w'): pass
            elif Path(args[0]).name == 'zipalign':
                shutil.copyfile(args[-2], args[-1])
            else:
                raise subprocess.CalledProcessError(1, args)
        output = self.root / 'game.apk'
        with patch.object(exporter, 'validate_runtime', return_value=library), patch.object(exporter.shutil, 'which', return_value='/tool'), patch.object(exporter, 'run', side_effect=run):
            with self.assertRaises(subprocess.CalledProcessError):
                exporter.export(self.project, runtime, sdk, output, 'org.game', 'test')
        self.assertFalse(output.exists())
        self.assertFalse(list(self.root.glob('.malvado-apk-*')))
        (sdk / 'build-tools/34.0.0/source.properties').write_text('Pkg.Revision=wrong\n')
        with patch.object(exporter, 'validate_runtime', return_value=library), patch.object(exporter, 'run') as run:
            with self.assertRaisesRegex(ValueError, 'version metadata'):
                exporter.export(self.project, runtime, sdk, output, 'org.game', 'test')
        run.assert_not_called()


    def test_signing_rejects_project_keys_and_incomplete_credentials(self):
        key = self.root / 'external.p12'
        key.write_bytes(b'key')
        inside = self.project / 'private.p12'
        inside.write_bytes(b'private')
        cases = (dict(key_alias='game'), dict(key_alias=''), dict(store_password_env=''), dict(keystore=inside, key_alias='game', store_password_env='PASSWORD'),
                 dict(keystore=key), dict(keystore=key, key_alias='game'),
                 dict(keystore=key, key_alias='game', store_password_env='NOT_SET'),
                 dict(keystore=key, key_alias='game', store_password_env='bad-name'))
        for values in cases:
            with self.subTest(values=values), patch.dict(os.environ, {}, clear=True), self.assertRaises(ValueError):
                exporter.signing_configuration(self.project, **values)

    def test_missing_raylib_notices_reject_export_before_tools(self):
        runtime, sdk, library = self.package_inputs()
        (runtime / 'share/licenses/malvado/raylib-NOTICES.txt').unlink()
        output = self.root / 'missing-notice.apk'
        with patch.object(exporter, 'validate_runtime', return_value=library), \
                patch.object(exporter, 'run') as run:
            with self.assertRaisesRegex(ValueError, 'raylib-NOTICES.txt'):
                exporter.export(self.project, runtime, sdk, output, 'org.game', 'test')
            run.assert_not_called()
        self.assertFalse(output.exists())

    def test_signed_and_unsigned_release_publication_and_password_arguments(self):
        runtime, sdk, library = self.package_inputs()
        key = self.root / 'external.p12'
        key.write_bytes(b'private-key')
        calls = []
        def run(args):
            calls.append([str(value) for value in args])
            if args[0] == 'javac':
                return
            if Path(args[0]).name == 'd8':
                Path(args[args.index('--output')+1], 'classes.dex').write_bytes(b'DEX')
            elif Path(args[0]).name == 'aapt':
                with zipfile.ZipFile(args[-1], 'w'): pass
            elif Path(args[0]).name == 'zipalign' and args[1] != '-c':
                shutil.copyfile(args[-2], args[-1])
            elif 'sign' in args:
                index = args.index('--out')
                shutil.copyfile(args[-1], args[index+1])
        with patch.object(exporter, 'validate_runtime', return_value=library), patch.object(exporter.shutil, 'which', return_value='/tool'), patch.object(exporter, 'run', side_effect=run), patch.dict(os.environ, {'STORE_SECRET': 'never-show-this', 'KEY_SECRET': 'neither-this'}):
            signer = sdk / 'build-tools/34.0.0/apksigner'
            signer.unlink()
            (self.project/'malvado.toml').write_text('[project]\nlanguage="lua"\n')
            metadata_packet = 'v1;n=47616d6520e29883;v=312e32;i=6578616d706c652e6964'
            exporter.export(self.project, runtime, sdk, self.root/'unsigned.apk', 'org.game', 'test', release=True,
                            project_language='lua', project_entry='main.lua', project_startup='v1;w=640',
                            project_info=metadata_packet)
            signer.touch()
            self.assertFalse(any('sign' in call or 'keytool' in call for call in calls))
            exporter.export(self.project, runtime, sdk, self.root/'signed.apk', 'org.game', 'test', release=True, keystore=key, key_alias='game', store_password_env='STORE_SECRET', key_password_env='KEY_SECRET')
        self.assertTrue((self.root/'unsigned.apk').is_file())
        self.assertTrue((self.root/'signed.apk').is_file())
        for name in ('unsigned', 'signed'):
            with zipfile.ZipFile(self.root / (name + '.apk')) as archive:
                self.assertEqual(archive.read('classes.dex'), b'DEX')
                if name == 'unsigned':
                    self.assertEqual(archive.read('assets/.malvado-runtime'), b'main.lua\nv1;w=640\n')
                    self.assertEqual(archive.read('assets/.malvado-game-info'), metadata_packet.encode('ascii'))
                    self.assertNotIn('assets/malvado.toml', archive.namelist())
        self.assertFalse(list(self.root.glob('.malvado-apk-*')))
        self.assertIn('env:STORE_SECRET', str(calls))
        self.assertIn('env:KEY_SECRET', str(calls))
        self.assertNotIn('never-show-this', str(calls))
        self.assertNotIn('neither-this', str(calls))
        namespace = '{http://schemas.android.com/apk/res/android}'
        root = ET.fromstring(exporter.manifest_xml('org.game', release=True))
        self.assertEqual(root.find('application').get(namespace+'debuggable'), 'false')

    def test_aab_build_failure_cleans_staging_without_publication(self):
        runtime, sdk, library = self.package_inputs()
        output=self.root/'game.aab'
        with patch.object(exporter,'validate_runtime',return_value=library), patch.object(exporter.shutil,'which',return_value='/tool'), patch('android_bundle.validate_tools',return_value=(self.root/'jar',self.root/'aapt2')), patch.object(exporter, 'activity_dex', return_value=self.root/'classes.dex'), patch('android_bundle.build',side_effect=ValueError('bundle validation failed')):
            with self.assertRaisesRegex(ValueError,'bundle validation failed'):
                exporter.export(self.project,runtime,sdk,output,'org.game','test',release=True,output_format='aab',bundle_tools=self.root)
        self.assertFalse(output.exists())
        self.assertFalse(list(self.root.glob('.malvado-apk-*')))

    def test_existing_output_and_invalid_id_do_not_run_tools(self):
        output = self.root / 'game.apk'
        output.write_bytes(b'keep')
        with patch.object(exporter, 'run') as run:
            with self.assertRaises(ValueError):
                exporter.export(self.project, self.root, self.root, output, 'org.game', 'test')
            with self.assertRaises(ValueError):
                exporter.export(self.project, self.root, self.root, self.root / 'other.apk', '../bad', 'test')
        run.assert_not_called()
        self.assertEqual(output.read_bytes(), b'keep')


if __name__ == '__main__':
    unittest.main()
