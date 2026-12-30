# Security policy

Please **do not open a public issue** for a vulnerability. Report it through
[GitHub security advisories](https://github.com/vitaenterprise/crunchvita/security/advisories/new): what is affected, how to reproduce it and the impact.

**In scope:** the app, how it stores the session, the kernel bridge (`kernel/`), the released VPKs and the CI workflows.
**Out of scope:** Crunchyroll, Widevine, HENkaku, Ensō, kubridge and VitaShell. Requests to extract keys, download video or bypass licenses are not security reports.

Your session is in `ux0:data/crunchvita/sesion.json`. **Never share that file.** If you did, change your password and close the session from your
Crunchyroll account.

Install CrunchVita only from [Releases](https://github.com/vitaenterprise/crunchvita/releases), a store that links to them, or your own build. Every release
lists the SHA-256 of its VPK: compare it with `sha256sum crunchvita-*.vpk`.
