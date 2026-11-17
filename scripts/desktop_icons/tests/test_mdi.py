import base64
import hashlib
import io
import json
from pathlib import Path
import sys
import tarfile
import tempfile
import unittest
from urllib.error import URLError

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from import_mdi import import_package
from update_mdi import resolve_home_assistant, sync_icons, STABLE_URL

APPROVED = b'Approved upstream licence fixture'


def make_package(version='9.2.3', license_text=APPROVED, svg=None, tags=None):
    package = {'name': '@mdi/svg', 'version': version, 'license': 'Apache-2.0'}
    meta = [
        {'name': 'lamp', 'aliases': ['reading-light'], 'tags': ['Household'] if tags is None else tags, 'author': 'Example'},
        {'name': 'apple', 'aliases': [], 'tags': ['Brand / Logos'], 'author': 'Example'},
    ]
    files = {
        'package/package.json': json.dumps(package).encode(),
        'package/meta.json': json.dumps(meta).encode(),
        'package/LICENSE': license_text,
        'package/svg/lamp.svg': svg or b'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><path d="M1 1H23V23H1Z"/></svg>',
    }
    buffer = io.BytesIO()
    with tarfile.open(fileobj=buffer, mode='w:gz') as archive:
        for name, data in files.items():
            member = tarfile.TarInfo(name)
            member.size = len(data)
            archive.addfile(member, io.BytesIO(data))
    data = buffer.getvalue()
    package['dist'] = {
        'tarball': f'https://registry.npmjs.org/@mdi/svg/-/svg-{version}.tgz',
        'integrity': 'sha512-' + base64.b64encode(hashlib.sha512(data).digest()).decode(),
    }
    return data, package


class MdiBuildTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.output = Path(self.temp.name)/'resources/mdi'
        self.cache = Path(self.temp.name)/'cache'
        (self.output/'licenses').mkdir(parents=True)
        (self.output/'licenses/Pictogrammers-LICENSE.txt').write_bytes(APPROVED)
        (self.output/'licenses/Apache-2.0.txt').write_bytes(b'Apache License\nVersion 2.0')
        (self.output/'catalog.json').write_bytes(b'original catalogue')

    def snapshot(self):
        return {str(p.relative_to(self.output)): p.read_bytes() for p in self.output.rglob('*') if p.is_file()}

    def downloader(self, archive, registry, version='9.2.3'):
        self.requests = []
        responses = {
            STABLE_URL: {'homeassistant': {'default': '2027.1.2'}},
            'https://raw.githubusercontent.com/home-assistant/core/2027.1.2/homeassistant/components/frontend/manifest.json':
                {'requirements': ['home-assistant-frontend==20270101.2']},
            'https://raw.githubusercontent.com/home-assistant/frontend/20270101.2/package.json':
                {'dependencies': {'@mdi/svg': version, '@mdi/js': version}},
            f'https://registry.npmjs.org/@mdi/svg/{version}': registry,
            registry['dist']['tarball']: archive,
        }
        def download(url):
            self.requests.append(url)
            data = responses[url]
            return data if isinstance(data, bytes) else json.dumps(data).encode()
        return download

    def test_follows_stable_core_then_exact_frontend_and_mdi(self):
        archive, package = make_package()
        resolved, version = resolve_home_assistant(download=self.downloader(archive, package))
        self.assertEqual(version, '9.2.3')
        self.assertEqual(resolved['frontendVersion'], '20270101.2')
        self.assertEqual(resolved['coreVersion'], '2027.1.2')
        self.assertFalse(any('/dev/' in url for url in self.requests))

    def test_explicit_ha_version_does_not_resolve_latest(self):
        archive, package = make_package()
        resolve_home_assistant('2027.1.2', self.downloader(archive, package))
        self.assertNotIn(STABLE_URL, self.requests)

    def test_rejects_unpinned_ha_mdi_dependency(self):
        archive, package = make_package()
        with self.assertRaisesRegex(ValueError, 'matching, exact'):
            resolve_home_assistant(download=self.downloader(archive, package, '^9.2.3'))

    def test_new_version_keeps_metadata_and_excludes_brands(self):
        archive, package = make_package()
        import_package(archive, package, self.output, '9.2.3')
        catalog = json.loads((self.output/'catalog.json').read_text())
        provenance = json.loads((self.output/'provenance.json').read_text())
        self.assertEqual(catalog['version'], '9.2.3')
        self.assertEqual([icon['name'] for icon in catalog['icons']], ['lamp'])
        self.assertEqual(catalog['icons'][0]['aliases'], ['reading-light'])
        self.assertEqual(catalog['icons'][0]['path'], 'M1 1H23V23H1Z')
        self.assertEqual(provenance['excluded'], ['mdi:apple'])
        self.assertIn('9.2.3', (self.output/'licenses/NOTICE.txt').read_text(encoding='utf-8'))

    def test_validation_failures_leave_generated_files_untouched(self):
        before = self.snapshot()
        cases = [
            (*make_package(license_text=b'Changed upstream licence'), '9.2.3'),
            (*make_package(svg=b'<svg viewBox="0 0 48 48"/>'), '9.2.3'),
            (*make_package(tags='not a tag list'), '9.2.3'),
            (*make_package(), '9.2.4'),
        ]
        for archive, package, expected in cases:
            with self.subTest(expected=expected, checksum=package['dist']['integrity']):
                with self.assertRaises(ValueError):
                    import_package(archive, package, self.output, expected)
                self.assertEqual(self.snapshot(), before)
        archive, package = make_package()
        with self.assertRaisesRegex(ValueError, 'SHA-512'):
            import_package(archive + b'corrupt', package, self.output, '9.2.3')
        self.assertEqual(self.snapshot(), before)
        package['license'] = 'Unreviewed'
        with self.assertRaisesRegex(ValueError, 'licence changed'):
            import_package(archive, package, self.output, '9.2.3')
        self.assertEqual(self.snapshot(), before)

    def test_sync_records_ha_versions_and_reuses_verified_archive(self):
        archive, package = make_package()
        download = self.downloader(archive, package)
        sync_icons(self.output, self.cache, download=download)
        provenance = json.loads((self.output/'provenance.json').read_text())
        self.assertEqual(provenance['homeAssistant']['coreVersion'], '2027.1.2')
        times = {p: p.stat().st_mtime_ns for p in self.output.rglob('*') if p.is_file()}
        self.requests.clear()
        sync_icons(self.output, self.cache, download=download)
        self.assertIn(STABLE_URL, self.requests)
        self.assertNotIn(package['dist']['tarball'], self.requests)
        self.assertEqual(times, {p: p.stat().st_mtime_ns for p in times})

    def test_corrupt_cache_is_downloaded_again(self):
        archive, package = make_package()
        self.cache.mkdir()
        (self.cache/'svg-9.2.3.tgz').write_bytes(b'corrupt')
        sync_icons(self.output, self.cache, download=self.downloader(archive, package))
        self.assertIn(package['dist']['tarball'], self.requests)
        self.assertEqual((self.cache/'svg-9.2.3.tgz').read_bytes(), archive)

    def test_network_failure_does_not_fall_back_to_old_icons(self):
        before = self.snapshot()
        def unavailable(url):
            raise URLError('offline')
        with self.assertRaises(URLError):
            sync_icons(self.output, self.cache, download=unavailable)
        self.assertEqual(self.snapshot(), before)


if __name__ == '__main__':
    unittest.main()
