# Copyright (c) 2026 The Brave Authors. All rights reserved.
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this file,
# You can obtain one at https://mozilla.org/MPL/2.0/.

import os
import json
import io
import struct
import tarfile
import subprocess
import sys
from datetime import datetime, timedelta, timezone
from pathlib import Path
import tempfile
import unittest
from unittest import mock

import checkpoint
import extract_installer
import stage


class CheckpointTests(unittest.TestCase):
    def test_budget(self):
        now = datetime(2026, 1, 1, tzinfo=timezone.utc)
        self.assertEqual(stage.compile_budget((now + timedelta(hours=6)).isoformat(), now), 10800)
        self.assertEqual(stage.compile_budget((now + timedelta(hours=3)).isoformat(), now), 3600)
        self.assertEqual(stage.compile_budget((now + timedelta(hours=1)).isoformat(), now), 0)
        with self.assertRaises(ValueError):
            stage.compile_budget('2026-01-01T01:00:00', now)

    def test_archive_roundtrip_and_corruption(self):
        with tempfile.TemporaryDirectory() as temp:
            base = Path(temp)
            root = base / 'source'
            root.mkdir()
            data = root / 'file.txt'
            data.write_text('checkpoint data', encoding='utf-8')
            timestamp = 1700000000123456700
            os.utime(data, ns=(timestamp, timestamp))
            actual_stamp = data.stat().st_mtime_ns
            (root / 'folder').mkdir()
            (root / 'folder' / 'child.txt').write_text('nested', encoding='utf-8')
            os.symlink('folder', root / 'directory-link', target_is_directory=True)
            archive = base / 'checkpoint' / 'state.tar.gz'
            checkpoint.create_archive(root, archive)
            destination = base / 'restored'
            checkpoint.verify_checkpoint(archive, restore_root=destination)
            checkpoint.extract_archive(archive, destination)
            self.assertEqual((destination / 'file.txt').read_text(encoding='utf-8'), 'checkpoint data')
            self.assertEqual((destination / 'file.txt').stat().st_mtime_ns, actual_stamp)
            self.assertTrue((destination / 'directory-link').is_symlink())
            self.assertEqual((destination / 'directory-link' / 'child.txt').read_text(encoding='utf-8'), 'nested')
            with archive.open('ab') as stream:
                stream.write(b'corruption')
            with self.assertRaises(ValueError):
                checkpoint.verify_checkpoint(archive)

    @unittest.skipUnless(os.name == 'nt', 'Windows process-group test')
    def test_build_supervisor_success_and_timeout(self):
        with tempfile.TemporaryDirectory() as temp:
            self.assertEqual(stage.run_build([sys.executable, '-c', 'pass'], temp, 20), 0)
            self.assertEqual(stage.run_build([sys.executable, '-c', 'raise SystemExit(1)'], temp, 20), 1)
            self.assertEqual(stage.run_build([sys.executable, '-c', 'import time; time.sleep(60)'], temp, 3), 124)

    def test_resume_fix_accepts_only_expected_source_change(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            origin = root / 'origin'
            origin.mkdir()
            def git(*args, cwd=origin):
                return subprocess.check_output(['git', '-C', str(cwd), *args], text=True).strip()
            git('init')
            git('config', 'core.autocrlf', 'false')
            git('config', 'user.email', 'test@example.invalid')
            git('config', 'user.name', 'Test')
            sources = [origin / path for path in sorted(stage.RESUME_SOURCES)]
            for source in sources:
                source.parent.mkdir(parents=True, exist_ok=True)
                source.write_bytes(b'old\n')
            git('add', '.')
            git('commit', '-m', 'base')
            base = git('rev-parse', 'HEAD')
            for source in sources:
                source.write_bytes(b'fixed\n')
            git('commit', '-am', 'fix')
            target = git('rev-parse', 'HEAD')
            restored = root / 'restored'
            git('-c', 'core.autocrlf=false', 'clone', str(origin), str(restored), cwd=root)
            git('config', 'core.autocrlf', 'false', cwd=restored)
            git('checkout', '--detach', base, cwd=restored)
            marker = {'sha': base}
            with mock.patch.object(stage, 'ROOT', root), mock.patch.object(stage, 'BRAVE', restored), \
                 mock.patch.object(stage, 'RESUME_BASE', base), mock.patch.dict(os.environ, {'GITHUB_SHA': target}):
                stage.apply_resume_fix(marker)
                for path in stage.RESUME_SOURCES:
                    self.assertEqual((restored / path).read_bytes(), b'fixed\n')
                self.assertEqual(git('rev-parse', 'HEAD', cwd=restored), target)
                self.assertEqual(json.loads((root / 'checkpoint-commit.json').read_text())['sha'], target)
                with self.assertRaises(RuntimeError):
                    stage.apply_resume_fix({'sha': 'wrong'})

    def test_resume_existing_checkpoint_allows_only_workflow_changes(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            origin = root / 'origin'
            origin.mkdir()
            def git(*args, cwd=origin):
                return subprocess.check_output(['git', '-C', str(cwd), *args], text=True).strip()
            git('init')
            git('config', 'core.autocrlf', 'false')
            git('config', 'user.email', 'test@example.invalid')
            git('config', 'user.name', 'Test')
            workflow = origin / '.github/workflows/windows-checkpoint-build.yml'
            workflow.parent.mkdir(parents=True)
            workflow.write_bytes(b'old\n')
            git('add', '.')
            git('commit', '-m', 'base')
            base = git('rev-parse', 'HEAD')
            workflow.write_bytes(b'new\n')
            git('commit', '-am', 'workflow')
            target = git('rev-parse', 'HEAD')
            restored = root / 'restored'
            git('-c', 'core.autocrlf=false', 'clone', str(origin), str(restored), cwd=root)
            git('config', 'core.autocrlf', 'false', cwd=restored)
            git('checkout', '--detach', base, cwd=restored)
            with mock.patch.object(stage, 'ROOT', root), mock.patch.object(stage, 'BRAVE', restored), \
                 mock.patch.object(stage, 'CONTINUE_BASE', base), mock.patch.dict(os.environ, {'GITHUB_SHA': target}):
                marker = {'sha': base}
                stage.apply_resume_fix(marker)
                self.assertEqual(marker['sha'], target)
                self.assertEqual(git('rev-parse', 'HEAD', cwd=restored), target)

    def test_recover_installer_checks_marker_and_pe(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            archive = root / 'state.tar.gz'
            destination = root / 'installer.exe'
            image = bytearray(1024 * 1024)
            image[:2] = b'MZ'
            struct.pack_into('<I', image, 0x3c, 128)
            image[128:132] = b'PE\0\0'
            struct.pack_into('<H', image, 132, 0x8664)
            with tarfile.open(archive, 'w:gz') as stream:
                for name, data in ((extract_installer.MARKER, b'{"sha":"abc"}'),
                                   (extract_installer.INSTALLER, image)):
                    entry = tarfile.TarInfo(name)
                    entry.size = len(data)
                    stream.addfile(entry, io.BytesIO(data))
            with mock.patch.object(extract_installer, 'verify_checkpoint'):
                extract_installer.extract(archive, destination, 'abc')
                self.assertEqual(destination.read_bytes(), image)
                destination.unlink()
                with self.assertRaises(RuntimeError):
                    extract_installer.extract(archive, destination, 'wrong')
                self.assertFalse(destination.exists())

    def test_timestamp_repair(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            last = root / 'src/build/util/LASTCHANGE'
            last.parent.mkdir(parents=True)
            stamp = Path(str(last) + '.committime')
            last.write_text('LASTCHANGE=' + '0' * 40 + '\n', encoding='ascii')
            stamp.write_text('0', encoding='ascii')
            with mock.patch.object(stage, 'ROOT', root), mock.patch.object(stage.subprocess, 'check_output', return_value='a' * 40 + ' 1700000000\n'):
                stage.fix_timestamp()
                self.assertIn('LASTCHANGE=' + 'a' * 40, last.read_text(encoding='ascii'))
                self.assertEqual(stamp.read_text(encoding='ascii'), '1700000000')
                stage.subprocess.check_output.reset_mock()
                stage.fix_timestamp()
                stage.subprocess.check_output.assert_not_called()


if __name__ == '__main__':
    unittest.main()
