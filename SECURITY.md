# Security policy

Vaachak Leisure for BlackBerry 10 is a local, offline e-reader. It reads books
from shared storage, keeps its layout cache and reading progress in the app's
private data folder, and makes no network requests in this version. Follow the
[Vaachak Mobile security policy](https://github.com/vaachak-platform/vaachak-mobile/blob/main/SECURITY.md)
where it applies.

## Untrusted input

EPUB, TXT and image files are untrusted. The reading engine (vendored from
vaachak-sticky) parses them with bounded buffers; CI builds it with
AddressSanitizer and UndefinedBehaviorSanitizer and renders every chapter of
the sticky test books, and CodeQL scans it weekly and on every pull request.
Report a book that crashes the app as a security issue if it does so through
memory corruption.

The engine log at `shared/documents/vaachak-leisure-log.txt` contains book
paths and titles. Redact them before sharing a log publicly.

## Signing

Release packages are signed only on the maintainer's machine; see
[docs/RELEASE_SIGNING.md](docs/RELEASE_SIGNING.md). No signing material is ever
supplied to CI. Check downloads against the release's `SHA256SUMS.txt`.

BB10 is no longer supported by BlackBerry and receives no OS security updates.
Installing a `-devMode` package or rooting a device lowers its protections;
do so only on a device you dedicate to that use.

## Report a vulnerability privately

Use the repository's [security advisories page](https://github.com/vaachak-platform/vaachak-bbos10/security/advisories)
if private vulnerability reporting is enabled. Otherwise contact a maintainer
privately through a verified channel. Do not open a public issue with exploit
details, sample malicious books or secrets. No response-time SLA is promised.
