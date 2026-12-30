# Install and update

Download a release from [Kadrio Releases](https://github.com/azenkwed/kadrio/releases) or choose a successful [Desktop workflow run](https://github.com/azenkwed/kadrio/actions/workflows/desktop.yml).

## Choose a package

There are Basic and Pro builds for each supported desktop OS.

| OS | Basic | Pro | Archive |
| --- | --- | --- | --- |
| Windows x64 | `Kadrio.exe` | `Kadrio Pro.exe` | ZIP |
| macOS Apple silicon | `Kadrio.app` | `Kadrio Pro.app` | tar.gz |
| Linux x64 | `bin/Kadrio` | `bin/Kadrio Pro` | tar.gz |

Archive names include the operating system, version tag and edition, such as `kadrio-Windows-v0.1.15-pro.zip`.

## Install

1. Download the package for your OS and edition.
2. Extract the complete archive. For a GitHub Actions artifact, extract the outer artifact ZIP first, then extract the package inside it.
3. Keep the application, libraries, plugins and other package files together.
4. Launch the application listed above.

Linux builds target Ubuntu 24.04 and use host graphics, audio and system libraries. macOS preview builds are ad hoc signed and not notarized.

## Verify checksums

The [download page](https://azenkwed.github.io/kadrio/#downloads) publishes `SHA256SUMS` for the six release packages. Compare a downloaded package's SHA-256 digest with its entry before extracting it.

## Find a newer version

On `main`, a push containing a `feat:` or `feat(scope):` commit advances the minor version and resets the patch. Other pushes increment the patch. The project version in `CMakeLists.txt` sets the minimum release version. A manual rebuild on the same commit reuses its existing version. Manually pushed `v*` tags also trigger a release build. Check the release page for the latest version and its notes.
