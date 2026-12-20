"""Build the per-user Signal installer from the cross-compiled portable files."""
from pathlib import Path
from tempfile import TemporaryDirectory
import shutil
import subprocess

root = Path(__file__).resolve().parents[1]
dist = root / 'dist' / 'win32'
files = [dist / 'cgterm-signal.exe', *sorted(dist.glob('*.dll'))]
for directory in ['assets', 'licenses']:
    files += sorted(p for p in (dist / directory).rglob('*') if p.is_file())
if not (dist / 'assets/fonts/signal.bmp').is_file() or not (dist / 'SDL.dll').is_file():
    raise SystemExit('Run scripts/cross-compile-win.sh first')

# Only remove files we actually install. Preserve custom profiles and downloads.
install, remove, folders = [], [], set()
for file in sorted(files, key=lambda p: (str(p.parent), p.name)):
    name = file.relative_to(dist)
    if any(c in str(name) for c in '"$!\n\r'):
        raise ValueError(f'Unsupported NSIS filename: {name}')
    path = str(name).replace('/', '\\')
    parent = str(name.parent).replace('/', '\\')
    if parent != '.' and parent not in folders:
        install.append(f'SetOutPath "$INSTDIR\\{parent}"')
        folders.add(parent)
    install.append(f'File "..\\dist\\win32\\{path}"')
    remove.append(f'Delete "$INSTDIR\\{path}"')
for folder in sorted(folders - {'.'}, key=len, reverse=True):
    remove.append(f'RMDir "$INSTDIR\\{folder}"')
for kind, lines in [('install', install), ('uninstall', remove)]:
    (root / 'build' / f'signal-{kind}.nsh').write_text('\n'.join(lines)+'\n', encoding='utf-8')
subprocess.run(['makensis', '-V3', 'signal-installer.nsi'], cwd=root / 'scripts', check=True)

# Validate the actual archive, including paths after switching directories.
extractor = shutil.which('7zz') or shutil.which('7z')
if extractor:
    with TemporaryDirectory() as output:
        subprocess.run([extractor, 'x', '-bso0', '-o'+output,
                        str(root / 'dist' / 'CGTerm-Signal-Setup.exe')], check=True)
        for file in files:
            unpacked = Path(output) / file.relative_to(dist)
            if not unpacked.is_file() or file.read_bytes() != unpacked.read_bytes():
                raise SystemExit(f'Installer file mismatch: {file}')
        print(f'Verified {len(files)} installed paths and file contents.')
