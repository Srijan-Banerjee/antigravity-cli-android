# Contributing

Thanks for taking an interest in Antigravity CLI for Android.

This project is an independent, GPLv3 derivative of Termux. Please keep that in mind when
changing code:

- Do not remove upstream copyright or license notices.
- Keep the app buildable without proprietary files, private keys, or machine-specific paths.
- Do not commit `keystore.properties`, `*.jks`, `local.properties`, build outputs, or downloaded
  bootstrap ZIPs.
- Test on a real ARM64 device when the change affects terminal execution, PRoot, permissions, or
  setup.
- Keep user-facing text clear enough for non-technical users.

## Before opening a pull request

1. Build a debug APK:

   ```bash
   ./gradlew :app:assembleDebug
   ```

2. If you changed the release configuration, also verify:

   ```bash
   ./gradlew :app:assembleRelease
   ```

3. Check that git does not see secrets or generated files:

   ```bash
   git status --short
   git ls-files | grep -E '\.(jks|keystore)$|keystore\.properties|local\.properties|bootstrap-.*\.zip' || true
   ```

4. Describe what you changed, why, and what you tested. Include device/Android details for
   runtime changes.

## Code style

- Follow the existing Java/Termux style and package structure.
- Keep changes focused; avoid unrelated reformatting.
- Prefer small, readable methods over clever shell string manipulation.
- Use the existing `Logger` utilities instead of `System.out`/`printStackTrace`.
- For native changes, keep C11 compatibility and build with the project's warning flags.

## Commit messages

Use a short imperative subject, for example:

```text
Fix storage prompt on Android 13
Document the Ubuntu PRoot path
```

Add detail in the body when the change is not obvious.

## Security reports

Do not open a public issue for a vulnerability. See [`SECURITY.md`](SECURITY.md).

## License

By contributing, you agree that your contribution is licensed under GPLv3 and that you have the
right to submit it. Do not contribute code you cannot license under these terms.
