#!/usr/bin/env python3
"""Apply the v0.4.2 navigation patch to the verified v0.4.1a source tree.

Run from gmrender-resurrect-0.3. Uses the repository patches directory.
The check mode produces and verifies a temporary result but changes no source.
"""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

BEFORE = 'e89ed9703e367b51239a83ad9d43c29f502c56774820610a28cc5e42c8303335'
AFTER = '0dd9eefbbd31c8637af58898466d9d72ba8a3f2797f10fc5e78b19f9d5d372a5'
PATCH_HASH = 'da06ac10d2c7b7f6508dc63d2058403bdaa2b45aa0b1cedd8fca3100d29b5b3e'
PATCH_NAME = '0006-indexed-playlist-navigation.patch'


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true', help='validate only')
    args = parser.parse_args()
    source = Path('src/upnp_transport.c').resolve()
    patch = Path(__file__).resolve().parents[1] / "patches" / PATCH_NAME
    backup = Path('../v0.4.2-prepatch').resolve()
    archive = Path('../patches', PATCH_NAME).resolve()
    try:
        if not source.is_file() or not patch.is_file():
            raise RuntimeError('Run from the source tree with the repository patch available')
        actual = sha(source)
        if actual != BEFORE:
            raise RuntimeError(f'Source checksum mismatch: {actual}\nExpected: {BEFORE}\nNo source changes made')
        print('PASS: exact v0.4.1a transport source checksum')
        if sha(patch) != PATCH_HASH:
            raise RuntimeError('Patch checksum mismatch')
        print('PASS: patch checksum')
        if backup.exists() or archive.exists():
            raise RuntimeError('Backup or archived patch already exists; refusing to overwrite')
        with tempfile.TemporaryDirectory(prefix='.v042-', dir=source.parent) as temp:
            result = Path(temp, 'upnp_transport.c')
            subprocess.run(['patch', '--batch', '--forward', '--fuzz=0',
                            '-o', str(result), str(source), str(patch)], check=True)
            if sha(result) != AFTER:
                raise RuntimeError('Patched result checksum mismatch')
            print('PASS: patch applies exactly and resulting source checksum matches')
            if args.check:
                print('PASS: validation complete; no source changes made')
                return
            # Preserve the original before touching the working source.
            if sha(source) != BEFORE:
                raise RuntimeError('Source changed during validation')
            backup.mkdir()
            shutil.copy2(source, backup / source.name)
            archive.parent.mkdir(exist_ok=True)
            # Never silently replace an existing patch.
            with archive.open('xb') as target:
                target.write(patch.read_bytes())
            os.chmod(result, source.stat().st_mode & 0o777)
            os.replace(result, source)
            print('PASS: v0.4.2 source patch applied')
            print('Backup:', backup)
            print('Patch:', archive)
    except (OSError, RuntimeError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f'ABORT: {exc}\nIf application was interrupted, inspect the backup before retrying.\n')


if __name__ == '__main__':
    main()
