# Releasing and signing

Releases are built, signed and uploaded **on the maintainer's machine**. CI
only checks pull requests; it never builds release packages and is never
given the keystore, its password or a BBID token.

## 1. One-time: a keystore

```bash
scripts/make-keystore.sh "Your Name"
```

This asks for a new password and writes `~/.rim/author.p12`. Back the file
up with its password: updates to an installed app must be signed with the
same keystore.

## 2. Release

1. Merge the version bump (`versionNumber` in `app/bar-descriptor.xml` and a
   `CHANGELOG.md` entry).
2. Publish a GitHub release with a tag such as `v1.0.1` on `main`.
3. On your machine, from an up-to-date `main`:

```bash
git pull
scripts/release-local.sh v1.0.1 ~/.rim/author.p12
```

`release-local.sh` asks for the keystore password, checks out the tag (with
its submodules) and checks its version, cross-compiles the engine, builds
both packages, signs and verifies the release package, returns to the branch
you were on, and uploads to the release:

- `VaachakLeisure-<version>.bar`: signed (AUTHOR).
- `VaachakLeisure-<version>-devmode.bar`: unsigned `-devMode` build.
- `SHA256SUMS.txt`.

Local copies stay in `dist/<tag>/`. The upload needs `gh` signed in with
write access to the repository (`gh auth refresh -h github.com -s repo`). Add `~/.rim/bbidtoken.csk` as a third
argument to also request the RDK signature (see below).

To sign a single local build instead:

```bash
VAACHAK_DEVMODE=0 scripts/build-app-in-docker.sh
read -rs "BB10_STOREPASS?Keystore password: "; export BB10_STOREPASS
scripts/sign-bar.sh build/bar/VaachakLeisure.bar ~/.rim/author.p12
unset BB10_STOREPASS
```

(`read -rs "VAR?prompt"` is zsh; in bash use `read -rs -p "prompt" VAR`.)

## Which signatures a device needs

| Package | Signatures | Installs on |
| --- | --- | --- |
| `-devmode.bar` | none | rooted devices; devices with a valid debug token |
| `.bar` signed with keystore only | AUTHOR | rooted devices |
| `.bar` signed with keystore + BBID token | RDK + AUTHOR | stock devices, if the signing server answers |

The RDK signature comes from BlackBerry's signing server through the BBID
token. Those servers were shut down, so a stock device refuses a package that
only has an AUTHOR signature (`failure 881 required signatures missing`).
`blackberry-signer -verify -verbose` output lists what was applied.

## Verify a download

```bash
sha256sum -c SHA256SUMS.txt --ignore-missing
```
