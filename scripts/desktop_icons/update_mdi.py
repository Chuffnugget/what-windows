"""Sync icons with the exact MDI version shipped by stable Home Assistant."""
import argparse
import json
from pathlib import Path
import re
import sys
import urllib.request

from import_mdi import import_package, verify_integrity, write_if_changed

ROOT = Path(__file__).resolve().parents[2]
STABLE_URL = 'https://version.home-assistant.io/stable.json'
VERSION = r'[0-9]+\.[0-9]+\.[0-9]+'


def fetch(url):
    request = urllib.request.Request(url, headers={'User-Agent': 'WHAT-Desktop-icon-build/1.0'})
    with urllib.request.urlopen(request, timeout=30) as response:
        data = response.read(32 * 1024 * 1024 + 1)
    if len(data) > 32 * 1024 * 1024:
        raise ValueError('Icon download exceeds 32 MiB: ' + url)
    return data


def resolve_home_assistant(ha_version=None, download=fetch):
    if ha_version is None:
        ha_version = json.loads(download(STABLE_URL))['homeassistant']['default']
    if not re.fullmatch(VERSION, ha_version):
        raise ValueError('Expected an exact stable Home Assistant version')
    manifest_url = f'https://raw.githubusercontent.com/home-assistant/core/{ha_version}/homeassistant/components/frontend/manifest.json'
    manifest = json.loads(download(manifest_url))
    requirements = [r for r in manifest['requirements'] if r.startswith('home-assistant-frontend==')]
    if len(requirements) != 1:
        raise ValueError('Home Assistant does not pin one frontend version')
    frontend = requirements[0].split('==')[1]
    if not re.fullmatch(r'[0-9]{8}\.[0-9]+', frontend):
        raise ValueError('Unexpected Home Assistant frontend version: ' + frontend)
    package_url = f'https://raw.githubusercontent.com/home-assistant/frontend/{frontend}/package.json'
    package = json.loads(download(package_url))
    mdi = package['dependencies']['@mdi/svg']
    if not re.fullmatch(VERSION, mdi) or package['dependencies'].get('@mdi/js') != mdi:
        raise ValueError('HA must pin matching, exact @mdi/svg and @mdi/js versions')
    return {
        'coreVersion': ha_version, 'frontendVersion': frontend,
        'frontendManifestUrl': manifest_url, 'frontendPackageUrl': package_url,
    }, mdi


def sync_icons(output, cache, ha_version=None, download=fetch):
    resolved, version = resolve_home_assistant(ha_version, download)
    registry = json.loads(download(f'https://registry.npmjs.org/@mdi/svg/{version}'))
    if registry.get('name') != '@mdi/svg' or registry.get('version') != version:
        raise ValueError('Registry package does not match the HA dependency')
    url = f'https://registry.npmjs.org/@mdi/svg/-/svg-{version}.tgz'
    if registry['dist']['tarball'] != url:
        raise ValueError('Unexpected MDI archive origin')
    archive = cache / f'svg-{version}.tgz'
    archive_bytes = archive.read_bytes() if archive.exists() else None
    if archive_bytes is not None:
        try:
            verify_integrity(archive_bytes, registry)
        except ValueError:
            archive_bytes = None
    if archive_bytes is None:
        archive_bytes = download(url)
        verify_integrity(archive_bytes, registry)
        write_if_changed(archive, archive_bytes)
    import_package(archive_bytes, registry, output, version, resolved)
    print(f"HA {resolved['coreVersion']} / frontend {resolved['frontendVersion']} -> MDI {version}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--ha-version', help='Pin a stable HA release instead of resolving the latest stable release')
    parser.add_argument('--cache-dir', type=Path, default=ROOT/'build/.mdi-cache')
    args = parser.parse_args()
    try:
        sync_icons(ROOT/'qml/desktop/mdi', args.cache_dir, args.ha_version)
    except (OSError, ValueError, KeyError, TypeError) as error:
        print(f'MDI sync failed: {error}. Build stopped; no stale-icon fallback.', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
