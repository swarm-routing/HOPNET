# Security Policy

`swarm-routing/HOPNET` is research code for network simulation. This document records its
security posture honestly; it promises nothing the code does not do. The
org-wide policy is [swarm-routing/.github SECURITY.md](https://github.com/swarm-routing/.github/blob/main/SECURITY.md).

## Trust boundary

<!-- Which input is untrusted, the only code that parses it, and what that
code guarantees. A protocol: its wire-format decoder (org invariant 3). A
tool: the parsers of files it reads. If nothing parses untrusted input, say
so in one line. -->
The two decoders of what another node sends: `core/hopnet-ant.cc` `decode` for
an ant and `core/hopnet-data.cc` `decodeData` for the header every unicast data
packet carries. The ns-3 adapter reaches them through `DecodeAntPacket` (each
payload on the control port, and each ant overheard) and `ReadDataHeader` (each
unicast data packet from a neighbour), both in `ns3/model/hopnet-header.cc`.
Broadcast and multicast data carry no HOPNET header. The decoders read with
`swarm-core`'s bounds-checked little-endian readers and refuse a wrong version
byte, an ant of unknown type, a Path or route longer than the configured cap
(100 nodes) and a short buffer; an ant with trailing bytes is refused too (org
invariant 3). What is refused is dropped and changes no routing state. Roundtrip
and seeded fuzz tests cover both, in `core/test/` and `ns3/test/`.

## Known, by-design limitations (out of scope)

- **HOPNET has no authentication** (Wang, 2007): ants and data headers are
  unauthenticated. A node in radio range can forge an ant, and so pheromone or
  an InterRT route, forge the route a data header carries, or drop the traffic
  it relays. The secure variants are planned work
  ([swarm-routing/.github#272](https://github.com/swarm-routing/.github/issues/272)),
  not a property of this release.
- A simulation protocol for ns-3, not a network stack for real radios.

<!-- org-sync:begin reporting -->
## Reporting a vulnerability

Report privately through GitHub's private vulnerability reporting: the
repository's **Security** tab, then **Report a vulnerability**. If that is
not available, open an issue that only asks for a private contact, and put
no vulnerability details in it. This is a research project maintained on a
best-effort basis: expect an acknowledgement within a few days, not an SLA.
<!-- org-sync:end reporting -->

## Verifying what it ships

Nothing is released yet, so there is nothing to verify.
