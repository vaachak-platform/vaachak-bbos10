# Releasing and signing

Like the other Vaachak repositories, production signing happens **only on the
maintainer's machine**. CI builds the packages; it is never given the keystore,
its password or a BBID token.

## 1. Publish a release

Create a GitHub release with a tag such as `v0.3.0` (`vMAJOR.MINOR.PATCH`).
The **Release** workflow then:

- cross-compiles the engine with the GCC 9 toolchain image (cached in GHCR as
  `ghcr.io/vaachak-platform/bb10-gcc9:<hash of toolchain/>`),
- sets `versionNumber` from the tag and `buildId` from the run number,
- attaches `VaachakLeisure-<version>-unsigned.bar` (the release package),
  `VaachakLeisure-<version>-devmode.bar` (for rooted devices) and
  `SHA256SUMS.txt`.

The first run builds the toolchain image (30-60 minutes); later runs reuse it
until `toolchain/` changes.

## 2. Sign on your machine

No keystore yet? Create one once (it asks for a new password):

```bash
scripts/make-keystore.sh "Your Name"
```

This writes `~/.rim/author.p12`. Back it up with its password: updates to an
installed app must be signed with the same keystore.

```bash
scripts/sign-release.sh v0.3.0 ~/.rim/author.p12
# or, to request the RDK signature as well:
scripts/sign-release.sh v0.3.0 ~/.rim/author.p12 ~/.rim/bbidtoken.csk
```

The script downloads the unsigned package, checks it against `SHA256SUMS.txt`,
asks for the keystore password, signs and verifies it in the NDK image, then
attaches `VaachakLeisure-<version>.bar` and an updated `SHA256SUMS.txt`.

To sign a local build instead of a release:

```bash
VAACHAK_DEVMODE=0 scripts/build-app-in-docker.sh
BB10_STOREPASS=... scripts/sign-bar.sh build/bar/VaachakLeisure.bar ~/.rim/author.p12
```

## Which signatures a device needs

| Package | Signatures | Installs on |
| --- | --- | --- |
| `-devmode.bar` | none | rooted devices; devices with a valid debug token |
| `.bar` signed with keystore only | AUTHOR | rooted devices |
| `.bar` signed with keystore + BBID token | RDK + AUTHOR | stock devices, if the signing server answers |

The RDK signature comes from BlackBerry's signing server through the BBID
token. Those servers were shut down, so a stock device may refuse a package
that only has an AUTHOR signature (`failure 881 required signatures missing`).
`blackberry-signer -verify -verbose` output from step 2 lists what was applied.

## Verify a download

```bash
sha256sum -c SHA256SUMS.txt --ignore-missing
```
