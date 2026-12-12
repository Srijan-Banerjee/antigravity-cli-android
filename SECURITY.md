# Security Policy

## Reporting a vulnerability

Please **do not** open a public issue for a vulnerability that could put users at risk.

Report it privately through GitHub's **Security → Report a vulnerability** feature on this
repository. Include:

- the affected app version (`versionCode` and `versionName`);
- Android version and device/ABI;
- the Antigravity CLI version shown in the drawer;
- clear reproduction steps;
- relevant log excerpts with personal data removed.

You should receive an acknowledgement within a reasonable time. Please allow time for a fix and
a coordinated release before publishing details.

## Scope

This policy covers the Antigravity CLI for Android app and its source in this repository.

It does **not** cover:

- Google Antigravity CLI, Google accounts, or Google services — report those to Google;
- Ubuntu packages, Termux packages, `proot-distro`, or PRoot — report those upstream;
- vulnerabilities in third-party APKs or modified builds obtained from other sources.

## Security model

This app runs a full Linux environment and an AI agent with the permissions you grant. It can
read and write files in shared storage, execute downloaded code, and make network requests.
Treat prompts and agent actions with the same caution you would use on a desktop development
machine.

Release APKs are signed with the project's release certificate. Verify the certificate and the
published SHA-256 checksum before installing a release from anywhere other than this
repository's Releases page.

The private signing key is not stored in this repository. Build outputs, `keystore.properties`,
and keystores are excluded by `.gitignore`.
