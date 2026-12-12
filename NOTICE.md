# Third-Party Notices

Antigravity CLI for Android is an independent, modified derivative of the open-source
[Termux application](https://github.com/termux/termux-app). It also contains or downloads
software from other projects. This file records those projects and their licenses.

This project is **not** affiliated with, endorsed by, or supported by Google LLC, the Termux
project, Canonical Ltd., or any of their affiliates.

## Termux

- Project: https://github.com/termux/termux-app
- License: GNU General Public License, version 3 only (GPLv3)
- Use here: the app, terminal emulator, terminal view, and `termux-shared` are derived from
  Termux. The application package and app-level behavior have been modified for Antigravity CLI.
- Upstream copyright and license notices are retained in the source files.

The root [`LICENSE`](LICENSE) contains the full GPLv3 text.

## Terminal Emulator for Android

- Project: https://github.com/jackpal/Android-Terminal-Emulator
- License: Apache License 2.0
- Use here: terminal emulation code used by the `terminal-emulator` and `terminal-view`
  modules.
- Full license text: [`LICENSES/Apache-2.0.txt`](LICENSES/Apache-2.0.txt)

## termux-shared

- Project: https://github.com/termux/termux-app/tree/master/termux-shared
- License: MIT, with specific exceptions:
  - `src/main/java/com/termux/shared/termux/*`: GPLv3 only, except files that state otherwise;
  - `src/main/java/com/termux/shared/file/filesystem/*`: GPLv2 only with the Classpath
    exception, based on code from `libcore/ojluni`;
  - `src/main/java/com/termux/shared/shell/StreamGobbler.java`: Apache 2.0, based on
    `libsuperuser`.
- See [`termux-shared/LICENSE.md`](termux-shared/LICENSE.md) for the authoritative module
  notice.

## proot-distro and PRoot

- proot-distro: https://github.com/termux/proot-distro — GPLv3
- PRoot: https://proot-me.github.io/ — GPLv2-or-later
- Use here: `proot-distro` is installed at runtime from the Termux package repositories. It
  downloads and runs an Ubuntu root filesystem under PRoot. These components are not bundled
  in this source repository; they are installed on the user's device during first-run setup.

## Ubuntu

- Project: https://ubuntu.com/
- Use here: the first-run setup downloads an Ubuntu root filesystem through `proot-distro`.
  Ubuntu is a trademark of Canonical Ltd. Canonical does not endorse this project.

## Google Antigravity CLI

- Product: https://antigravity.google/
- Use here: the first-run setup downloads and installs the official Antigravity CLI using
  Google's installer at `https://antigravity.google/cli/install.sh`. The CLI is not bundled in
  this repository. Google and Antigravity are trademarks of Google LLC. Google does not endorse
  this project.

## AndroidX, Material Components, Guava, Markwon

The app depends on open-source Android libraries through Gradle:

- AndroidX libraries — Apache License 2.0
- Material Components for Android — Apache License 2.0
- Guava — Apache License 2.0
- Markwon — Apache License 2.0

Their respective license texts and notices are available from their upstream projects and are
included in the dependency artifacts.

## Termux bootstrap archives

The build downloads Termux bootstrap archives from the Termux packages releases. They contain
GPLv3 and other third-party components. Their source and licenses are available from the Termux
project. The bootstrap files are not committed to this repository and are verified by SHA-256
before use.

## This project's license

The app-specific modifications and documentation in this repository are released under GPLv3.
See [`LICENSE`](LICENSE). Nothing in this notice limits rights granted by the applicable
third-party licenses.
