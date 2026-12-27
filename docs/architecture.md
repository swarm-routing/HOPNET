# Architecture

How HOPNET is built: its layers, the ports between them, and which class
does what. For someone about to read or change the code. Where it sits in
the org: [the org's architecture](https://github.com/swarm-routing/.github/blob/main/docs/architecture.md).
The terms are in [CONTEXT.md](../CONTEXT.md#glossary); "§" and "p." below are
the thesis's ([Wang, 2007](https://hdl.handle.net/1993/20935)).

## Layers

```mermaid
flowchart TB
    sim["ns-3 node: IPv4, UDP, Wi-Fi MAC"] --> base["SwarmRoutingBase<br/>(swarm-adapter-ns3)"]
    base --> adapter["ns3::hopnet::RoutingProtocol<br/>(ns3/)"]
    adapter -->|"calls: an ant, a data packet, a timer"| core["IntraZone and InterZone<br/>(core/)"]
    core -->|"returns: Outcome, RouteDecision"| adapter
    core -->|"reads: IClock, ILinkState, IRng"| ports["swarm-core's ports"]
    core -->|"reports to: IRouterObserver"| ports
    base -->|implements| ports
```

- **`core/`** owns the algorithm: every table, every decision, the wire
  codecs. It includes the C++ standard library and swarm-core's `core/`, and
  no simulator header (golden rule 10). It never sends or schedules: each call
  returns what to do.
- **`ns3/`** owns the packets, the queue of held data, the timers and the
  attributes. It carries the core's decisions out in order and takes no routing
  decision of its own.
- **swarm-core** gives the ports, the pheromone table, the duplicate history
  and the roulette selection; **swarm-adapter-ns3** gives the ns-3 base class
  that implements the ports.

## Classes and ports

| Class or port | File | What it does | Concept |
|---|---|---|---|
| [`IntraZone`](https://swarm-routing.github.io/HOPNET/api/classhopnet_1_1core_1_1IntraZone.html) | [`core/hopnet-intrazone.h`](../core/hopnet-intrazone.h) | The proactive half: internal ants, pheromone updates, neighbours, the next hop inside a zone. | §4.1, eqs. 4.1–4.3 |
| [`IntraZoneTable`](https://swarm-routing.github.io/HOPNET/api/classhopnet_1_1core_1_1IntraZoneTable.html) | [`core/hopnet-intrazone-table.h`](../core/hopnet-intrazone-table.h) | The IntraRT: a cell per (neighbour, zone node), and the peripheral nodes. | §4.1, p. 25 |
| [`InterZone`](https://swarm-routing.github.io/HOPNET/api/classhopnet_1_1core_1_1InterZone.html) | [`core/hopnet-interzone.h`](../core/hopnet-interzone.h) | The reactive half: route discovery by bordercasting, data forwarding, local repair (its members in [`core/hopnet-repair.cc`](../core/hopnet-repair.cc)). | §4.2, §4.3; query control after ZRP ([Haas & Pearlman, 2001](https://doi.org/10.1109/90.944341)) |
| [`InterZoneTable`](https://swarm-routing.github.io/HOPNET/api/classhopnet_1_1core_1_1InterZoneTable.html) | [`core/hopnet-interzone-table.h`](../core/hopnet-interzone-table.h) | The InterRT: a source route per destination, with an expiry time. | §4.2, p. 27 |
| [`Ant`](https://swarm-routing.github.io/HOPNET/api/structhopnet_1_1core_1_1Ant.html) | [`core/hopnet-ant.h`](../core/hopnet-ant.h) | The ant and its wire codec. | p. 25 |
| [`DataHeader`](https://swarm-routing.github.io/HOPNET/api/structhopnet_1_1core_1_1DataHeader.html) | [`core/hopnet-data.h`](../core/hopnet-data.h) | The header a data packet carries, and its wire codec. | p. 27 |
| [`Outcome`](https://swarm-routing.github.io/HOPNET/api/structhopnet_1_1core_1_1Outcome.html) | [`core/hopnet-interzone.h`](../core/hopnet-interzone.h) | What one call asks the adapter to do: decisions, a timer to set or to cancel, a destination whose held packets can go. | |
| [`Config`](https://swarm-routing.github.io/HOPNET/api/structhopnet_1_1core_1_1Config.html) | [`core/hopnet-config.h`](../core/hopnet-config.h) | Every parameter ([configuration.md](configuration.md)). | |
| observer helpers | [`core/hopnet-observe.h`](../core/hopnet-observe.h) | What the core reports to an observer; nothing when there is none. | |
| [`ns3::hopnet::RoutingProtocol`](https://swarm-routing.github.io/HOPNET/api/classns3_1_1hopnet_1_1RoutingProtocol.html) | [`ns3/model/hopnet-routing-protocol.h`](../ns3/model/hopnet-routing-protocol.h) | The adapter: one `IntraZone` and one `InterZone` per node. | |
| [`ns3::hopnet::DataHeader`](https://swarm-routing.github.io/HOPNET/api/classns3_1_1hopnet_1_1DataHeader.html) | [`ns3/model/hopnet-header.h`](../ns3/model/hopnet-header.h) | The core's codecs on ns-3 packets. | |
| [`ns3::HopnetHelper`](https://swarm-routing.github.io/HOPNET/api/classns3_1_1HopnetHelper.html) | [`ns3/helper/hopnet-helper.h`](../ns3/helper/hopnet-helper.h) | Installs the protocol on nodes. | |
| [`IClock`](https://swarm-routing.github.io/swarm-core/api/classswarm_1_1core_1_1IClock.html), [`ILinkState`](https://swarm-routing.github.io/swarm-core/api/classswarm_1_1core_1_1ILinkState.html), [`IRng`](https://swarm-routing.github.io/swarm-core/api/classswarm_1_1core_1_1IRng.html) | swarm-core | The ports the core reads: the time, the per-hop time and link failures, the seeded random stream. | |
| [`IRouterObserver`](https://swarm-routing.github.io/swarm-core/api/classswarm_1_1core_1_1IRouterObserver.html) | swarm-core | The optional port the core reports to: ants, route changes, data decisions, table sizes. | |
| [`ns3::SwarmRoutingBase`](https://swarm-routing.github.io/swarm-adapter-ns3/api/classns3_1_1SwarmRoutingBase.html) | swarm-adapter-ns3 | The base class of the adapter: sockets, control traffic, timers, the ports above. | |

## Data flow

One data packet from node S to a node D outside S's zone, when S has no route:

```mermaid
sequenceDiagram
    participant T as Transport at S
    participant R as RoutingProtocol at S
    participant I as InterZone at S
    participant N as Other nodes
    T->>R: RouteOutput, then RouteInput through the loopback
    R->>I: routeData(header)
    I-->>R: external forward ants, Queue
    R->>N: ants (UDP control datagrams)
    R->>R: hold the packet
    N->>R: external backward ant
    R->>I: onReceive(ant)
    I-->>R: Outcome with routeReady = D
    R->>I: resume(header)
    I-->>R: Unicast to the next hop
    R->>N: packet with its DataHeader
```

Each relay takes the packet in `RouteInput`, calls `routeData` and sends it on.
For a destination inside the zone the first `routeData` returns the Unicast at
once. When a relay's transmission fails, the MAC gives the packet back and
`InterZone::onDataSendFailure` picks another neighbour or starts a local repair.

## Wire format

Two formats, both little-endian with a leading version byte (golden rule 3) and
a decoder that refuses anything malformed:

- **the ant**, version 2: the whole payload of a UDP control datagram on port
  5545. Codec: [`core/hopnet-ant.cc`](../core/hopnet-ant.cc).
- **the data header**, version 1: right after a UDP packet's UDP header, or in
  front of any other IP payload. Codec:
  [`core/hopnet-data.cc`](../core/hopnet-data.cc).

The fields are listed at the top of each header file; what the decoders defend
against is in [SECURITY.md](../SECURITY.md).

## Decisions

- [ADR-0001](adr/0001-record-architecture-decisions.md): decisions are recorded as ADRs.
- [ADR-0002](adr/0002-cut-control-traffic-after-pilot-1.md): the control traffic is cut after the first pilot (a longer ant period, ZRP's query control, a random delay before a bordercast).

Every reading of the thesis is a row of [fidelity.md](fidelity.md).
