"""Assemble the website kit and checksums from a local Signal build. No upload."""
from pathlib import Path
from tempfile import TemporaryDirectory
import hashlib
import posixpath
import re
import subprocess
import zipfile

root = Path(__file__).resolve().parents[1]
dist = root / 'dist'
source = 'CGTerm-3.0-source.tar.gz'
kit = 'CGTerm-Signal-website-kit.zip'
packages = [
    'CGTerm-Signal.dmg', 'CGTerm-Signal-macos.zip', 'CGTerm-Signal-Setup.exe',
    'CGTerm-3.0-win32.zip', 'CGTerm-Signal-arm64.deb', 'CGTerm-Signal-amd64.deb',
]
for arch in ('aarch64', 'x86_64'):
    for kind in ('AppImage', 'flatpak'):
        name = f'CGTerm-Signal-{arch}.{kind}'
        if (dist / name).is_file():
            packages.append(name)


def digest(path):
    if path.is_symlink() or not path.is_file() or not path.stat().st_size:
        raise SystemExit(f'Missing or invalid package {path.name}')
    h = hashlib.sha256()
    with path.open('rb') as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b''):
            h.update(chunk)
    return h.hexdigest()


def check_links(path):
    with zipfile.ZipFile(path) as archive:
        corrupt = archive.testzip()
        if corrupt:
            raise SystemExit(f'Damaged ZIP member {corrupt}')
        for name in archive.namelist():
            if not name.endswith('.md') or '/docs/' not in name:
                continue
            for link in re.findall(r'\]\(([^)]+)\)', archive.read(name).decode()):
                if link.startswith(('https://', 'http://', '#')):
                    continue
                target = posixpath.join(posixpath.dirname(name), link.split('#')[0])
                if posixpath.normpath(target) not in archive.namelist():
                    raise SystemExit(f'Missing local link in {name} to {link}')


revision = subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=root, text=True).strip()
with TemporaryDirectory(dir=dist) as temp:
    stage = Path(temp)
    for artifact, prefix, files in [
        (source, 'CGTerm-3.0/', []),
        (kit, 'CGTerm-Signal/', ['docs/SIGNAL.md', 'docs/WEBSITE-SIGNAL-BETA2.md',
                                 'docs/BETA3.md', 'docs/WEBSITE-SIGNAL-BETA3.md',
                                 'docs/PARITY.md', 'docs/BETA-TESTING.md', 'docs/signal*.png',
                                 'assets/fonts/Board-fonts.txt', 'assets/KEYBOARD-PROFILES.md',
                                 'src/config.c']),
    ]:
        subprocess.run(['git', 'archive', '--prefix=' + prefix, '-o', str(stage / artifact),
                        revision, *files], cwd=root, check=True)
    check_links(stage / kit)
    paths = [dist / name for name in packages] + [stage / source, stage / kit]
    checksums = ''.join(f'{digest(path)}  {path.name}\n' for path in paths)
    (stage / 'SHA256SUMS').write_text(checksums, encoding='ascii')
    for name in (source, kit, 'SHA256SUMS'):
        (stage / name).replace(dist / name)
    print(f'Prepared {len(paths)} checksums and verified website links for {revision[:10]}.')
