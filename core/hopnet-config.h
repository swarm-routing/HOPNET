// Copyright (c) 2026 Daniel Joppi (https://github.com/swarm-routing)
// SPDX-License-Identifier: MIT OR GPL-2.0-only
//
// HOPNET's parameters. Every default cites its row in docs/fidelity.md
// (Parameters), which gives the source: [W07] (Wang, 2007 thesis) where the
// thesis states it, otherwise the maintainer decisions of 2026-11-10 on #4 and
// #5 that made it a repo choice (HOPNET golden rule 11).
#ifndef HOPNET_CORE_CONFIG_H
#define HOPNET_CORE_CONFIG_H

#include "swarm-types.h"

#include <cstddef>

namespace hopnet::core {

using swarm::core::Time;

struct Config {
    /// Zone radius in hops; also the internal forward ant's hop limit.
    /// Fidelity "Zone radius (hops)": 2, [W07] p. 36-37; "Internal forward
    /// ant hop limit": the zone radius, [W07] p. 25.
    int zoneRadius = 2;

    /// Period of a node's internal forward ants, seconds. Fidelity "Internal
    /// forward ant period": 2 s, repo choice (#5 (n), maintainer decision
    /// 2026-11-13; was 1 s, #4).
    Time internalAntPeriod = 2.0;

    /// A neighbour is dropped after this many internal-ant periods without an
    /// ant from it (3 x 2 s = 6 s). Fidelity Mechanisms, neighbour discovery
    /// row: repo choice (#5 (p), maintainer decision 2026-11-13; was 2, #5 (e)).
    int allowedAntLoss = 3;

    /// Deposit scale of eqs. 4.1 and 4.3. Fidelity "epsilon": 1, repo choice
    /// (#4); [W07] p. 26 leaves it to the user.
    double epsilon = 1.0;

    /// Evaporation rate E of eq. 4.2. Fidelity "Evaporation rate E, this
    /// implementation": 0.20, repo choice (#4) within [W07] p. 33's 20-25 %.
    double evaporation = 0.20;

    /// Next-hop selection exponent for ants and data. Fidelity "Next-hop
    /// selection exponent beta": 20, repo choice (#4; a declared deviation).
    double beta = 20.0;

    /// Select next hops with swarm-core's `det::selectNextHop` (swarm-core
    /// v2.2.0, `det::pow`: the same bits on every platform) instead of
    /// `selectNextHop` (libm `pow`). Fidelity "Deterministic math": off, repo
    /// choice (maintainer decision swarm-routing/swarm-core#113, "Proceed with
    /// all"); on by default since the A/B was exactly zero (maintainer
    /// decision, swarm-routing/HOPNET#279, 2026-11-29).
    bool deterministicMath = true;

    /// Edge time w before the first MAC sample, seconds. Fidelity "Edge time
    /// w(v_i, v_j)": 3 ms, repo choice (#5).
    Time defaultHopTime = 0.003;

    /// (source, seq) duplicate history. Fidelity "Duplicate-suppression
    /// history size": 4096, repo choice (#4); bounded (org rule 7).
    std::size_t historyCapacity = 4096;

    /// Nodes an ant's Path may hold. Fidelity "Path cap of an ant": 100,
    /// repo choice (#4); bounded (org rule 7). Also bounds a route and the
    /// hops travelled, which the wire counts in a u16: more acts as 65535.
    std::size_t maxPathLength = 100;

    /// IntraRT cells, (neighbour, zone node) pairs. Fidelity "IntraRT
    /// capacity": 4096, repo choice; bounded (org rule 7).
    std::size_t intraRtCapacity = 4096;

    /// InterRT records (destinations). Fidelity "InterRT capacity": 4096,
    /// repo choice; bounded (org rule 7).
    std::size_t interRtCapacity = 4096;

    /// An InterRT record expires this long after its last use, seconds; each
    /// data packet sent on it refreshes it. Fidelity "InterRT Expire time":
    /// 3 s, repo choice (#5; RFC 3561 ACTIVE_ROUTE_TIMEOUT).
    Time routeLifetime = 3.0;

    /// At most one route discovery per destination per this many seconds.
    /// Fidelity "Route-discovery retry policy at the source": 3 s, repo choice
    /// (#5 (o), maintainer decision 2026-11-13: the 3 s hold, so a held packet
    /// waits for at most one discovery of its own; was 1 s, #4).
    Time discoveryRetryInterval = 3.0;

    /// Local repair ([W07] §4.3, p. 29: no backward ant "after a period of
    /// time"): the repairing node waits repairWaitFactor x the lost path's
    /// estimated delay for the backward ant, or repairTimeout with no estimate.
    /// Fidelity "Local-repair wait": 5 and 1 s, repo choice (#4; AntHocNet's
    /// Config::repairWaitFactor and Config::repairTimeout).
    double repairWaitFactor = 5.0;
    Time repairTimeout = 1.0;

    /// The local-repair buffer: 64 packets, each held at most 3 s. Fidelity
    /// "Local-repair buffer": repo choice (#4; AntHocNet's ns-3 pending queue).
    /// The adapter's queue holds the packets (HOPNET golden rule 10) with these
    /// bounds; the core bounds by the capacity the sources a repair tells
    /// (#5 (l), org rule 7).
    std::size_t repairBufferCapacity = 64;
    Time repairBufferTimeout = 3.0;

    /// The adapter drops a held packet when its repairBufferTimeout expires,
    /// by a timer for the oldest one (#305); on by default since its A/B
    /// (maintainer decision 2026-12-25). false = at the next Hold, Resume or
    /// internal-ant tick after it: a packet is never sent after its timeout,
    /// but stays held (and counted) up to repairBufferTimeout +
    /// internalAntPeriod. Fidelity "Local-repair buffer".
    bool purgeHeldOnExpiry = true;

    /// Query control of route discovery: (b)'s skip rule (fidelity "Query
    /// control"), plus, when true, ZRP's query detection and early
    /// termination (#5 (q), maintainer decision 2026-11-13): every node that
    /// handles an external forward ant records its query with the bordercaster
    /// the first copy came from; a transit relay drops a bordercast copy from
    /// another bordercaster (a copy directed at the destination or following
    /// a cached InterRT route always passes), and a peripheral node so covered
    /// does not bordercast.
    /// false = (b) alone, for an A/B against it.
    bool queryDetection = true;

    /// Query detection by overhearing, ZRP's QD2 (#5 (s), maintainer decision
    /// 2026-11-13): an external forward ant this node overhears, addressed to
    /// another node, is detected as a transit relay detects it under
    /// queryDetection; a directed copy is not. Acts only with queryDetection
    /// on. false = detection by relaying only (QD1, #5 (q)).
    bool queryOverhearing = true;

    /// The random query-processing delay before a bordercast (#5 (t),
    /// maintainer decision 2026-11-13; BRP's RELAY_JITTER): a bordercaster
    /// that received a copy addressed to it, found no route and is not
    /// covered waits U[0, queryProcessingDelay) seconds, drawn from the IRng,
    /// before it bordercasts. In the wait, a copy detected from another
    /// bordercaster that goes on (overheard; one this node ends under (q)
    /// covers nothing) cancels the bordercast, and the
    /// Path nodes of every copy it handles or overhears are skipped as
    /// peripheral nodes (with queryDetection on). Fidelity "Query-processing
    /// delay": 0.1 s, repo choice. 0 = bordercast at once.
    Time queryProcessingDelay = 0.1;

    /// Forwarding jitter on the zone-limited flood (#306; RFC 5148 §5.3): a
    /// node that re-broadcasts an internal forward ant waits U[0, floodJitter)
    /// seconds first, drawn from the IRng. Without it, two neighbours that
    /// receive one copy together re-broadcast it together, and the copies
    /// collide at every node both reach (a bordercaster then misses a
    /// peripheral node it reaches through two neighbours). The source's own
    /// ant leaves at its timer as before. The adapter lets at most
    /// historyCapacity re-broadcasts wait; past that one goes at once (org
    /// rule 7). Fidelity "Flood jitter": repo choice, [W07] gives none. 0 = at
    /// once (off, the default; no draw is made).
    Time floodJitter = 0.0;

    /// Skip an internal backward ant whose source already has the path (#306).
    /// The node D where an ant from S ends its hop budget does not answer it
    /// when, within the last internalAntPeriod, D heard a neighbour r
    /// re-broadcast D's own internal forward ant, and S is r's neighbour (D's
    /// IntraRT cell (r, S) has at most 2 hops): that re-broadcast was in S's
    /// range too, and gives S its cell (r, D) by eq. 4.1. The backward ant
    /// also refreshed D's direct cell at the relays, so with the switch on
    /// eq. 4.2 spares the direct cell: a copy of an ant relayed by another
    /// neighbour does not evaporate the cell (n, n) of its source n. Meant to
    /// run with floodJitter, which lets the re-broadcasts be heard. Fidelity
    /// "Skipped backward ants": repo choice, [W07] p. 26 answers every ant.
    /// false = every ant answered (off, the default).
    bool skipRedundantBackward = false;

    /// Inter-zone data (a packet with a route) that finds no neighbour with
    /// pheromone toward its next Path node is handled as a data transmission
    /// that failed with no other neighbour (#5 (e)): at the source its record
    /// goes and a discovery starts; elsewhere a local repair starts (#5 (i),
    /// (m)). #5 (r), maintainer decision 2026-11-13; false = the drop of
    /// [W07] p. 34 (fidelity "A data packet is dropped..."), for an A/B.
    bool noPheromoneIsLinkFailure = true;

    /// Packets held for a destination with no route (Queue) are offered to
    /// resume() when an internal ant gives the destination's IntraRT column
    /// its first cell, as when an InterRT route is stored (#304); unless a
    /// local repair for it runs here, which resumes on its own backward ant.
    /// Fidelity "Held data when the destination enters the zone": repo choice,
    /// [W07] is silent; on by default since its A/B (maintainer decision
    /// 2026-12-25). false = re-offered only on an InterRT route; the rest wait
    /// out repairBufferTimeout.
    bool resumeOnZoneRoute = true;

    /// Hops an external ant or a data packet may travel in all, bordercasters
    /// and transit relays alike: the Path cap's 100, which is what AntHocNet's
    /// maxPathLength bounds (every hop). Fidelity "Hops an external ant or a
    /// data packet may travel": accepted on #5 (g) (sheet review point 2),
    /// maintainer decision 2026-11-10.
    std::size_t maxHopsTravelled() const { return maxPathLength; }

    /// Seconds without an ant after which a neighbour is dropped.
    Time neighbourTimeout() const { return internalAntPeriod * allowedAntLoss; }
};

}  // namespace hopnet::core

#endif  // HOPNET_CORE_CONFIG_H
