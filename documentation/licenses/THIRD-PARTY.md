# Third-party components in the Windows binary

WHAT source is LGPL-3.0-or-later. This package dynamically links Qt and
OpenSSL. Users may replace these libraries and rebuild or relink WHAT. All our
C++/QML source and build scripts are provided in the matching Source.zip release asset.
The matching Qt source archives are published alongside each release. Rebuilding
instructions are in `documentation/REBUILDING.md` in the source checkout and
`licenses/REBUILDING.md` in binary releases. There is no restriction on reverse
engineering for debugging modified library versions.

## Qt 6.11.2

Copyright The Qt Company and other Qt contributors. Uses Qt Base (Core, GUI,
Widgets, Network, OpenGL, Concurrent), Qt Declarative (QML, Quick, Controls, Layouts, Shapes),
Qt WebSockets, Qt Image Formats and Qt SVG, under their LGPLv3 option. The
build uses the Qt Shader Tools compiler. WHAT does not ship Qt Charts, Qt MQTT,
Qt HTTP Server, Qt Virtual Keyboard, Qt WebEngine or Qt Lottie.

Qt Image Formats includes libtiff 4.7.2 and libwebp 1.6.0 in the TIFF and WebP
plugins. See `licenses/qtimageformats/src/3rdparty/libtiff/COPYRIGHT` and
`licenses/qtimageformats/src/3rdparty/libwebp/` for licence and patent notices.

Exact, unmodified corresponding source is freely available from Qt:
https://download.qt.io/archive/qt/6.11/6.11.2/single/qt-everywhere-src-6.11.2.tar.xz
Individual module archives are also available at:
https://download.qt.io/archive/qt/6.11/6.11.2/submodules/

The source tree preserves Qt's licence texts and embedded third-party notices
under `licenses/` and `documentation/licenses/`. Binary releases combine them
under `licenses/`. `qt_attribution.json` files identify
third-party packages and their terms. Binary releases use the target MSVC
kit's module inventories in `licenses/sbom/`. The checkout's historical MinGW
inventories are excluded from binary releases. Upstream inventories also include
build tools and optional components. For the actual deployed DLLs and their
hashes, use `licenses/DEPENDENCIES.json`. Qt itself is dynamically linked without local source
modifications. Use a Qt kit matching the release architecture to build replacement DLLs.

## OpenSSL

Copyright The OpenSSL Project Authors. Apache License 2.0 (included).
The generated DEPENDENCIES.json records the actual deployed library versions,
hashes and build-tool provenance. No FIPS validation is claimed. CI builds
OpenSSL 3.5.9 for x64 and ARM64 from the SHA-256 pinned source archive in
`scripts/Prepare-OpenSSL.ps1`. Local builds require matching MSVC import libraries.
[Upstream release](https://github.com/openssl/openssl/releases/tag/openssl-3.5.9)

## Desktop icons

The filtered Material Design Icons catalogue uses `@mdi/svg` 7.4.47. Binary
releases include the Apache-2.0 and MIT notices, the package licence and
`provenance.json` in `licenses/mdi/`. See `BRAND-ASSETS.md` for other artwork.

## Corsair iCUE SDK 4.0.84

The x64 Windows helper uses the unmodified Corsair SDK DLL. The x64 release
includes Corsair's Overview and Reference document with its EULA under
`licenses/Corsair-SDK-Overview-and-EULA.pdf`. See `Corsair-SDK.txt` and
`REDISTRIBUTION.md` for provenance and redistribution questions.

## Microsoft Visual C++ runtime

The app and Qt use the Microsoft Visual C++ runtime. Release CRT DLLs from the
builder's Visual Studio redistributable directory are deployed app-local under
Microsoft's redistribution terms, including in portable and MSIX distributions.
The Windows helper statically links its runtime. No MinGW runtime is shipped.

## Microsoft Edge WebView2 SDK 1.0.4258.31

Copyright Microsoft Corporation. WHAT statically links the unmodified WebView2
loader and uses its headers to host the optional Home Assistant Web module.
CMake fetches the official NuGet archive with a pinned SHA-256. The package's
licence and notices are included as `WebView2-SDK-LICENSE.txt` and
`WebView2-SDK-NOTICE.txt`. The separately installed WebView2 Runtime is supplied
and updated by Microsoft, and is not included in WHAT's downloads.
Upstream package: https://www.nuget.org/packages/Microsoft.Web.WebView2/1.0.4258.31

HWiNFO is not bundled and is not licensed by this project. It is a separate
product of its respective authors. No HWiNFO SDK header is included.

## Windows companion

WindowsBridge uses Microsoft C++/WinRT headers (MIT; CppWinRT-MIT.txt) and the Microsoft Visual C++ runtime statically linked under Visual Studio redistribution terms. Copyright Microsoft Corporation. Windows system APIs are provided by Windows itself. The bridge source is LGPL-3.0-or-later and can be rebuilt with the documented Visual Studio/Windows SDK toolchain. Source for C++/WinRT: https://github.com/microsoft/cppwinrt

## yaml-cpp 0.9.0

YAML settings reader and writer, statically linked under the MIT licence. See
`yaml-cpp-MIT.txt`. CMake fetches the unmodified source archive with a pinned SHA-256:
https://github.com/jbeder/yaml-cpp/tree/yaml-cpp-0.9.0

## Eclipse Paho MQTT C 1.3.15

Statically linked asynchronous TLS MQTT client, used under the Eclipse Distribution License 1.0 option. The unmodified source is fetched by CMake from https://github.com/eclipse-paho/paho.mqtt.c/tree/v1.3.15 with its archive SHA-256 pinned. See `paho-edl-v10.txt`, `paho-epl-v20.txt` and `paho-LICENSE.txt`. Paho is separate from the GPL/commercial Qt MQTT module, which is not used.
