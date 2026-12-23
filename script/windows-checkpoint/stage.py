# Copyright (c) 2026 The Brave Authors. All rights reserved.
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this file,
# You can obtain one at https://mozilla.org/MPL/2.0/.
"""Run a bounded Windows build and save or restore its resumable state."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from datetime import datetime, timezone

from checkpoint import create_archive, extract_archive, verify_checkpoint
from windows_build_process import run_build

ROOT = Path('D:/brave-ci')
ARCHIVE = Path('D:/brave-checkpoint/state.tar.gz')
BRAVE = ROOT / 'src/brave'
OUT = ROOT / 'src/out/Release'


def output(name, value):
    with open(os.environ['GITHUB_OUTPUT'], 'a', encoding='utf-8') as stream:
        print(f'{name}={value}', file=stream)


def run(*command, cwd=None):
    print('+', ' '.join(map(str, command)), flush=True)
    subprocess.run(list(map(str, command)), cwd=cwd, check=True)


def prepare():
    if ROOT.exists():
        raise RuntimeError('Build root already exists; refusing to overwrite it')
    BRAVE.mkdir(parents=True)
    run('git', 'init', BRAVE)
    run('git', '-C', BRAVE, 'remote', 'add', 'origin', 'https://github.com/OracleP5R/brave-core.git')
    run('git', '-C', BRAVE, 'fetch', '--depth=1', 'origin', os.environ['GITHUB_SHA'])
    run('git', '-C', BRAVE, 'checkout', '--detach', 'FETCH_HEAD')
    head = subprocess.check_output(['git', '-C', str(BRAVE), 'rev-parse', 'HEAD'], text=True).strip()
    if head != os.environ['GITHUB_SHA']:
        raise RuntimeError('Checkout does not match workflow commit')
    env = {
        'is_brave_release_build': '0',
        'brave_google_api_key': 'not-a-real-key',
        'brave_safebrowsing_api_key': 'not-a-real-key',
        'brave_services_key': 'not-a-real-key',
        'brave_stats_api_key': 'not-a-real-key',
        'brave_sync_endpoint': 'https://sync-v2.brave.com/v2',
        'google_default_client_id': 'not-a-real-id',
        'google_default_client_secret': 'not-a-real-secret',
        'service_key_aichat': 'not-a-real-key',
        'service_key_search': 'not-a-real-key',
        'service_key_stt': 'not-a-real-key',
    }
    (BRAVE / '.env').write_text(''.join(f'{k}={v}\n' for k,v in env.items()), encoding='utf-8')
    pnpm = shutil.which('pnpm.cmd')
    if not pnpm:
        raise RuntimeError('pnpm.cmd not found')
    run(pnpm, 'run', 'init', '--no-history', cwd=BRAVE)
    (ROOT / 'checkpoint-commit.json').write_text(json.dumps({'sha': head}), encoding='utf-8')
    create_archive(ROOT, ARCHIVE)
    output('finished', 'false')


# Only the original stage-4 checkpoint or the known resumed checkpoint may be
# migrated; arbitrary source trees must not be mixed with build outputs.
RESUME_BASE = '3d957609dee66adf80ed79cc7f0be0edfef779b7'
CONTINUE_BASE = '5e5a71fa058d7a314870ae86e9c86cb967d0bf6d'
CONTINUE_BASE_2 = '0b8bd641f222770493ea7d3b7d4dc0d1b62b28e0'
RESUME_SOURCES = {
    'renderer/brave_render_thread_observer.cc',
    'browser/ui/views/liquid_glass/liquid_glass_native_backdrop_win.cc',
    'components/liquid_glass/renderer/liquid_glass_renderer_config.h',
}
RESUME_ALLOWED = RESUME_SOURCES | {
    '.github/workflows/windows-checkpoint-build.yml',
    '.github/workflows/windows-checkpoint-stage.yml',
    'script/windows-checkpoint/stage.py',
    'script/windows-checkpoint/windows_build_process.py',
    'script/windows-checkpoint/test_checkpoint.py',
}


def apply_resume_fix(marker):
    target = os.environ['GITHUB_SHA']
    base = marker.get('sha')
    if base not in (RESUME_BASE, CONTINUE_BASE, CONTINUE_BASE_2):
        raise RuntimeError('Unexpected source commit in rescue checkpoint')
    head = subprocess.check_output(['git', '-C', str(BRAVE), 'rev-parse', 'HEAD'], text=True).strip()
    if head != base:
        raise RuntimeError('Checkpoint git HEAD does not match its marker')
    run('git', '-C', BRAVE, 'fetch', '--depth=1', 'origin', target)
    changed = set(subprocess.check_output(
        ['git', '-C', str(BRAVE), 'diff', '--name-only', base, target],
        text=True).splitlines())
    allowed = RESUME_ALLOWED if base == RESUME_BASE else RESUME_ALLOWED - RESUME_SOURCES
    if not changed <= allowed or (base == RESUME_BASE and not RESUME_SOURCES <= changed):
        raise RuntimeError(f'Refusing unsupported changes when resuming checkpoint: {changed}')
    replacements = {}
    for path in sorted(RESUME_SOURCES if base == RESUME_BASE else ()):
        source = BRAVE / path
        original = subprocess.check_output(['git', '-C', str(BRAVE), 'show', f'{base}:{path}'])
        if source.read_bytes() != original:
            raise RuntimeError(f'Checkpoint source file has unexpected modifications: {path}')
        replacement = subprocess.check_output(['git', '-C', str(BRAVE), 'show', f'{target}:{path}'])
        if replacement == original:
            raise RuntimeError(f'Resume source fix is missing: {path}')
        replacements[source] = replacement
    # Move HEAD and index without touching generated build files, then update
    # only the verified build-affecting source files.
    run('git', '-C', BRAVE, 'reset', '--mixed', target)
    for source, replacement in replacements.items():
        source.write_bytes(replacement)
    marker['sha'] = target
    (ROOT / 'checkpoint-commit.json').write_text(json.dumps(marker), encoding='utf-8')
    print(f'Applied verified resume fix from {target}', flush=True)


def restore():
    verify_checkpoint(ARCHIVE, restore_root=ROOT)
    extract_archive(ARCHIVE, ROOT)
    marker = json.loads((ROOT / 'checkpoint-commit.json').read_text(encoding='utf-8'))
    if os.environ.get('RESUME_FIX', '').lower() == 'true':
        apply_resume_fix(marker)
    if marker['sha'] != os.environ['GITHUB_SHA']:
        raise RuntimeError('Checkpoint does not match workflow commit')
    # This runner and downloaded artifact are ephemeral CI data.
    ARCHIVE.unlink()
    ARCHIVE.with_name('state-manifest.json').unlink()


def fix_timestamp():
    last = ROOT / 'src/build/util/LASTCHANGE'
    stamp = Path(str(last) + '.committime')
    value = stamp.read_text(encoding='ascii').strip()
    if value.isdigit() and 2142000 < int(value) <= 4294967295 and 'LASTCHANGE=' + '0'*40 not in last.read_text(encoding='utf-8'):
        return
    head, commit_time = subprocess.check_output(['git', '-C', str(BRAVE), 'log', '-1', '--format=%H %ct'], text=True).split()
    timestamp = int(commit_time)
    if not 2142000 < timestamp <= 4294967295:
        raise RuntimeError('Invalid HEAD timestamp')
    last.write_text(f'LASTCHANGE={head}\nLASTCHANGE_YEAR={datetime.fromtimestamp(timestamp, timezone.utc).year}\n', encoding='ascii')
    stamp.write_text(str(timestamp), encoding='ascii')


def compile_budget(deadline, now=None):
    """Leave two hours for interruption, checkpointing and artifact upload."""
    end = datetime.fromisoformat(deadline.replace('Z', '+00:00'))
    if end.tzinfo is None:
        raise ValueError('Build deadline must include a timezone')
    remaining = int((end - (now or datetime.now(timezone.utc))).total_seconds())
    return max(0, min(180 * 60, remaining - 120 * 60))


def compile_stage():
    restore()
    fix_timestamp()
    pnpm = shutil.which('pnpm.cmd')
    if not pnpm:
        raise RuntimeError('pnpm.cmd not found')
    os.environ['SISO_LIMITS'] = 'local=2'
    command = [pnpm, 'run', 'create_dist', 'Release', '--skip_signing']
    seconds = compile_budget(os.environ['BUILD_DEADLINE'])
    if seconds < 600:
        raise RuntimeError('Insufficient time remains for a useful build and safe checkpoint; previous artifact is retained.')
    print(f'Compilation budget: {seconds // 60} minutes; at least 120 minutes reserved for checkpoint and upload.', flush=True)
    result = run_build(command, BRAVE, seconds)
    if result == 0:
        installers = list(OUT.glob('brave_installer*.exe'))
        if not installers:
            raise RuntimeError('Build succeeded but brave_installer*.exe was not found')
        dest = Path('D:/brave-installer')
        dest.mkdir(exist_ok=True)
        shutil.copy2(installers[0], dest / 'brave_installer.exe')
        output('finished', 'true')
        return
    if result not in (1, 124):
        raise RuntimeError(f'Build failed or could not be stopped safely: {result}')
    if (OUT / 'gn_gen.guard').exists() or not (OUT / 'build.ninja').exists():
        raise RuntimeError('GN generation did not finish; refusing checkpoint')
    # Guard is left only by the intentionally interrupted CI build.
    (OUT / 'build.guard').unlink(missing_ok=True)
    create_archive(ROOT, ARCHIVE)
    if result == 1:
        output('failure_checkpoint', 'true')
        raise RuntimeError('Build failed; a recovery checkpoint was saved for upload.')
    output('finished', 'false')


if __name__ == '__main__':
    if sys.argv[1:] == ['prepare']:
        prepare()
    elif sys.argv[1:] == ['compile']:
        compile_stage()
    else:
        raise SystemExit('Usage: stage.py prepare|compile')
