# PicoTorrent

> [!WARNING]
> This is an unofficial fork of [PicoTorrent](https://github.com/picotorrent/picotorrent), currently a work in progress and not ready for public use. There are no releases yet.

A tiny, hackable BitTorrent client written in modern C++. Based on Rasterbar-libtorrent to provide high performance and low memory usage.

<p align="center">
    <img src="res/screenshot1.png?raw=true" width="614" />
</p>


## Quick facts

- Full support for BitTorrent 2.0 ([BEP-52](http://bittorrent.org/beps/bep_0052.html)), v1, v2 and v1+v2 hybrid torrents.
- Supports DHT, PeX, LSD, UPnP.
- (Azureus-style) peer ID: `-PI-`. Example: `-PI0151-` (major: 0, minor: 15, patch: 1).
- User agent: `PicoTorrent/x.y.z`.
- Native look-and-feel across Windows versions.
- Easy to use with high performance.

*The portable version of PicoTorrent requires manual installation of [the latest supported Microsoft Visual C++ v14 Redistributable](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist) (x64).*


## Building PicoTorrent

To build PicoTorrent, you need the following tools installed,

- [Visual Studio Build Tools](https://visualstudio.microsoft.com/downloads/) (or regular Visual Studio) with the C++ workload, including vcpkg. A standalone [vcpkg](https://vcpkg.io) works too if `VCPKG_ROOT` points to it.
- [CMake (>= v3.21)](https://cmake.org/download/).
- [Ninja](https://ninja-build.org/).

All libraries are fetched and built by vcpkg during the first configure, which takes a while. Run the following from an x64 Native Tools Command Prompt (or any shell where `vcvars64.bat` has been called),

```
git submodule update --init --depth 1 vendor/antlr4
cmake --preset x64-release
cmake --build --preset x64-release
```

The result is placed in `build/x64-release`. Started from there, PicoTorrent runs in portable mode and keeps its data next to the executable.


## Translations

Translations live in [lang](lang) as one JSON file per language. To fix or add a translation, edit the file for your language and send a pull request.


## License

Copyright (c) Viktor Elofsson and contributors. PicoTorrent is provided as-is under the MIT license. For more information see [LICENSE](LICENSE).
