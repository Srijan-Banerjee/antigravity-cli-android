<p align="center">
  <img src="art/ic_launcher2.png" width="128" height="128" alt="Antigravity CLI for Android icon">
</p>

<h1 align="center">Antigravity CLI for Android</h1>

<p align="center">
  <strong>Run Google Antigravity's <code>agy</code> command-line assistant on an Android phone — no PC, no root, no manual Linux setup.</strong>
</p>

<p align="center">
  <a href="https://github.com/Srijan-Banerjee/antigravity-cli-android/releases/latest">
    <img alt="Download the latest APK" src="https://img.shields.io/badge/Download-APK-2ea44f?style=for-the-badge">
  </a>
</p>

<p align="center">
  <img alt="Version 1.0.0" src="https://img.shields.io/badge/version-1.0.0-blue">
  <img alt="Android 7.0+" src="https://img.shields.io/badge/Android-7.0%2B-3ddc84">
  <img alt="GPLv3" src="https://img.shields.io/badge/license-GPLv3-blue">
  <img alt="No root required" src="https://img.shields.io/badge/root-not%20required-orange">
</p>

> **This is an independent, third-party project.** It is **not** an official Google product and is **not** affiliated with, endorsed by, or supported by Google LLC, the Termux project, or Canonical/Ubuntu. Google, Antigravity, Android, Termux, and Ubuntu are trademarks of their respective owners.

---

## Contents

- [The short version](#the-short-version)
- [Who this is for](#who-this-is-for)
- [Download and install](#download-and-install)
- [Your first launch](#your-first-launch)
- [Using the app](#using-the-app)
- [What is a CLI?](#what-is-a-cli)
- [How the CLI works in this app](#how-the-cli-works-in-this-app)
- [Files, downloads, and the AI](#files-downloads-and-the-ai)
- [How it works under the hood](#how-it-works-under-the-hood)
- [How it is built](#how-it-is-built)
- [Build it yourself](#build-it-yourself)
- [Project layout](#project-layout)
- [Permissions, privacy, and security](#permissions-privacy-and-security)
- [Troubleshooting](#troubleshooting)
- [FAQ](#faq)
- [Credits and licenses](#credits-and-licenses)

---

## The short version

Antigravity CLI is Google's command-line interface for its Antigravity agentic development environment. The command is called **`agy`**. On a computer, you normally open a terminal, install the CLI with a shell script, and run `agy`.

This project puts that whole workflow inside one Android app:

1. You install the APK.
2. You allow notifications and file access.
3. The app installs a small Linux environment and the Antigravity CLI for you.
4. When setup finishes, the Antigravity CLI opens automatically — every time you launch the app after that.

The app is a modified, specialized build of the open-source **Termux** terminal. It adds:

- a one-time automated setup flow;
- a preconfigured Ubuntu Linux container through `proot-distro`;
- an automatic `agy` launcher;
- a version checker and one-tap CLI updater;
- a native Android storage-permission flow;
- a simple welcome line instead of the upstream Termux banner;
- a drawer with sessions, storage status, update controls, info, and settings;
- a plain-text welcome message and the name "Antigravity CLI".

**No root. No custom ROM. No computer required after installation.**

---

## Who this is for

This app is designed for two kinds of people:

### If you are not technical

You do not need to understand Linux, terminals, `apt`, `proot`, or shell commands. Install the app, wait for the one-time setup, and type what you want the AI to do in plain English. The app handles the hard parts.

You can also open **New session** to get a normal Linux terminal. That is optional. You never have to use it to use the AI.

### If you are technical

The project is a full Android application with a Termux base, an Ubuntu PRoot guest, an automated setup state machine, a native proot wrapper/shim, a CLI update client, and Android storage integration. The source is GPLv3 and documented below.

---

## Download and install

### Requirements

| Requirement | Details |
|---|---|
| Android | Android 7.0 or newer is recommended. The APK declares Android 5.0 (API 21), but the bundled Termux bootstrap is the Android 7+ variant. |
| CPU | ARM64 (`arm64-v8a`) phone/tablet, or x86_64 emulator/device. 32-bit ARM is not supported. |
| Storage | At least 2 GB free is recommended. Ubuntu and the CLI need several hundred MB; working files need more. |
| Network | Required for the first setup. Wi-Fi is strongly recommended. |
| Root | **Not required.** |
| Google account | The CLI may ask you to sign in with Google. That sign-in happens through Google's official CLI, not through this app. |

The APK is built for `arm64-v8a` and `x86_64`. Most modern Android phones are ARM64.

### Install the APK

1. Open the [Releases](https://github.com/Srijan-Banerjee/antigravity-cli-android/releases/latest) page.
2. Download `Antigravity-CLI-v1.0.0-release.apk`.
3. Open the downloaded file.
4. If Android says "For your security, your phone is not allowed to install unknown apps from this source," tap **Settings**, enable **Allow from this source**, then go back.
5. Tap **Install**.
6. Open **Antigravity CLI**.

There is no Play Store listing. This is a sideloaded open-source APK.

> **Signature warning:** Android will refuse to install this APK over a build signed with a different key. If you previously installed a test build, uninstall it first. Uninstalling deletes the app's Linux environment and files, so back up anything important.

### Updating the app later

Download a newer APK from Releases and install it over the existing app. As long as it is signed with the same key, your Linux environment and files are kept.

---

## Your first launch

The first launch is a one-time setup. It can take **10–30 minutes** depending on your connection and device. Keep the app open and keep the screen awake.

### Step 1 — Notification permission (Android 13+)

Android may ask whether the app can send notifications. The terminal uses a foreground-service notification so Android does not kill long-running work. Allowing it is recommended.

### Step 2 — Storage permission

Android then shows the normal **Files and media** / storage permission dialog. This is the standard Android dialog, not the "All files access" settings page.

Grant it if you want the AI and the terminal to use files in shared storage such as `Download`, `Documents`, `Pictures`, and `DCIM`. The app creates the usual `~/storage` shortcuts after access is granted.

You can change this later from the left drawer's **Storage permission** card, or from Android Settings.

### Step 3 — Automatic setup

The app opens a terminal and runs the setup steps one at a time:

```text
pkg update && pkg upgrade -y
pkg install proot-distro -y
proot-distro install ubuntu
proot-distro login ubuntu
apt update && apt install curl -y
curl -fsSL https://antigravity.google/cli/install.sh | bash
export PATH="$HOME/.local/bin:$PATH"
echo 'export PATH="$HOME/.local/bin:$PATH"' >> ~/.bashrc
agy --version
agy
```

Do not close the app or edit the terminal while this is running. Each step waits for the previous one to finish. The app watches the terminal for prompts and a small invisible marker so it knows when it is safe to continue.

### Step 4 — Sign in

When `agy` starts, it may print a URL, show a device code, or open a Google sign-in page. Follow the on-screen instructions. The app does not see, store, or handle your Google password.

### Step 5 — You are ready

From now on, opening the app starts `agy` inside Ubuntu automatically.

If `agy` exits, the terminal stays open in the Ubuntu shell. Run this to start it again:

```bash
agy
```

---

## Using the app

### The main screen

The main screen is the terminal. When the app is fully set up, it starts the Antigravity CLI inside Ubuntu. A **New session** tab opens with the plain-text line:

```text
Welcome to the Linux Terminal!
```

Type your request in natural language and press Enter. That is the normal way to use the AI. You do not need to learn Linux commands just to talk to `agy`.

### The left drawer

Swipe from the left edge of the screen, or tap the menu button, to open the drawer.

| Drawer item | What it does |
|---|---|
| **Sessions** | Switch between the Antigravity CLI session and any extra terminal sessions. |
| **New session** | Opens a fresh, normal Termux shell. This is a Linux terminal, not the Antigravity CLI. |
| **Antigravity CLI version card** | Shows the installed `agy` version and checks for updates. |
| **Update** | Downloads and installs a newer `agy` release after verifying its SHA-512 checksum, then restarts the app. |
| **Storage permission** | Shows whether shared storage is available and opens the native Android permission dialog if it is not. |
| **Info** | Project details, package name, versions, paths, diagnostics, and a copy button for support. |
| **Settings** | Terminal appearance, keyboard, extra keys, and other Termux preferences. |
| **Keyboard** | Shows or hides the soft keyboard. Long-press for the extra-keys toolbar. |

### New session versus the main `agy` page

These are two different environments:

| | Main `agy` page | New session |
|---|---|---|
| What runs | Ubuntu PRoot + Antigravity CLI | Normal Termux shell |
| Home directory | `/root` (inside Ubuntu) | `/data/data/com.antigravity.cli/files/home` |
| Shared storage | `/sdcard` | `/sdcard` |
| Typical use | Talk to the AI | Install tools, inspect files, troubleshoot |

A new session is useful for downloading something, running a Linux utility, or checking the environment. It is not required for normal AI use.

### Basic terminal controls

| Action | How |
|---|---|
| Run a typed command or prompt | Enter |
| Stop the current process | Ctrl+C from the extra-keys toolbar |
| Paste | Long-press the terminal, then choose Paste (or use the clipboard button if available) |
| Copy | Long-press and select text, then Copy |
| Scroll | Drag up/down on the terminal |
| Show the keyboard | Tap the keyboard button or the terminal |
| Start `agy` again after exiting | Type `agy` and press Enter |
| Open a normal shell | **New session** in the drawer |

### Updating Antigravity CLI

Open the drawer. The version card checks the project's update manifest in the background. If a newer version is available, tap **Update**. The app:

1. downloads the release archive;
2. verifies its SHA-512 hash when the manifest provides one;
3. extracts the `antigravity` binary from the `.tar.gz`;
4. replaces the installed `agy` binary;
5. restarts the app so the new version starts cleanly.

You can still update manually inside Ubuntu:

```bash
curl -fsSL https://antigravity.google/cli/install.sh | bash
```

### Updating Ubuntu packages

Inside the main Ubuntu shell:

```bash
apt update && apt upgrade -y
```

Inside a new Termux session:

```bash
pkg update && pkg upgrade -y
```

---

## What is a CLI?

**CLI** stands for **command-line interface**. It is a way of using a program by typing instructions as text instead of tapping buttons, menus, or icons.

A normal phone app is a **GUI** — a graphical user interface. You tap a button labeled "Send" and the app does something. A CLI has no buttons for its features. You type a command and press Enter. The program prints text back.

### A simple example

On a computer, you might type:

```text
mkdir holiday-photos
```

`mkdir` means "make directory." The text after it is the name of the new folder. The program creates it and returns to the prompt.

The **prompt** is the line that waits for your input. It often ends with `$`, `#`, or `>`. For example:

```text
srijan@laptop:~$
```

That means: user `srijan`, computer `laptop`, current folder `~` (your home folder), and the shell is ready.

### Why use a CLI?

- **Precision:** A command can describe exactly what you want.
- **Automation:** Commands can be saved in scripts and repeated.
- **Composability:** Small tools can be combined to do large jobs.
- **Remote work:** A terminal is often the only interface on a server.
- **AI agents:** Agentic coding tools work naturally in a terminal, where they can read files, run tests, and use developer tools.

### What is a shell?

The **shell** is the program that reads your commands and asks the operating system to run them. On this app, the Termux shell is `bash`, and inside Ubuntu it is also `bash`.

A **terminal** is the window that displays the shell. The terminal itself does not decide what a command means; it passes text to the shell and displays the result. This app includes a full terminal emulator, so it can display colors, cursor movement, interactive programs, and full-screen terminal apps.

### What is a command?

A command is usually a program name plus optional arguments:

```text
agy --version
```

- `agy` is the program.
- `--version` is an option that asks it to print its version.

Some commands are built into the shell, such as `cd` (change directory). Others are separate programs, such as `curl` (download), `apt` (install packages), or `agy` (the Antigravity CLI).

### What is a package manager?

Linux distributions install software through **package managers**. Ubuntu uses `apt`; Termux uses `pkg`, which wraps `apt`. A package is a bundle of files plus instructions for installing them. The package manager downloads the bundle, checks dependencies, and puts the files in the right places.

That is what happens during first setup: Termux installs `proot-distro`, then `proot-distro` downloads and installs an Ubuntu root filesystem, then Ubuntu's `apt` installs `curl`, and the Antigravity installer puts `agy` in `~/.local/bin`.

### What is a terminal emulator?

A terminal emulator is an app that behaves like a physical terminal. It understands control sequences for colors, cursor movement, and screen clearing. Termux is both a terminal emulator and a Linux environment for Android. This project keeps the terminal emulator and replaces the app-level experience around it.

---

## How the CLI works in this app

This is the part that makes the project different from simply installing Termux and typing commands by hand.

### The big picture

```text
┌─────────────────────────────────────────────────────────────┐
│                     Android phone                           │
│                                                             │
│  ┌───────────────────────────────────────────────────────┐  │
│  │ Antigravity CLI app (com.antigravity.cli)             │  │
│  │                                                       │  │
│  │  Terminal emulator + UI + setup automation            │  │
│  │  ┌─────────────────────────────────────────────────┐  │  │
│  │  │ Termux environment (app-private storage)        │  │  │
│  │  │  bash, pkg/apt, curl, proot-distro             │  │  │
│  │  │  ┌───────────────────────────────────────────┐  │  │  │
│  │  │  │ Ubuntu PRoot guest                        │  │  │  │
│  │  │  │  apt, curl, /root/.local/bin/agy          │  │  │  │
│  │  │  │  Antigravity CLI                           │  │  │  │
│  │  │  └───────────────────────────────────────────┘  │  │  │
│  │  └─────────────────────────────────────────────────┘  │  │
│  └───────────────────────────────────────────────────────┘  │
│                                                             │
│  Shared storage: /sdcard, /storage/emulated/0               │
└─────────────────────────────────────────────────────────────┘
```

### 1. Termux is the foundation

Termux provides:

- a terminal emulator and terminal view;
- a Linux-style prefix at `/data/data/com.antigravity.cli/files/usr`;
- `bash`, `apt`, `pkg`, and common Unix tools;
- an Android service that keeps terminal sessions alive;
- a bootstrap archive containing the base system.

The app uses the Termux `apt-android-7` bootstrap variant and the `arm64-v8a` / `x86_64` ABIs.

### 2. Ubuntu runs without root

Android does not let ordinary apps create real Linux containers. **PRoot** solves this with `ptrace`: it intercepts filesystem-related system calls and rewrites paths, creating the illusion of a root filesystem without root privileges.

`proot-distro` is the Termux package that downloads, installs, and launches distributions such as Ubuntu. The app installs Ubuntu into:

```text
/data/data/com.antigravity.cli/files/usr/var/lib/proot-distro/containers/ubuntu/rootfs
```

(or the older `installed-rootfs/ubuntu` layout, which the app also checks).

Ubuntu is not emulated. Its binaries run natively on the phone's CPU. PRoot only translates paths and some system-call behavior, so performance is close to native for most command-line work.

### 3. The first-run setup is automatic

On first launch, `AntigravityCommandsRunner` takes the commands from `app/src/main/res/raw/commands.txt` and sends them one at a time to a terminal session. It does not blindly paste all commands at once.

It watches for:

- the initial bash prompt;
- output changes and prompt patterns;
- a private OSC escape sequence (`agy_ready;...`) emitted by a custom `PROMPT_COMMAND`;
- the transition from Termux into `proot-distro login ubuntu`;
- the Ubuntu shell prompt;
- the `agy` process starting.

When a command finishes, the runner sends the next one. This avoids the classic problem where a pasted block races ahead while `apt` is still asking a question or while the PRoot login has not finished.

The setup commands are deliberately small and readable. You can see them in [`app/src/main/res/raw/commands.txt`](app/src/main/res/raw/commands.txt).

### 4. The main session launches `agy` directly

Once `agy` is installed, `TermuxTerminalSessionActivityClient.addAntigravitySession()` starts:

```bash
proot-distro login ubuntu -- /bin/bash -l -c '
  export PATH="$HOME/.local/bin:$PATH"
  cd "$HOME"
  agy
  STATUS=$?
  echo ""
  echo "[Antigravity CLI exited (status $STATUS). Starting Ubuntu shell - run '\''agy'\'' to relaunch.]"
  exec /bin/bash -l
'
```

In plain English:

1. Enter Ubuntu.
2. Make sure `~/.local/bin` is on the path.
3. Go to `/root`.
4. Start `agy`.
5. If `agy` exits, print a short message and leave an interactive Ubuntu shell open.

The app does not need to reinstall anything on later launches. It checks that the root filesystem and `agy` binary exist, repairs a few known incomplete states, and starts the CLI.

### 5. The proot wrapper and shim

A subtle Android problem: the Termux `proot` binary expects libraries under `/data/data/com.termux`, but this app's package is `com.antigravity.cli`. The app therefore creates a small wrapper script at runtime that sets:

- `LD_LIBRARY_PATH` to the app's Termux `lib` directory;
- `LD_PRELOAD` to `libantigravity-proot.so`;
- `PROOT_LOADER` and `PROOT_LOADER_32` paths;
- a private `PROOT_TMP_DIR`.

`proot` passes its environment into the guest. If the bionic Android library path remained set inside Ubuntu, every glibc guest binary would break. The small native shim `libantigravity-proot.so` runs early in the process and removes the Android-only variables before `proot` starts the guest. This is why the wrapper works without patching upstream proot.

There is also `libantigravity-exec.so`, a larger compatibility library that remaps the old `com.termux` paths to this app's package and helps executed processes find the right runtime. It is part of the app's native build, not a separate service.

### 6. The update checker

The drawer checks a JSON manifest:

```text
https://antigravity-cli-auto-updater-974169037036.us-central1.run.app/manifests/<platform>.json
```

The manifest supplies a version, download URL, and optional SHA-512. The updater downloads the archive, verifies the hash, extracts the `antigravity` binary from the `.tar.gz` using a small built-in tar reader, replaces the installed binary, and restarts the app.

If the manifest is unavailable, the installed CLI still works. The update check is a convenience, not a dependency.

### 7. The welcome line

Termux normally prints a large welcome banner from `/data/data/.../files/usr/etc/motd`. This project writes a private override to:

```text
~/.termux/motd.sh
```

containing only:

```text
Welcome to the Linux Terminal!
```

The upstream login script uses `~/.termux/motd.sh` when it exists, so every new login shell shows the plain line instead of the Termux banner.

### 8. The Android UI layer

On top of Termux, the app adds:

- a custom left drawer with storage and CLI status;
- a first-launch permission sequence;
- a "New session" button;
- an Info screen with diagnostics;
- a themed Antigravity look;
- a CLI version/update card;
- a custom application icon and name;
- a setup callback that marks first-time setup complete only after `agy` is detected.

The Android package is `com.antigravity.cli`. Internally, many Java packages still use the `com.termux` namespace because the project is derived from Termux. That is expected and does not mean the app is the official Termux app.

---

## Files, downloads, and the AI

The main AI session and a new terminal session share some storage but not all of it. This is the most common source of confusion.

### Shared storage

Both environments can see Android's shared storage:

```text
/sdcard
/storage/emulated/0
```

Common folders:

```text
/sdcard/Download
/sdcard/Documents
/sdcard/Pictures
/sdcard/DCIM
/sdcard/Movies
/sdcard/Music
```

Inside a Termux shell, the app also creates shortcuts:

```text
~/storage/shared      -> /sdcard
~/storage/downloads   -> /sdcard/Download
~/storage/documents   -> /sdcard/Documents
~/storage/pictures    -> /sdcard/Pictures
~/storage/dcim        -> /sdcard/DCIM
```

Inside Ubuntu, `~` is `/root`, so `~/storage/...` does **not** point to those Termux shortcuts. Use `/sdcard/...` directly in the `agy` session.

### If you download something in a new session

If you run `curl` or `wget` without changing directory, the file usually lands in the Termux home:

```text
/data/data/com.antigravity.cli/files/home/yourfile
```

The AI can read it if you give it the full path:

```text
/data/data/com.antigravity.cli/files/home/yourfile
```

But the AI starts in `/root`, so a bare filename will not find it.

The simplest approach is to download into shared storage:

```bash
cd /sdcard/Download
curl -LO https://example.com/file.zip
```

Then tell the AI:

```text
Please inspect /sdcard/Download/file.zip
```

### If the AI creates something

Files created by `agy` under `/root` live inside the Ubuntu container:

```text
/data/data/com.antigravity.cli/files/usr/var/lib/proot-distro/containers/ubuntu/rootfs/root/
```

They are real files on the phone, but they are inside the app's private storage. To make them easy to open from Android's Files app, copy them to `/sdcard`:

```bash
cp /root/result.txt /sdcard/Download/result.txt
```

You can also ask the AI to write directly to `/sdcard/Download/...`.

### Can the AI use an app's private files?

Only if the Linux environment can read them. Android sandboxing still applies. Shared storage is the reliable bridge. Files inside another app's private data directory are not accessible.

---

## How it works under the hood

### Runtime stack

| Layer | Role |
|---|---|
| Android | Process lifecycle, permissions, notifications, shared storage, APK signing. |
| `TermuxActivity` | Main UI, drawer, permission flow, session switching. |
| `TermuxService` | Foreground service that owns terminal sessions. |
| Terminal emulator | Parses ANSI/VT escape sequences and renders the terminal. |
| Termux prefix | Private Linux filesystem at `/data/data/com.antigravity.cli/files/usr`. |
| `proot-distro` | Installs and launches the Ubuntu root filesystem. |
| PRoot | Path-rewriting compatibility layer; no root, no kernel namespaces. |
| Ubuntu | glibc userland with `apt`, `curl`, and the Antigravity CLI. |
| `agy` | Google's Antigravity command-line client. |

### Key source files

| File | Responsibility |
|---|---|
| `app/src/main/java/com/termux/app/TermuxActivity.java` | Main activity, drawer, permissions, first-launch flow, setup trigger. |
| `app/src/main/java/com/termux/app/TermuxService.java` | Terminal session service and lifecycle. |
| `app/src/main/java/com/termux/app/TermuxInstaller.java` | Bootstrap extraction, home directory setup, storage symlinks. |
| `app/src/main/java/com/termux/app/AntigravityCliManager.java` | CLI detection, setup markers, proot wrapper, MOTD, version checks, updater, restart. |
| `app/src/main/java/com/termux/app/AntigravityCommandsRunner.java` | Sequential setup state machine and prompt detection. |
| `app/src/main/java/com/termux/app/terminal/TermuxTerminalSessionActivityClient.java` | Creates `agy` sessions and normal Termux sessions. |
| `app/src/main/java/com/termux/app/activities/InfoActivity.java` | About screen and diagnostics. |
| `app/src/main/java/com/termux/app/activities/AntigravityRestartActivity.java` | Clean restart after an update. |
| `app/src/main/cpp/antigravity-proot.c` | Native environment scrubber for proot. |
| `app/src/main/cpp/antigravity-exec.c` | Path/exec compatibility layer for the modified package. |
| `app/src/main/cpp/Android.mk` | NDK build definitions. |
| `app/src/main/res/raw/commands.txt` | The visible first-run setup script. |
| `app/src/main/res/layout/activity_termux.xml` | Main screen and drawer layout. |

### Setup state machine

`AntigravityCommandsRunner` has these states:

```text
IDLE
  -> WAITING_INITIAL_PROMPT
  -> RUNNING_IN_TERMUX
  -> ENTERING_CONTAINER
  -> RUNNING_IN_CONTAINER
  -> COMPLETED
```

It also has a `FAILED` state. The runner polls the terminal buffer, detects prompt changes, and waits for output to settle before sending the next command. The invisible OSC marker gives it the exit status of the previous command without relying on fragile text parsing alone.

### Setup completion marker

The app writes a marker file after setup succeeds:

```text
/data/data/com.antigravity.cli/files/usr/var/lib/antigravity/.setup_done
```

and a version marker:

```text
/data/data/com.antigravity.cli/files/usr/var/lib/antigravity/agy_version
```

On later launches, the app checks these markers plus the actual `agy` binary. A simple `repairSetupStateIfNeeded()` path handles cases where the app was killed mid-setup or an old container layout is present.

### Android storage model

The app targets SDK 28 and sets `requestLegacyExternalStorage="true"`. It requests only `READ_EXTERNAL_STORAGE` and `WRITE_EXTERNAL_STORAGE` through the normal runtime dialog. With legacy storage still active for this target level, granting those permissions provides access to shared storage without sending the user to the "All files access" settings page.

After access is granted, the app creates the same `~/storage` links that `termux-setup-storage` creates.

### Why `targetSdk 28`?

Termux's terminal and Linux environment rely on behaviors that newer Android versions restrict, including:

- executing binaries from app-private storage;
- the legacy shared-storage model;
- the Termux service and package assumptions;
- shared UID behavior inherited from the upstream app.

Raising `targetSdk` without redesigning those pieces would break the app. This is a deliberate compatibility choice, not an oversight. It also means the app is distributed as a sideloaded APK rather than through Google Play.

### Native code

The NDK builds three libraries:

| Library | Purpose |
|---|---|
| `libtermux-bootstrap` | Embeds and exposes the bootstrap ZIP to the installer. |
| `libantigravity-exec` | Compatibility/remapping layer for the renamed package. |
| `libantigravity-proot` | Clears Android-only environment variables before entering the guest. |

Only ARM64 and x86_64 are built. The bootstrap ZIPs are validated against SHA-256 checksums at build time.

### First-launch permission order

1. On Android 13+, create the notification channel and request `POST_NOTIFICATIONS`.
2. Wait for the notification dialog to be answered or dismissed.
3. On the next resume/focus event, request `READ_EXTERNAL_STORAGE` + `WRITE_EXTERNAL_STORAGE`.
4. If storage is granted, create `~/storage` symlinks.
5. Continue into bootstrap extraction and setup.

The flags that record whether each prompt was shown are versioned (`_v2`) so users who saw an older build's prompt can see the corrected flow once.

---

## How it is built

### Technology

| Item | Value |
|---|---|
| Language | Java 8 source compatibility, C11 native code |
| Build system | Gradle 9.2.1 + Android Gradle Plugin 8.13.2 |
| Compile SDK | 36 |
| Min SDK | 21 |
| Target SDK | 28 |
| NDK | 30.0.16248370 |
| ABIs | `arm64-v8a`, `x86_64` |
| Package | `com.antigravity.cli` |
| App version | 1.0.0 (`versionCode 10009`) |
| Signing | Optional external `keystore.properties` (never committed) |

### Modules

| Module | Description |
|---|---|
| `app` | The Android application, UI, setup automation, updater, and native code. |
| `terminal-emulator` | Terminal emulation engine. |
| `terminal-view` | Android view that renders the terminal. |
| `termux-shared` | Shared Termux utilities, constants, preferences, and shell support. |

### Build pipeline

1. Gradle validates the app version name as semantic versioning.
2. `verifyBootstraps` downloads the Termux bootstrap archives for ARM64 and x86_64 from the Termux packages releases, or reuses local copies if their SHA-256 matches.
3. The NDK compiles the native libraries.
4. Java sources are compiled and minified with R8 for release builds.
5. The bootstrap archives are packaged as native assets.
6. The APK is signed with the release key if `keystore.properties` is present.

The bootstrap archives are not committed to this repository. They are large upstream binaries and are downloaded automatically. The checksums are pinned in [`app/build.gradle`](app/build.gradle).

### Reproducibility notes

- Upstream bootstrap versions and SHA-256 hashes are pinned.
- The release build disables resource shrinking for reproducibility.
- APK signing keys are not included. A build made without `keystore.properties` is unsigned for release; a debug build uses Android's normal debug key.
- Build outputs, Gradle caches, SDK paths, and signing files are ignored by git.

---

## Build it yourself

### Prerequisites

- Linux or macOS (WSL2 works on Windows).
- JDK 17 or newer. JDK 21 is recommended.
- Android SDK with:
  - platform 36;
  - build-tools 36.x;
  - NDK `30.0.16248370`;
  - platform-tools.
- About 10 GB free disk space for SDK, Gradle, bootstrap downloads, and build outputs.
- Internet access for Gradle dependencies and Termux bootstrap archives.

Set `ANDROID_HOME` or `ANDROID_SDK_ROOT`, or create a local `local.properties`:

```properties
sdk.dir=/path/to/Android/Sdk
```

`local.properties` is ignored and must not be committed.

### Build a debug APK

```bash
git clone https://github.com/Srijan-Banerjee/antigravity-cli-android.git
cd antigravity-cli-android
./gradlew :app:assembleDebug
```

Output:

```text
app/build/outputs/apk/debug/Antigravity-CLI-v1.0.0-debug.apk
```

The debug APK is signed with the standard Android debug key and is suitable for testing, not for distribution.

### Build a release APK

1. Create your own release keystore:

```bash
keytool -genkeypair \
  -v \
  -keystore my-release.jks \
  -alias antigravity \
  -keyalg RSA \
  -keysize 4096 \
  -validity 10000
```

2. Copy the example properties file:

```bash
cp keystore.properties.example keystore.properties
```

3. Edit `keystore.properties`:

```properties
storeFile=/absolute/path/to/my-release.jks
storePassword=your-store-password
keyAlias=antigravity
keyPassword=your-key-password
```

4. Build:

```bash
./gradlew :app:assembleRelease
```

Output:

```text
app/build/outputs/apk/release/Antigravity-CLI-v1.0.0-release.apk
```

Never commit `keystore.properties`, `*.jks`, or `*.keystore`. They are already in `.gitignore`.

### Install on a connected device

```bash
adb install -r app/build/outputs/apk/release/Antigravity-CLI-v1.0.0-release.apk
```

### Clean build

```bash
./gradlew clean
rm -rf app/src/main/cpp/bootstrap-*.zip
./gradlew :app:assembleDebug
```

Deleting the bootstrap ZIPs forces a fresh, checksum-verified download.

### Where the bootstrap comes from

The URLs and checksums are defined in [`app/build.gradle`](app/build.gradle):

```text
https://github.com/termux/termux-packages/releases/download/bootstrap-<version>/bootstrap-<arch>.zip
```

The build refuses to use a file whose SHA-256 does not match. This protects against corrupted downloads and tampered mirrors.

### Common build problems

| Problem | Fix |
|---|---|
| `SDK location not found` | Set `ANDROID_HOME` or create `local.properties` with `sdk.dir`. |
| `NDK not configured` | Install NDK `30.0.16248370` with SDK Manager. |
| Wrong Java version | Use JDK 17+; set `JAVA_HOME` if Gradle picks an old JDK. |
| Bootstrap checksum failure | Delete `app/src/main/cpp/bootstrap-*.zip` and rebuild with a stable connection. |
| Release APK is unsigned | Create `keystore.properties` from the example. |
| `AAPT2 daemon startup failed` on an ARM64 Linux host | Add `-Pandroid.aapt2FromMavenOverride="$ANDROID_HOME/build-tools/36.0.0/aapt2"` to the Gradle command. |
| `Permission denied` on `gradlew` | Run `chmod +x gradlew`. |

---

## Project layout

```text
.
├── app/
│   ├── build.gradle                  # app config, signing, bootstrap download
│   ├── proguard-rules.pro
│   └── src/main/
│       ├── AndroidManifest.xml
│       ├── cpp/                      # NDK: bootstrap, exec shim, proot shim
│       ├── java/com/termux/app/      # app-specific code and activities
│       ├── res/                      # layouts, strings, icons, commands.txt
│       └── ...
├── terminal-emulator/                # terminal engine
├── terminal-view/                    # terminal rendering view
├── termux-shared/                    # shared Termux library
│   └── LICENSE.md                    # license exceptions for termux-shared
├── art/                              # icons, banner, source art
├── docs/                             # documentation assets
├── gradle/wrapper/                   # Gradle wrapper
├── gradle.properties                 # shared build properties
├── build.gradle                      # root build configuration
├── settings.gradle
├── keystore.properties.example       # safe template; real file is ignored
├── LICENSE                           # GPLv3
├── NOTICE.md                         # third-party attribution
├── SECURITY.md
└── README.md
```

Generated folders such as `app/build/`, `.gradle/`, and downloaded bootstrap ZIPs are intentionally absent from git.

---

## Permissions, privacy, and security

### Android permissions used

| Permission | Why |
|---|---|
| `INTERNET`, `ACCESS_NETWORK_STATE` | Download packages, Ubuntu, and `agy`; check the update manifest; run agent requests. |
| `READ_EXTERNAL_STORAGE`, `WRITE_EXTERNAL_STORAGE` | Read and write shared storage such as `Download` and `Documents`. |
| `POST_NOTIFICATIONS` | Foreground-service notification and setup status on Android 13+. |
| `FOREGROUND_SERVICE` | Keep terminal sessions and long package installs alive. |
| `WAKE_LOCK` | Prevent the CPU from sleeping during long setup/download work when requested. |
| `REQUEST_IGNORE_BATTERY_OPTIMIZATIONS` | Optional battery-optimization exemption for reliable long sessions. |
| `RECEIVE_BOOT_COMPLETED` | Restore terminal behavior after reboot, inherited from Termux. |
| `VIBRATE` | Terminal bell/vibration feedback. |
| `SYSTEM_ALERT_WINDOW`, `READ_LOGS`, `DUMP`, `WRITE_SECURE_SETTINGS`, `PACKAGE_USAGE_STATS`, `REQUEST_INSTALL_PACKAGES` | Inherited Termux/API capabilities; not required for normal AI use. Android may not grant sensitive ones to sideloaded apps. |

The app does **not** request the "All files access" settings page. It asks for the normal storage permission using Android's runtime dialog.

### What leaves your device

The app itself has **no analytics, advertising, or telemetry**.

Network connections happen when:

- Termux package mirrors are contacted for `pkg`/`apt` downloads;
- Ubuntu's package mirrors are contacted for `apt`;
- `antigravity.google` is contacted to install/update the official CLI;
- Google services are contacted by `agy` during sign-in and AI requests;
- the update manifest endpoint is contacted to check for CLI updates;
- you or the AI explicitly access a network resource.

Your prompts, code, files, and Google account data are handled by Google's Antigravity CLI and Google's services under Google's terms and privacy policy. This project does not proxy or store them.

### Local data

Your Linux environment lives inside the app's private storage:

```text
/data/data/com.antigravity.cli/
```

Uninstalling the app deletes that environment, including the Ubuntu root filesystem, installed packages, and files under `/root`. Shared storage (`/sdcard/Download`, etc.) is not deleted by uninstalling.

### APK signing

Release APKs are signed with the project's release certificate. The certificate is public information; the private key is not in this repository.

Current release certificate SHA-256:

```text
62:25:4A:DC:26:C3:89:75:B4:0E:CA:4D:EA:58:88:9B:3C:7A:AF:68:A7:DC:10:AC:3E:15:04:28:3D:66:6B:10
```

Verify a downloaded APK with:

```bash
apksigner verify --print-certs Antigravity-CLI-v1.0.0-release.apk
sha256sum Antigravity-CLI-v1.0.0-release.apk
```

The `v1.0.0` release APK (`versionCode 10009`) has this SHA-256:

```text
6ef02eb2c5133342f1563920785eb545218d35ee839c00182a350dd9616648c6
```

The hash of each future release asset is published with its GitHub Release.

> **Do not install modified APKs from strangers.** This app runs a full Linux environment and an AI agent with access to the files you give it. Treat it like any other powerful developer tool.

### Reporting a vulnerability

Please read [`SECURITY.md`](SECURITY.md). Do not publish exploitable details in a public issue before a fix is available.

---

## Troubleshooting

### Setup is stuck

1. Make sure the phone has a working internet connection.
2. Keep the app in the foreground and the screen on.
3. Wait a few minutes; `apt` can appear frozen while it downloads.
4. If it is truly stuck, close the app and reopen it. The app detects an unfinished container and cleans it up before retrying.
5. If the container is corrupted, open a **New session**, then run:

```bash
proot-distro remove ubuntu
proot-distro install ubuntu
```

Then reopen the app and let the setup run again. This deletes the Ubuntu environment, including files under `/root`.

### `agy: command not found`

Inside the Ubuntu shell:

```bash
export PATH="$HOME/.local/bin:$PATH"
agy --version
```

If it is still missing, reinstall:

```bash
curl -fsSL https://antigravity.google/cli/install.sh | bash
```

### Storage permission was denied

Open the left drawer → **Storage permission** → grant it in the Android dialog.

If Android has permanently denied it, open:

```text
Settings → Apps → Antigravity CLI → Permissions → Files and media → Allow
```

Then return to the app and tap the storage card again. The app creates the `~/storage` shortcuts once access is available.

### Downloads are not visible to the AI

Put them in shared storage:

```bash
cd /sdcard/Download
```

Then refer to the full path:

```text
/sdcard/Download/yourfile
```

Do not assume the AI's current folder is the Termux home. It starts in `/root`.

### The app closes during setup

Android may kill background work if the app is not kept in the foreground or if battery optimization is aggressive. Reopen the app. If setup was interrupted, it resumes or repairs the incomplete state.

For long installs, disable battery optimization for Antigravity CLI in Android Settings.

### Notification permission is denied

The app can still run, but Android is more likely to stop long tasks. Enable notifications in:

```text
Settings → Apps → Antigravity CLI → Notifications
```

### "App not installed" or signature mismatch

You are probably installing over a build signed with a different key. Uninstall the old app first. This deletes the Linux environment. If you need to keep files, copy them to `/sdcard` before uninstalling.

### The CLI update fails

- Check your connection.
- Open the drawer and try again.
- Update manually:

```bash
curl -fsSL https://antigravity.google/cli/install.sh | bash
```

- If the update service is down, the installed CLI still works.

### The screen is too small or the keyboard covers the terminal

Use the keyboard toggle in the drawer, rotate to landscape, or adjust terminal font size in **Settings → Terminal**.

### I want a completely fresh start

Copy anything you need to `/sdcard`, then:

```text
Settings → Apps → Antigravity CLI → Storage → Clear storage
```

Reopen the app and complete setup again. This removes the Termux environment, Ubuntu, and the CLI.

---

## FAQ

### Is this an official Google app?

No. It is an independent third-party project. Google does not provide an official Antigravity Android app. This project makes the official CLI usable on Android by packaging it inside an open-source terminal environment.

### Does it require root?

No. PRoot provides a userspace root filesystem without root access. The Android device does not need to be rooted or modified.

### Does it work on Android 5 or 6?

The APK declares Android 5.0 as its minimum, but the bundled Termux bootstrap targets Android 7+. Use Android 7.0 or newer. Newer is better.

### Does it work on a 32-bit phone?

No. Only `arm64-v8a` and `x86_64` are built. Most phones from the last several years are ARM64.

### Can I use it on a tablet?

Yes, if the tablet is ARM64 or x86_64 and runs Android 7+.

### Does it need a Google account?

The Antigravity CLI may require Google sign-in. That is handled by the official CLI and Google's services. The app itself does not ask for your Google password.

### Is the app free?

This project's source is free software under GPLv3. Google Antigravity CLI and Google services have their own terms, availability, and usage limits.

### Can I use it offline?

The terminal and already-installed tools work offline. `agy` needs network access for AI requests, and setup/updates need network access.

### Why does the app need storage access?

So you and the AI can work with real files in `Download`, `Documents`, `Pictures`, and similar folders instead of being trapped inside the app's private sandbox.

### Why does it target an old Android SDK?

Termux's execution model and legacy storage behavior depend on it. Raising the target without major redesign would break the Linux environment. The trade-off is documented above.

### Can I open multiple terminals?

Yes. Use **New session**. The main session stays on `agy`; additional sessions are normal Termux shells.

### Can I run `agy` and normal Linux commands at the same time?

Yes. `agy` can run commands inside Ubuntu, and you can open another session for a separate shell. Be careful not to run conflicting package operations at the same time.

### Where are my files?

- Shared storage: `/sdcard` (visible to Android and both Linux environments).
- Termux home: `/data/data/com.antigravity.cli/files/home`.
- Ubuntu root home: `/root` inside the Ubuntu container.
- Ubuntu root filesystem: under `/data/data/com.antigravity.cli/files/usr/var/lib/proot-distro/...`.

### Can I back up the Linux environment?

The reliable backup is your own files. Copy important work to `/sdcard` or another device. The Ubuntu root filesystem is large and contains generated package state; backing it up as a whole is possible but not recommended for most users.

### Does uninstalling delete my files?

It deletes the app's private Linux environment. It does not delete `/sdcard` shared storage. Copy anything from `/root` to `/sdcard` first if you need it later.

### Is this affiliated with Termux?

No. It is a modified Termux derivative and complies with Termux's GPLv3 license. The Termux project does not support this app. Do not report this app's bugs to Termux.

### Can I contribute?

Yes. See the source, open an issue with device details and logs, or submit a pull request. Keep changes consistent with the existing Termux-derived structure and GPLv3 requirements.

### Why is the package called `com.termux` internally?

The Java namespace and many library classes are inherited from the upstream Termux source. The installed Android package is `com.antigravity.cli`; the internal namespace is an implementation detail, not an official affiliation.

### Why does the welcome text say "Welcome to the Linux Terminal!"?

It is a deliberate plain-text replacement for the upstream Termux banner, so a new session starts with a clean, simple line. It is not an official Ubuntu or Google message.

---

## Credits and licenses

### Upstream projects

This project would not exist without:

- [Termux](https://github.com/termux/termux-app) — the Android terminal emulator and Linux environment. Termux is licensed under GPLv3.
- [Terminal Emulator for Android](https://github.com/jackpal/Android-Terminal-Emulator) — terminal emulation code, Apache 2.0.
- [proot-distro](https://github.com/termux/proot-distro) — installs and manages Linux distributions inside Termux, GPLv3.
- [PRoot](https://proot-me.github.io/) — userspace path translation.
- [Ubuntu](https://ubuntu.com/) — the Linux userland used inside PRoot. Ubuntu is a trademark of Canonical Ltd.
- [Google Antigravity](https://antigravity.google/) — the Antigravity platform and `agy` CLI. Google and Antigravity are trademarks of Google LLC.

### This project

Antigravity CLI for Android is an independent derivative of Termux. The app-specific code, automation, UI changes, native shims, and documentation are released under **GNU GPLv3**.

Copyright (C) 2026 Srijan Banerjee and contributors.

See [`LICENSE`](LICENSE) for the full GPLv3 text and [`NOTICE.md`](NOTICE.md) for third-party notices. The `termux-shared` module has additional license exceptions documented in [`termux-shared/LICENSE.md`](termux-shared/LICENSE.md).

### No warranty

This software is provided **as is**, without warranty of any kind. It runs a Linux environment and an AI agent on your personal device. You are responsible for the commands you run, the files you expose, and the data you send to third-party services. See the GPLv3 for the full disclaimer.

### Non-affiliation

Antigravity CLI for Android is **not** produced by, endorsed by, sponsored by, or affiliated with Google LLC, the Termux project, Canonical Ltd., or any of their subsidiaries or affiliates. All trademarks are the property of their respective owners. Use of third-party names is for identification and attribution only.

---

<p align="center">
  <sub>Built for people who want Antigravity on their phone — and for people who want to understand exactly how it works.</sub>
</p>
