"""Verify standalone Windows SDL2 test binaries have SDL2.dll staged beside them.

Suppresses Windows hard-error modal dialogs (SEM_FAILCRITICALERRORS) so a
missing DLL fails immediately with STATUS_DLL_NOT_FOUND (0xC0000135) instead
of hanging CTest behind a csrss.exe System Error popup, and strips PATH to
System32 so a global SDL2.dll on the developer machine cannot mask a broken
standalone build directory.
"""
import argparse
import ctypes
import os
from pathlib import Path
import subprocess
import sys
import tempfile

SEM_FAILCRITICALERRORS = 0x0001
SEM_NOGPFAULTERRORBOX = 0x0002
STATUS_DLL_NOT_FOUND = 0xC0000135


def suppress_windows_error_dialogs() -> None:
    if sys.platform == 'win32':
        kernel32 = ctypes.windll.kernel32
        previous = kernel32.SetErrorMode(0)
        kernel32.SetErrorMode(previous | SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX)


def hermetic_env() -> dict:
    env = os.environ.copy()
    if sys.platform == 'win32':
        system_root = env.get('SystemRoot') or r'C:\Windows'
        env['PATH'] = str(Path(system_root) / 'System32')
    return env


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--fixture', required=True, help='Built SDL2-linked test executable')
    parser.add_argument('--sdl2-dll', required=True, help='Resolved $<TARGET_FILE:SDL2::SDL2> path')
    args = parser.parse_args()

    suppress_windows_error_dialogs()

    fixture = Path(args.fixture).resolve()
    sdl2_dll = Path(args.sdl2_dll).resolve()
    assert fixture.is_file(), f'Missing fixture executable: {fixture}'
    assert sdl2_dll.is_file(), f'Missing source SDL2 shared library: {sdl2_dll}'

    staged_dll = fixture.parent / sdl2_dll.name
    with tempfile.TemporaryDirectory(prefix='genesis-sdl2-stage-') as tmp:
        proc = subprocess.run(
            [str(fixture), tmp],
            env=hermetic_env(),
            capture_output=True,
            text=True,
            timeout=30,
        )

    unsigned_rc = proc.returncode & 0xFFFFFFFF
    if unsigned_rc == STATUS_DLL_NOT_FOUND:
        raise AssertionError(
            f'{fixture.name} failed with STATUS_DLL_NOT_FOUND (0xC0000135); '
            f'staged DLL present={staged_dll.is_file()} at {staged_dll}'
        )
    assert proc.returncode == 0, (
        f'{fixture.name} exited with {proc.returncode} (0x{unsigned_rc:08X})\n'
        f'stdout:\n{proc.stdout}\nstderr:\n{proc.stderr}'
    )
    assert staged_dll.is_file(), f'Expected staged {sdl2_dll.name} beside {fixture}: {staged_dll}'
    assert 'PASS evidence ownership' in proc.stdout, proc.stdout
    print(f'PASS standalone SDL2 runtime staging: {staged_dll.name} staged beside {fixture.name}')


if __name__ == '__main__':
    main()
