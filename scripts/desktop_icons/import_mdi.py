"""Validate and import a pinned official MDI archive; normally called by update_mdi.py."""
import argparse
import base64
import hashlib
import io
import json
import os
from pathlib import Path
import re
import sys
import tarfile
import tempfile
import xml.etree.ElementTree as ET


def write_if_changed(path, data):
    path = Path(path)
    if path.exists() and path.read_bytes() == data:
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as file:
        temporary = Path(file.name)
        file.write(data)
    try:
        os.replace(temporary, path)
    finally:
        temporary.unlink(missing_ok=True)


def verify_integrity(archive, package):
    digest = 'sha512-' + base64.b64encode(hashlib.sha512(archive).digest()).decode()
    if package['dist'].get('integrity') != digest:
        raise ValueError('MDI archive does not match upstream SHA-512 integrity')
    return digest


def import_package(archive, package, output, expected_version, home_assistant=None):
    if package.get('name') != '@mdi/svg' or package.get('version') != expected_version:
        raise ValueError('Archive package must match the pinned MDI version')
    if not re.fullmatch(r'[0-9]+\.[0-9]+\.[0-9]+', expected_version):
        raise ValueError('Expected an exact MDI version')
    if package.get('license') != 'Apache-2.0':
        raise ValueError('MDI package licence changed; review it before importing')
    digest = verify_integrity(archive, package)
    output = Path(output)
    licences = output/'licenses'
    approved_license = (licences/'Pictogrammers-LICENSE.txt').read_bytes()
    apache = (licences/'Apache-2.0.txt').read_bytes()
    if b'Version 2.0' not in apache:
        raise ValueError('Missing Apache 2.0 licence text')
    with tarfile.open(fileobj=io.BytesIO(archive)) as tar:
        members = {m.name: m for m in tar.getmembers()}
        def read(name):
            member = members[name]
            if not member.isfile() or member.size > 16 * 1024 * 1024:
                raise ValueError('Unexpected archive member: ' + name)
            return tar.extractfile(member).read()
        bundled = json.loads(read('package/package.json'))
        if bundled.get('name') != '@mdi/svg' or bundled.get('version') != expected_version or bundled.get('license') != 'Apache-2.0':
            raise ValueError('Archive identity/licence differs from registry metadata')
        upstream_license = read('package/LICENSE')
        if upstream_license.split() != approved_license.split():
            raise ValueError('Upstream licence text changed; review it before importing')
        meta = json.loads(read('package/meta.json'))
        included, excluded, names = [], [], set()
        for icon in meta:
            name, tags = icon['name'], icon['tags']
            if not isinstance(tags, list) or not all(isinstance(tag, str) for tag in tags):
                raise ValueError('Missing licence-filter metadata for ' + name)
            if not re.fullmatch(r'[a-z0-9]+(?:-[a-z0-9]+)*', name) or name in names:
                raise ValueError('Invalid or duplicate icon name: ' + name)
            names.add(name)
            if any('brand' in tag.lower() or 'logo' in tag.lower() for tag in tags):
                excluded.append('mdi:' + name)
                continue
            svg = ET.fromstring(read('package/svg/' + name + '.svg'))
            paths = list(svg)
            if svg.attrib.get('viewBox') != '0 0 24 24' or len(paths) != 1 or paths[0].tag != '{http://www.w3.org/2000/svg}path' or set(paths[0].attrib) != {'d'} or not paths[0].attrib['d']:
                raise ValueError('Unsupported SVG structure: ' + name)
            included.append({**icon, 'path': paths[0].attrib['d']})
    if not included:
        raise ValueError('MDI catalogue would be empty')
    catalogue = {
        'notice': 'Modified for WHAT Desktop / ChuffHUD: brand/logo icons excluded; upstream SVG paths and metadata combined. See licenses/NOTICE.txt.',
        'version': expected_version, 'icons': included,
    }
    provenance = {
        'package': '@mdi/svg', 'version': expected_version, 'url': package['dist']['tarball'],
        'integrity': digest, 'included': len(included), 'excluded': excluded,
        'policy': 'Exclude upstream Brand / Logos category; preserve canonical names, aliases, tags, author and SVG paths.',
        'licenseSource': 'https://pictogrammers.com/docs/general/license/',
    }
    if home_assistant:
        provenance['homeAssistant'] = home_assistant
    # All checks finish before any generated project file is replaced.
    files = {
        'catalog.json': json.dumps(catalogue, separators=(',', ':'), ensure_ascii=False).encode(),
        'provenance.json': json.dumps(provenance, indent=2).encode(),
        'licenses/Pictogrammers-LICENSE.txt': upstream_license,
        'licenses/Apache-2.0.txt': apache,
        'licenses/NOTICE.txt': NOTICE.format(version=expected_version).encode(),
        'licenses/MIT.txt': MIT.encode(),
    }
    for rel, data in files.items():
        write_if_changed(output/rel, data)
    print(f'Imported {len(included)} icons; excluded {len(excluded)} brand/logo icons; checksum verified.')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=Path)
    parser.add_argument('registry', type=Path)
    parser.add_argument('--version', required=True)
    args = parser.parse_args()
    try:
        import_package(args.archive.read_bytes(), json.loads(args.registry.read_text(encoding='utf-8-sig')),
                       Path(__file__).resolve().parents[1]/'resources/mdi', args.version)
    except (OSError, ValueError, KeyError, TypeError, tarfile.TarError, ET.ParseError) as error:
        print(f'MDI import failed: {error}', file=sys.stderr)
        return 1
    return 0


NOTICE = 'Material Design Icons {version} — Pictogrammers / Austin Andrews and contributors\nhttps://github.com/Templarian/MaterialDesign-SVG\nhttps://pictogrammers.com/docs/general/license/\n\nIcons: Apache License 2.0. Non-icon metadata: MIT, per the upstream licence.\nThe upstream licence and Apache 2.0 / MIT texts accompany this notice.\nIndividual author credits are preserved in catalog.json.\n\nModifications for WHAT Desktop / ChuffHUD:\nThe upstream Brand / Logos category has been excluded. Remaining SVG paths and\nmetadata have been combined into catalog.json for vector rendering and search.\nThe SVG path data, canonical names and aliases are unchanged. See provenance.json\nfor the pinned package checksum and complete exclusion list. No Home Assistant\nsource or branding is bundled as part of this icon library.\n'
MIT = 'MIT License\n\nPictogrammers / Austin Andrews and contributors. Individual author credits\nare retained in catalog.json. See the accompanying upstream licence.\n\nPermission is hereby granted, free of charge, to any person obtaining a copy\nof this software and associated documentation files (the "Software"), to deal\nin the Software without restriction, including without limitation the rights\nto use, copy, modify, merge, publish, distribute, sublicense, and/or sell\ncopies of the Software, and to permit persons to whom the Software is\nfurnished to do so, subject to the following conditions:\n\nThe above copyright notice and this permission notice shall be included in\nall copies or substantial portions of the Software.\n\nTHE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR\nIMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,\nFITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE\nAUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER\nLIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,\nOUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN\nTHE SOFTWARE.\n'

if __name__ == '__main__':
    sys.exit(main())
