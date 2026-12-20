"""Build the per-user Signal installer from the cross-compiled portable files."""
from pathlib import Path
from tempfile import TemporaryDirectory
import os
import re
import shutil
import zipfile
import subprocess

root = Path(__file__).resolve().parents[1]
dist = root / 'dist' / 'win32'
files = [dist / 'cgterm-signal.exe', *sorted(dist.glob('*.dll'))]
for directory in ['assets', 'licenses']:
    files += sorted(p for p in (dist / directory).rglob('*') if p.is_file())
if not (dist / 'assets/fonts/signal.bmp').is_file() or not (dist / 'SDL.dll').is_file():
    raise SystemExit('Run scripts/cross-compile-win.sh first')

# Opt in with an installed signing certificate. No private key files or
# passwords are passed through the command line or written to the source tree.
certificate = os.environ.get('CGTERM_WINDOWS_CERT_SHA1', '')
timestamp = os.environ.get('CGTERM_TIMESTAMP_URL', '')
if certificate or timestamp:
    if not re.fullmatch(r'[A-Fa-f0-9]{40}', certificate) or not re.fullmatch(r'https://[^\s]+', timestamp):
        raise SystemExit('Set a 40-digit certificate thumbprint and an HTTPS timestamp URL')
    if not shutil.which('signtool'):
        raise SystemExit('Sign on a Windows machine with signtool and an installed certificate')


def sign(path):
    if not certificate:
        return
    subprocess.run(['signtool', 'sign', '/sha1', certificate, '/fd', 'SHA256', '/tr', timestamp,
                    '/td', 'SHA256', str(path)], check=True)
    subprocess.run(['signtool', 'verify', '/pa', str(path)], check=True)


sign(dist / 'cgterm-signal.exe')
if certificate:
    # Replace the cross-build's unsigned portable copy as well.
    archive = root / 'dist' / 'CGTerm-3.0-win32.zip'
    with TemporaryDirectory(dir=archive.parent) as temp:
        signed_zip = Path(temp) / archive.name
        with zipfile.ZipFile(signed_zip, 'w', compression=zipfile.ZIP_DEFLATED) as out:
            for path in sorted(dist.rglob('*')):
                if path.is_file() and not path.name.startswith(('.DS_Store', '._')):
                    out.write(path, path.relative_to(dist.parent))
        signed_zip.replace(archive)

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
(root / 'build').mkdir(exist_ok=True)
for kind, lines in [('install', install), ('uninstall', remove)]:
    (root / 'build' / f'signal-{kind}.nsh').write_text('\n'.join(lines)+'\n', encoding='utf-8')
subprocess.run(['makensis', '-V3', 'signal-installer.nsi'], cwd=root / 'scripts', check=True)

sign(root / 'dist' / 'CGTerm-Signal-Setup.exe')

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
