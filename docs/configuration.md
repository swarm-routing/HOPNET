# Configuration

Every parameter of HOPNET: its default, its unit, where the default comes
from and how to change it. For someone reproducing a result or tuning a
scenario.

## How to set a parameter

In ns-3, for every node, on the command line of a program that parses it with
`CommandLine` (`hopnet-example`, `routing-compare`). From the root of a
checkout, with swarm-adapter-ns3 cloned beside it
([development.md](development.md), "Get the code"):

```bash
docker run --rm -v "$PWD:/src/hopnet:ro" -v "$PWD/../swarm-adapter-ns3:/src/swarm-adapter-ns3:ro" \
    ghcr.io/swarm-routing/ns3-dev:latest-debug \
    ns3-build-contrib --run "hopnet-example --seed=1 --ns3::hopnet::RoutingProtocol::ZoneRadius=3" \
    swarm-core=/src/swarm-adapter-ns3 hopnet=/src/hopnet/ns3
```

In a script, on the helper before `Install`
(`HopnetHelper`, [`ns3/helper/hopnet-helper.h`](../ns3/helper/hopnet-helper.h)):

```cpp
HopnetHelper hopnet;
hopnet.Set("ZoneRadius", UintegerValue(3));
```

Set attributes before the simulation starts. Most are read once, then, and a
later change has no effect, not even at a node's restart. Three also act
later, on the packets the adapter holds: `RepairBufferCapacity`,
`RepairBufferTimeout` and `PurgeHeldOnExpiry`. Do not change these during a
run either: the timer that drops held packets is not set again at the change.
After a shorter timeout, or after `PurgeHeldOnExpiry` is switched on, packets
already held can stay past their timeout, until the old timer fires or the node
next holds or resumes packets or sends an internal ant, which drops the expired
ones whether `PurgeHeldOnExpiry` is on or off. With it on, discarding packets
also sets the timer again.

A value the core cannot run with is refused, by the attribute's checker or at
the start. Without ns-3, set the field of `hopnet::core::Config` before
constructing `IntraZone` and `InterZone`.

## Parameters

Each name is a field of `hopnet::core::Config`
([`core/hopnet-config.h`](../core/hopnet-config.h)); an attribute is one of
`ns3::hopnet::RoutingProtocol`
([`ns3/model/hopnet-routing-protocol.cc`](../ns3/model/hopnet-routing-protocol.cc)),
which reads its default from that field. "[W07]" is the
[HOPNET thesis](https://hdl.handle.net/1993/20935) (Wang, 2007). A quoted name
is the row of [fidelity.md](fidelity.md) that gives the reasons in full.

### Zones and pheromone

| Name | Type | Default | Unit | Range | Source | Set by |
|---|---|---|---|---|---|---|
| `zoneRadius` | `int` | `2` | hops | 1 to 65535 | [W07] p. 36, p. 37; the thesis also ran 3, 4 and 5 ("Zone radius (hops)") | `ZoneRadius` |
| `internalAntPeriod` | `Time` | `2.0` | s | > 0, also once rounded to the simulator's time resolution (1 ns by default) | implementation choice: the thesis gives no period; half the ants of the 1 s that pilot 1 ran ([#5](https://github.com/swarm-routing/HOPNET/issues/5) (n); "Internal forward ant period") | `InternalAntPeriod` |
| `allowedAntLoss` | `int` | `3` | internal-ant periods | ≥ 1 | implementation choice: the thesis gives no neighbour-loss rule ([#5](https://github.com/swarm-routing/HOPNET/issues/5) (p); Mechanisms, neighbour discovery) | `AllowedAntLoss` |
| `epsilon` | `double` | `1.0` | none | > 0 | implementation choice: it scales every pheromone alike, so it moves no decision ([#4](https://github.com/swarm-routing/HOPNET/issues/4); "ε, the deposit scale in eqs. 4.1 and 4.3") | `Epsilon` |
| `evaporation` | `double` | `0.20` | none | 0 to 1 | [W07] p. 33, the lower end of the 20–25 % it found suitable ("Evaporation rate E, this implementation") | `Evaporation` |
| `beta` | `double` | `20.0` | none | ≥ 0 | implementation choice: AntHocNet's exponent, as the thesis gives no selection rule ([#4](https://github.com/swarm-routing/HOPNET/issues/4); "Next-hop selection exponent β (ants and data)") | `Beta` |
| `deterministicMath` | `bool` | `true` | none | `true`, `false` | implementation choice: the same next hops on every platform; its A/B showed no difference ([#279](https://github.com/swarm-routing/HOPNET/issues/279); "Deterministic math") | `DeterministicMath` |
| `defaultHopTime` | `Time` | `0.003` | s | > 0 | implementation choice: AntHocNet's hop time, used until the first MAC sample ([#5](https://github.com/swarm-routing/HOPNET/issues/5); "Edge time w(v_i, v_j)") | `DefaultHopTime` |
| `floodJitter` | `Time` | `0.0` | s | ≥ 0; 0 is off | implementation choice: the thesis has no jitter, so it ships off ([#306](https://github.com/swarm-routing/HOPNET/issues/306); "Flood jitter") | `FloodJitter` |
| `skipRedundantBackward` | `bool` | `false` | none | `true`, `false`; meant for `floodJitter` 0.1 s | implementation choice: a deviation from [W07] p. 26, so it ships off ([#306](https://github.com/swarm-routing/HOPNET/issues/306); "Skipped backward ants") | `SkipRedundantBackward` |

### Route discovery

| Name | Type | Default | Unit | Range | Source | Set by |
|---|---|---|---|---|---|---|
| `routeLifetime` | `Time` | `3.0` | s | > 0 | implementation choice: AODV's `ACTIVE_ROUTE_TIMEOUT` ([RFC 3561](https://datatracker.ietf.org/doc/rfc3561/) §10), as the thesis gives no value ([#5](https://github.com/swarm-routing/HOPNET/issues/5); "InterRT Expire time") | `RouteLifetime` |
| `discoveryRetryInterval` | `Time` | `3.0` | s | ≥ 0 | implementation choice: equal to `repairBufferTimeout`, so a held packet waits for at most one discovery of its own ([#5](https://github.com/swarm-routing/HOPNET/issues/5) (o); "Route-discovery retry policy at the source") | `DiscoveryRetryInterval` |
| `queryDetection` | `bool` | `true` | none | `true`, `false` | implementation choice: ZRP's query detection and early termination, to cut the control load of pilot 1 ([#5](https://github.com/swarm-routing/HOPNET/issues/5) (q); Mechanisms, "Query control") | `QueryDetection` |
| `queryOverhearing` | `bool` | `true` | none | `true`, `false`; acts only with `queryDetection` | implementation choice: ZRP's detection by overhearing ([#5](https://github.com/swarm-routing/HOPNET/issues/5) (s); Mechanisms, "Query control") | `QueryOverhearing` |
| `queryProcessingDelay` | `Time` | `0.1` | s | ≥ 0; 0 is at once | implementation choice: long enough to overhear a neighbouring bordercaster, small beside a route setup ([#5](https://github.com/swarm-routing/HOPNET/issues/5) (t); "Query-processing delay J") | `QueryProcessingDelay` |

### Data and local repair

| Name | Type | Default | Unit | Range | Source | Set by |
|---|---|---|---|---|---|---|
| `noPheromoneIsLinkFailure` | `bool` | `true` | none | `true`, `false` | implementation choice: off is the drop of [W07] p. 34 ([#5](https://github.com/swarm-routing/HOPNET/issues/5) (r); Mechanisms, "A data packet is dropped …") | `NoPheromoneIsLinkFailure` |
| `repairWaitFactor` | `double` | `5.0` | none (times the lost path's estimated delay) | > 0 | implementation choice: AntHocNet's factor, as [W07] p. 29 says only "after a period of time" ([#4](https://github.com/swarm-routing/HOPNET/issues/4); "Local-repair wait before the error ant") | `RepairWaitFactor` |
| `repairTimeout` | `Time` | `1.0` | s | > 0 | implementation choice: AntHocNet's wait when there is no estimate ([#4](https://github.com/swarm-routing/HOPNET/issues/4); "Local-repair wait before the error ant") | `RepairTimeout` |
| `repairBufferCapacity` | `std::size_t` | `64` | packets | ≥ 1 | implementation choice: AntHocNet's ns-3 pending queue ([#4](https://github.com/swarm-routing/HOPNET/issues/4); "Local-repair buffer (packets, time)") | `RepairBufferCapacity` |
| `repairBufferTimeout` | `Time` | `3.0` | s | > 0 | implementation choice: AntHocNet's ns-3 pending queue ([#4](https://github.com/swarm-routing/HOPNET/issues/4); "Local-repair buffer (packets, time)") | `RepairBufferTimeout` |
| `purgeHeldOnExpiry` | `bool` | `true` | none | `true`, `false` | implementation choice: the timeout is then per packet, as it reads; its A/B found no harm ([#305](https://github.com/swarm-routing/HOPNET/issues/305); "Local-repair buffer (packets, time)") | `PurgeHeldOnExpiry` |
| `resumeOnZoneRoute` | `bool` | `true` | none | `true`, `false` | implementation choice: a route in the IntraRT is a route; its A/B found no harm ([#304](https://github.com/swarm-routing/HOPNET/issues/304); Mechanisms, "Held data when the destination enters the zone") | `ResumeOnZoneRoute` |

### Bounds

They keep a node's memory bounded (golden rule 7) and are no parameters a
study varies, so they have no attribute. The ns-3 module always uses the
default; a program that uses `core/` alone can set the field.

| Name | Type | Default | Unit | Range | Source | Set by |
|---|---|---|---|---|---|---|
| `historyCapacity` | `std::size_t` | `4096` | (source, SeqNo) entries | ≥ 1 | implementation choice: AntHocNet's history size ([#4](https://github.com/swarm-routing/HOPNET/issues/4); "Duplicate-suppression history size") | rebuild |
| `maxPathLength` | `std::size_t` | `100` | nodes | 1 to 65535, as the wire stores a route's node count and the hops as `u16`; a larger value acts as 65535; also the bound of the wire readers and of the hops a packet travels | implementation choice: AntHocNet's bound, above any path in the scenarios here ([#4](https://github.com/swarm-routing/HOPNET/issues/4); "Path cap of an ant") | rebuild |
| `intraRtCapacity` | `std::size_t` | `4096` | (neighbour, zone node) cells | ≥ 1 | implementation choice: about four times what the anchor's densest point needs ("IntraRT capacity (cells, neighbour × zone node)") | rebuild |
| `interRtCapacity` | `std::size_t` | `4096` | destinations | ≥ 1 | implementation choice: the size of the history ("InterRT capacity (destinations)") | rebuild |

## Changing a default

A default changes in `core/hopnet-config.h` alone: the attribute reads it from
there. The change needs, in one pull request:

- the source of the new value, in the parameter's row here and in its row of
  [fidelity.md](fidelity.md), which says whether it leaves the thesis;
- a paired comparison against the old value over at least 20 seeds (golden
  rule 6), its decision rule written down before the run, with the plan in
  [`tools/bench/campaigns/`](../tools/bench/campaigns/) and the result in
  [`results/cells/`](../results/cells/);
- the maintainer's decision, linked from the fidelity row.

A mechanism the thesis does not describe starts off by default. Keep the old
behaviour selectable.
