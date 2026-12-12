# Changelog

All notable changes to this project are documented here.

## [1.0.0] — 2026-12-12

### Added

- One-time automated Termux → Ubuntu PRoot → Antigravity CLI setup.
- Automatic `agy` launch inside Ubuntu on every app start after setup.
- Native Android storage-permission flow with the standard files/media dialog.
- `~/storage` shortcuts for shared Android storage.
- Left drawer with sessions, CLI version, one-tap updater, storage status, info, and settings.
- CLI update checker with SHA-512 verification and clean restart.
- Plain-text welcome line for new sessions: `Welcome to the Linux Terminal!`
- Native environment shims for running the renamed Termux-derived package without root.
- Third-party project information and runtime diagnostics screen.
- GPLv3 licensing, third-party notices, security policy, and build documentation.

### Changed

- Application identity is now `Antigravity CLI` with package `com.antigravity.cli`.
- Removed the upstream Termux welcome banner from new sessions.
- Removed the Donate entry from settings.
- Removed the post-1.0.1 browser bridge and manual `agy login` setup step.

### Security

- Release signing credentials are loaded from an ignored `keystore.properties` file.
- Keystores, build outputs, local SDK paths, and downloaded bootstrap archives are excluded
  from git.
- The app no longer declares the unused `MANAGE_EXTERNAL_STORAGE` permission.
