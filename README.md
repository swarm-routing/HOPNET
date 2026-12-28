# HOPNET

<!-- org-sync:begin badges -->
| Group | Badges |
| --- | --- |
| Build | [![CI](https://github.com/swarm-routing/HOPNET/actions/workflows/ns3.yml/badge.svg)](https://github.com/swarm-routing/HOPNET/actions/workflows/ns3.yml) [![Built on: ns3-dev](https://img.shields.io/badge/built%20on-ns3--dev%20image-blue?logo=docker)](https://github.com/orgs/swarm-routing/packages/container/package/ns3-dev) |
| Quality | [![Quality Gate Status](https://sonarcloud.io/api/project_badges/measure?project=swarm-routing_HOPNET&metric=alert_status)](https://sonarcloud.io/summary/new_code?id=swarm-routing_HOPNET) [![Bugs](https://sonarcloud.io/api/project_badges/measure?project=swarm-routing_HOPNET&metric=bugs)](https://sonarcloud.io/summary/new_code?id=swarm-routing_HOPNET) [![Security Rating](https://sonarcloud.io/api/project_badges/measure?project=swarm-routing_HOPNET&metric=security_rating)](https://sonarcloud.io/summary/new_code?id=swarm-routing_HOPNET) [![Maintainability Rating](https://sonarcloud.io/api/project_badges/measure?project=swarm-routing_HOPNET&metric=sqale_rating)](https://sonarcloud.io/summary/new_code?id=swarm-routing_HOPNET) [![codecov](https://codecov.io/gh/swarm-routing/HOPNET/branch/main/graph/badge.svg)](https://codecov.io/gh/swarm-routing/HOPNET/tree/main) [![CodeRabbit Pull Request Reviews](https://img.shields.io/coderabbit/prs/github/swarm-routing/HOPNET?utm_source=oss&utm_medium=github&utm_campaign=swarm-routing%2FHOPNET&labelColor=171717&color=FF570A&link=https%3A%2F%2Fcoderabbit.ai&label=CodeRabbit+Reviews)](https://coderabbit.ai) |
| Release | [![Release](https://img.shields.io/github/v/release/swarm-routing/HOPNET?sort=semver&cacheSeconds=1800)](https://github.com/swarm-routing/HOPNET/releases) [![DOI](https://zenodo.org/badge/DOI/10.5281/zenodo.24125265.svg)](https://doi.org/10.5281/zenodo.24125265) [![Cite](https://img.shields.io/badge/cite-CITATION.cff-blue)](CITATION.cff) [![Licence: GPL-2.0-only, core/ MIT OR GPL-2.0-only](https://img.shields.io/badge/licence-GPL--2.0--only%2C%20core%2F%20MIT%20OR%20GPL--2.0--only-blue)](LICENSING.md) |
| Trust | [![OpenSSF Scorecard](https://api.securityscorecards.dev/projects/github.com/swarm-routing/HOPNET/badge)](https://scorecard.dev/viewer/?uri=github.com/swarm-routing/HOPNET) [![OpenSSF Best Practices](https://www.bestpractices.dev/projects/16815/badge)](https://www.bestpractices.dev/projects/16815) |
| Stack | [![C++23](https://img.shields.io/badge/C%2B%2B-23-blue?logo=cplusplus)](AGENTS.md) [![Runs on ns-3](https://img.shields.io/badge/runs%20on-ns--3-informational)](https://www.nsnam.org) |
| Community & docs | [![Colony Arena: HOPNET](https://img.shields.io/badge/Colony%20Arena-project%20page-orange)](https://swarm-routing.github.io/projects/HOPNET/) [![Open RCAPA](https://img.shields.io/github/issues/swarm-routing/HOPNET/rcapa?label=open%20RCAPA&color=blue)](https://github.com/swarm-routing/HOPNET/blob/main/docs/rcapa/README.md) [![Conventional Commits](https://img.shields.io/badge/Conventional%20Commits-1.0.0-yellow)](https://www.conventionalcommits.org) |
<!-- org-sync:end badges -->

HOPNET is a routing protocol for mobile ad hoc networks that combines ant-colony
routing with zone routing, from [Wang, 2007](https://hdl.handle.net/1993/20935) and its journal version
([Wang et al., 2009](https://doi.org/10.1016/j.adhoc.2008.06.001)). Each node keeps
fresh routes to the nodes a few hops away, its zone, and looks for the others only
when it has data for them. This repository implements it from the thesis, as a
simulator-free `core/` and the ns-3 module `hopnet` on
[swarm-adapter-ns3](https://github.com/swarm-routing/swarm-adapter-ns3). It is for
researchers who study or extend zone-based swarm routing.

## Status

Released: v0.3.0 (2026-11-29). `core/` and the ns-3 module implement the whole of
the thesis's chapter 4: routing inside and between zones, and local repair.

**Do not use HOPNET's numbers in comparisons.** The thesis's main result, HOPNET
delivering more than AntHocNet at every network size, is not reproduced: three
pilot rounds missed the threshold set beforehand
([docs/anchor-verdict.md](docs/anchor-verdict.md)). The thesis also leaves several
rules open; each choice made here is in [docs/fidelity.md](docs/fidelity.md). The
plan: [docs/roadmap.md](docs/roadmap.md).

## Quick start

With Docker, Git and Make on Linux x64:

```bash
git clone https://github.com/swarm-routing/HOPNET.git
cd HOPNET
make swarm-adapter   # clones swarm-adapter-ns3 beside it, at the tag CI builds on
docker run --rm -v "$PWD:/src/hopnet:ro" -v "$PWD/../swarm-adapter-ns3:/src/swarm-adapter-ns3:ro" \
    ghcr.io/swarm-routing/ns3-dev:latest-debug \
    ns3-build-contrib --run "hopnet-example --seed=1" swarm-core=/src/swarm-adapter-ns3 hopnet=/src/hopnet/ns3
```

This builds the module and simulates a small mobile network. It ends with one
`##FLOW##` line per flow (packets sent and received) and a `##TOTAL##` line with the
delivery ratio and the ants sent. The same seed gives the same output.

To change the code, open the repository as a dev container (GitHub Codespaces,
VS Code): it builds the module and runs its tests
([how](docs/development.md#docker-and-dev-containers)).

## How it works

```mermaid
sequenceDiagram
    participant S as Source S
    participant P as Peripheral node P (edge of S's zone)
    participant D as Destination D (in P's zone)
    Note over S,D: Inside each zone: internal ants every period
    S->>P: external forward ant, along S's zone routes
    Note over P: finds D in its own zone table
    P->>D: external forward ant
    D-->>P: backward ant, along the recorded path
    P-->>S: backward ant: S stores the route S, P, D
    S->>P: data
    P->>D: data
```

**Inside a zone** routing is proactive. Every node floods an ant over its zone at a
fixed period; the ants leave pheromone, more on faster paths, and the next hop is
drawn at random, strongly favouring the neighbour with the most. **Between zones** it is reactive. A source sends ants to
the nodes at the edge of its zone, which look the destination up in their own zones
or pass the ants on to the edges of theirs.

**When a link breaks** under a packet, the node that noticed holds the packet and
looks for a way round. It tells the source the new route, or that there is none.

In full: [docs/architecture.md](docs/architecture.md).

## Configuration

- `ZoneRadius` (default 2 hops, thesis pp. 36–37): the size of a zone; larger zones
  find more destinations at once and cost more ants.
- `InternalAntPeriod` (default 2 s, repo choice): how often each node refreshes its
  zone.
- `Evaporation` (default 0.2, repo choice: the low end of the thesis's 20–25 %,
  p. 33): when an ant adds pheromone for one next hop, the share that the other next
  hops toward the same node lose (with `SkipRedundantBackward` on, default off, a
  direct link to that node loses none).
- `RouteLifetime` (default 3 s, repo choice): how long an unused route between zones
  is kept.

Each is an ns-3 attribute, set on the command line. The Quick start's run with a
larger zone:

```bash
docker run --rm -v "$PWD:/src/hopnet:ro" -v "$PWD/../swarm-adapter-ns3:/src/swarm-adapter-ns3:ro" \
    ghcr.io/swarm-routing/ns3-dev:latest-debug \
    ns3-build-contrib --run "hopnet-example --seed=1 --ns3::hopnet::RoutingProtocol::ZoneRadius=3" \
    swarm-core=/src/swarm-adapter-ns3 hopnet=/src/hopnet/ns3
```

Every parameter, its default and where it comes from:
[docs/configuration.md](docs/configuration.md).

## Documentation

| Page | What it answers |
|---|---|
| [docs/README.md](docs/README.md) | The map of every page. |
| [docs/architecture.md](docs/architecture.md) | The layers and ports, each class with its file. |
| [docs/configuration.md](docs/configuration.md) | Every parameter: default, unit, source. |
| [docs/fidelity.md](docs/fidelity.md) | What matches the paper, and every deviation. |
| [docs/install.md](docs/install.md) | Installing it: the vcpkg port `hopnet-core` and the ns-3 module. |
| [Class documentation](https://swarm-routing.github.io/HOPNET/api/) | Every public class, port and function. |
| [Project page](https://swarm-routing.github.io/projects/HOPNET/) | The project on the org's site. |

<!-- org-sync:begin citing -->
## Releases & citing

Versions follow [SemVer](https://semver.org) ([CHANGELOG.md](CHANGELOG.md)). Each release is listed under [Releases](https://github.com/swarm-routing/HOPNET/releases), built by the org's release workflow and archived on [Zenodo](https://zenodo.org) with its own DOI.

To cite this repository, use the “Cite this repository” button (from [CITATION.cff](CITATION.cff)):

| DOI | resolves to |
|---|---|
| [`10.5281/zenodo.24125265`](https://doi.org/10.5281/zenodo.24125265) | **concept DOI**: always the latest release. This is the badge above, and the right citation when you mean this project. |

Each release also has its own **version DOI**, listed on [its Zenodo record](https://doi.org/10.5281/zenodo.24125265): cite that one when you reproduce a number measured at that release.

Please also cite the work it builds on:

- D. H. Joppi, *ns3-swarm-core*, 2026, [doi:10.5281/zenodo.24138628](https://doi.org/10.5281/zenodo.24138628). The shared primitives core/ builds on (pinned by release: swarm-core.lock).
- J. Wang, *HOPNET: a Hybrid ant colony OPtimization routing algorithm for mobile ad hoc NETwork*, University of Manitoba, 2008, <https://hdl.handle.net/1993/20935> (no DOI: none registered). The primary source this repository implements; docs/fidelity.md maps it to the code and marks the repository choices. Its title page is dated December 2007; the issued date in the University of Manitoba's MSpace record is 2008, the year given here.

What this implementation reproduces from its sources, and every deliberate deviation, is in [docs/fidelity.md](docs/fidelity.md).

Using it in your work? Contributions are welcome, and citing the DOI helps just as much.
<!-- org-sync:end citing -->

<!-- org-sync:begin develop -->
## Develop

New here? [docs/development.md](docs/development.md) is the developer guide:
the tools to install, how to get the code and its dependencies, how to
build, test, run and lint it, the Docker images, what CI checks and how to
read a red run. How changes are proposed, reviewed and released is the org's
[CONTRIBUTING.md](https://github.com/swarm-routing/.github/blob/main/CONTRIBUTING.md).
Where this repository sits among the org's layers and hosts:
[the org's architecture](https://github.com/swarm-routing/.github/blob/main/docs/architecture.md).
Whether a regression here gets an RCAPA (root cause analysis with corrective
and preventive actions), and how: [docs/rcapa/README.md](docs/rcapa/README.md).
<!-- org-sync:end develop -->

## Epics

<!-- epics:begin -->
<!-- Generated by swarm-routing/.github tools/epics/epics.py from the issues labelled `epic`; edit the issues, then re-run it. -->

What is planned and in progress here: the issues labelled [`epic`](https://github.com/swarm-routing/HOPNET/issues?q=label%3Aepic). An epic's open sub-issues carry a `priority:*` and a `model:*` label, so a contributor or an AI agent can pick one up ([how issues work](https://github.com/swarm-routing/.github/blob/main/CONTRIBUTING.md#issues)). The whole org's plan: the [roadmap](https://github.com/swarm-routing/.github/blob/main/ROADMAP.md#epics).

| Epic | Status | Sub-issues closed |
|------|--------|-------------------|
| [#3](https://github.com/swarm-routing/HOPNET/issues/3) HOPNET as a standalone hexagonal protocol (scheduled after Termite) | In progress | 2 / 3 |
| [#149](https://github.com/swarm-routing/HOPNET/issues/149) developer experience: a newcomer can build, test and contribute from the docs alone | In progress | 2 / 2 |

<!-- epics:end -->

## Licence

See [LICENSING.md](LICENSING.md).
