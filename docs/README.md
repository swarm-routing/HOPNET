# Documentation map

Where to find things in `docs/`. One directory up: [`README.md`](../README.md)
(what this is and a quick start), [`CONTEXT.md`](../CONTEXT.md) (orientation
and the glossary), [`AGENTS.md`](../AGENTS.md) (build, verify, the rules).

## Understand

| Page | What it answers |
|---|---|
| [architecture.md](architecture.md) | The layers and ports, and which class in which file does what. |
| [configuration.md](configuration.md) | Every parameter: its default, unit and source. |
| [fidelity.md](fidelity.md) | What matches the paper, and every deviation. |
| [roadmap.md](roadmap.md) | The release ladder and each release's exit criteria. |
| [references.bib](references.bib) | The works this repository relies on. |
| [adr/](adr/README.md) | The decisions, one file each. |

## Build and extend

| Page | What it answers |
|---|---|
| [install.md](install.md) | Installing it, per platform and simulator release. |
| [development.md](development.md) | Building, testing, running and linting it; the CI map. |
| [Class documentation](https://swarm-routing.github.io/HOPNET/api/) | Every public class, port and function. |
| [rcapa/](rcapa/README.md) | Regressions: root cause, corrective and preventive actions. |

## Measure and reproduce

| Page | What it answers |
|---|---|
| [anchor-verdict.md](anchor-verdict.md) | Why HOPNET's numbers do not count in comparisons: the pilots against AntHocNet and what the thesis leaves open. |
| [`results/cells/`](../results/cells/) | The raw cells and verdicts of each recorded campaign, one directory each. |
| [`tools/bench/campaigns/`](../tools/bench/campaigns/) | The campaign plans: arms, seeds, pins and the rule fixed before the run. |
