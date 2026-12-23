# Copyright (c) 2026 The Brave Authors. All rights reserved.
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this file,
# You can obtain one at https://mozilla.org/MPL/2.0/.
"""Recover the previously completed installer target from a verified checkpoint."""
import hashlib
import json
from pathlib import Path
import shutil
import struct
import tarfile

from checkpoint import verify_checkpoint

ARCHIVE = Path('D:/brave-checkpoint/state.tar.gz')
DESTINATION = Path('D:/brave-installer/brave_installer.exe')
EXPECTED_SHA = '0b8bd641f222770493ea7d3b7d4dc0d1b62b28e0'
MARKER = './checkpoint-commit.json'
INSTALLER = './src/out/Release/brave_installer.exe'


def extract(archive, destination, expected_sha):
    verify_checkpoint(archive)
    marker = None
    found = False
    destination.parent.mkdir(parents=True, exist_ok=True)
    if destination.exists():
        raise RuntimeError('Refusing to overwrite an existing installer')
    try:
        with tarfile.open(archive, mode='r|gz', stream=True) as stream:
            for member in stream:
                if member.name not in (MARKER, INSTALLER):
                    continue
                if not member.isfile():
                    raise RuntimeError(f'Unexpected checkpoint member type: {member.name}')
                if member.name == MARKER:
                    if marker is not None or member.size > 4096:
                        raise RuntimeError('Invalid or duplicate checkpoint marker')
                    marker = json.load(stream.extractfile(member))
                else:
                    if found or member.size < 1024 * 1024:
                        raise RuntimeError('Invalid or duplicate installer')
                    found = True
                    with stream.extractfile(member) as source, destination.open('xb') as output:
                        shutil.copyfileobj(source, output, length=1024 * 1024)
        if not marker or marker.get('sha') != expected_sha:
            raise RuntimeError('Checkpoint does not match expected source commit')
        if not found:
            raise RuntimeError('No completed brave_installer.exe found in checkpoint')
        with destination.open('rb') as installer:
            if installer.read(2) != b'MZ':
                raise RuntimeError('Installer is not a Windows PE executable')
            installer.seek(0x3c)
            offset = struct.unpack('<I', installer.read(4))[0]
            if offset < 64 or offset > destination.stat().st_size - 6:
                raise RuntimeError('Invalid PE header offset')
            installer.seek(offset)
            if installer.read(4) != b'PE\0\0' or struct.unpack('<H', installer.read(2))[0] != 0x8664:
                raise RuntimeError('Installer is not a Windows x64 PE executable')
            installer.seek(0)
            digest = hashlib.file_digest(installer, 'sha256').hexdigest()
        print(f'Recovered unsigned x64 installer: {destination.stat().st_size} bytes, SHA-256 {digest}', flush=True)
    except Exception:
        destination.unlink(missing_ok=True)
        raise


if __name__ == '__main__':
    extract(ARCHIVE, DESTINATION, EXPECTED_SHA)
