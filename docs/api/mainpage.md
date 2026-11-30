# HOPNET {#mainpage}

HOPNET (Wang, 2007 MSc thesis, University of Manitoba) as a standalone
hexagonal routing protocol: ant-colony routing combined with zone routing.
Ants hop between routing zones; routing is proactive inside a zone and
reactive between zones.

This is the class documentation of the two public parts of
[swarm-routing/HOPNET](https://github.com/swarm-routing/HOPNET):

- **`core/`** (namespace `hopnet::core`): the simulator-agnostic algorithm
  (IntraZone, InterZone, the ant and data wire formats, the configuration),
  built on swarm-core's primitives. It includes no simulator header.
- **`ns3/model` and `ns3/helper`** (the model in namespace `ns3::hopnet`,
  `HopnetHelper` in `ns3`): the ns-3 contrib module `hopnet`, which compiles `core/` on swarm-core's `SwarmRoutingBase`.

Where to go next:

- [Install guide](https://github.com/swarm-routing/HOPNET/blob/main/docs/install.md)
- [Fidelity sheet](https://github.com/swarm-routing/HOPNET/blob/main/docs/fidelity.md):
  thesis section to implementation, every reading and deviation.
- [Anchor verdict](https://github.com/swarm-routing/HOPNET/blob/main/docs/anchor-verdict.md):
  why HOPNET's numbers do not count in comparisons.
- [README](https://github.com/swarm-routing/HOPNET/blob/main/README.md) and
  [AGENTS.md](https://github.com/swarm-routing/HOPNET/blob/main/AGENTS.md).

Licences: `core/` is `MIT OR GPL-2.0-only`; the ns-3 module is `GPL-2.0-only`
([LICENSING.md](https://github.com/swarm-routing/HOPNET/blob/main/LICENSING.md)).
