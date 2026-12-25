# Kadrio third-party components

Both editions use the Qt desktop libraries and plugins, FFmpeg playback libraries and libass. Kadrio Pro also runs a bundled FFmpeg program. SHA256SUMS identifies the packaged files.

- [Qt](https://www.qt.io/development/open-source-lgpl-obligations) provides the desktop interface and multimedia output. See the [Qt source archives](https://download.qt.io/archive/qt/) and [LGPL version 3](https://www.gnu.org/licenses/lgpl-3.0.html).
- [FFmpeg](https://ffmpeg.org/legal.html) provides media decoding and conversion. Its license depends on the enabled components. See [FFmpeg source](https://ffmpeg.org/download.html) and the [Windows build recipes](https://github.com/FFmpeg-Builds/FFmpeg-Builds).
- [libass](https://github.com/libass/libass/blob/master/COPYING) renders styled subtitles under the ISC license.

These libraries remain subject to their own terms. Users may replace LGPL libraries with compatible modified versions and reverse engineer the application to debug those modifications. Upstream links identify the projects. They do not establish that the exact corresponding sources and all license files have been supplied.
