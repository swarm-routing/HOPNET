# Security Policy

`swarm-routing/HOPNET` is research code for network simulation. This document records its
security posture honestly; it promises nothing the code does not do. The
org-wide policy is [swarm-routing/.github SECURITY.md](https://github.com/swarm-routing/.github/blob/main/SECURITY.md).

## Trust boundary

<!-- Which input is untrusted, the only code that parses it, and what that
code guarantees. A protocol: its wire-format decoder (org invariant 3). A
tool: the parsers of files it reads. If nothing parses untrusted input, say
so in one line. -->
Nothing in this repository parses untrusted input yet.

## Known, by-design limitations (out of scope)

None recorded yet.

<!-- org-sync:begin reporting -->
## Reporting a vulnerability

Report privately through GitHub's private vulnerability reporting: the
repository's **Security** tab, then **Report a vulnerability**. If that is
not available, open an issue that only asks for a private contact, and put
no vulnerability details in it. This is a research project maintained on a
best-effort basis: expect an acknowledgement within a few days, not an SLA.
<!-- org-sync:end reporting -->

## Verifying what it ships

Every release from v0.1.0 on is built, signed and published by the org's release
workflow (`swarm-routing/.github` `reusable-release.yml`, called by
`.github/workflows/release.yml`). It carries `hopnet-X.Y.Z.tar.gz`, `SHA256SUMS`, a
CycloneDX SBOM (`hopnet-X.Y.Z.cdx.json`) and signed SLSA build provenance
(`hopnet-X.Y.Z.intoto.jsonl`, and the Sigstore bundle `hopnet-X.Y.Z.sigstore.json`
for offline checks). To check a download, with the
[GitHub CLI](https://cli.github.com/), set `VERSION` to the
[release](https://github.com/swarm-routing/HOPNET/releases) you downloaded and
run, in the folder that holds the archive and `SHA256SUMS`:

```bash
VERSION=0.3.0
grep -F " hopnet-${VERSION}.tar.gz" SHA256SUMS | sha256sum -c -
gh attestation verify "hopnet-${VERSION}.tar.gz" --repo swarm-routing/HOPNET \
  --signer-workflow swarm-routing/.github/.github/workflows/reusable-release.yml
```

The checksum step checks the archive's own line, so it fails when the archive is
missing or renamed.

The signer is the org's reusable workflow, not this repository, hence
`--signer-workflow`.
