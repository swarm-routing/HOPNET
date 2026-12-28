// Copyright (c) 2026 Daniel Joppi (https://github.com/swarm-routing)
// SPDX-License-Identifier: MIT OR GPL-2.0-only
//
// HOPNET's inter-zone (reactive) half, [W07] §4.2: route discovery by
// bordercasting external forward ants from peripheral node to peripheral node,
// the query control that steers them away from the source, the destination's
// generation check, the external backward ant, the InterRT, and data sent
// inside the zone by the IntraRT or between zones as a loose source route over
// an InterRT Path. Every reading the thesis leaves open follows the maintainer
// decision of 2026-11-10 on #5 (docs/fidelity.md cites each).
//
// §4.3's local repair follows the maintainer decision of 2026-11-11 on #5,
// readings (i)-(l): a data transmission that fails with no other neighbour
// toward its target starts a repair at the node it failed at (M). M sends an
// ordinary external forward ant of its own to the destination (i) and buffers
// the packets for it; on the backward ant, the buffered packets take M's new
// record, spliced onto their own route prefix, and each source they came from
// gets a notification ant (type 3) carrying the joined, loop-erased route and
// the record's SeqNo (j, l); with no backward ant within the repair wait, each
// gets an error ant (type 4) instead. Both travel back over the source's own
// prefix, and the nodes they pass remove their invalid InterRT routes (k).
//
// Query control on route discovery follows (b), then ZRP's (q) detection and
// early termination, (s) detection by overhearing (the adapter hands overheard
// ants to overhear()) and (t) the random query-processing delay before a
// bordercast (onQueryDelay() ends it); maintainer decisions of 2026-11-13.
//
// The core is pure (HOPNET golden rule 10): the adapter calls these for every
// data packet and ant, carries out the decisions in order, and owns the queue
// of packets waiting for a route (Config::repairBufferCapacity packets, each
// at most Config::repairBufferTimeout), the repair timer and the query timer. A Unicast
// decision with no message sends the data packet, its header as the call
// left it.
//
// Observation (#40): the same optional swarm::core::IRouterObserver* as the
// IntraZone's, which the adapter hands to both. This half reports the external
// forward and backward, notification and error ants it sends and receives,
// the InterRT records added and removed, and a decision for every data packet
// (Unicast = forwarded, Queue, Drop, Deliver, DiscardPending). The observer
// only reads: the decisions are the same with and without one.
#ifndef HOPNET_CORE_INTERZONE_H
#define HOPNET_CORE_INTERZONE_H

#include "hopnet-ant.h"
#include "hopnet-config.h"
#include "hopnet-data.h"
#include "hopnet-interzone-table.h"
#include "hopnet-intrazone.h"
#include "swarm-dedup-history.h"
#include "swarm-observer.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <set>
#include <utility>
#include <vector>

namespace hopnet::core {

/// What one call asks the adapter to do.
struct Outcome {
    /// Carried out in order.
    std::vector<Decision> decisions;
    /// An InterRT route to this node was just stored, or (with
    /// Config::resumeOnZoneRoute, #304) an internal ant gave its IntraRT
    /// column a first cell: offer the packets queued for it to resume().
    NodeAddress routeReady = kInvalidAddress;
    /// A local repair toward this destination started: call
    /// onRepairTimeout(repairFor, repairId) after repairWait seconds.
    NodeAddress repairFor = kInvalidAddress;
    std::uint64_t repairId = 0;
    Time repairWait = 0.0;
    /// The local repair with this repairId (0: none) ended with a route: its
    /// repairWait timer is stale. Cancel it, or let it run: onRepairTimeout
    /// then does nothing.
    std::uint64_t repairEnded = 0;
    /// A bordercast waits (#5 (t)): call onQueryDelay(querySource, querySeq)
    /// after queryWait seconds.
    NodeAddress querySource = kInvalidAddress;
    std::uint32_t querySeq = 0;
    Time queryWait = 0.0;
    /// The Broadcast decisions above go out this many seconds later: a
    /// re-broadcast internal forward ant's flood jitter (Config::floodJitter).
    Time broadcastWait = 0.0;
};

/// A source's route prefix <S ... M> joined to a repaired route <M ... D>,
/// loop-erased: when a node recurs, everything between its two visits is
/// dropped (#5 (j)). `junction` is M's index in `route`, or, when the loop
/// erased went through M, the index of the node where it closed (the node M
/// sends a packet or a notification ant toward).
struct Splice {
    std::vector<NodeAddress> route;
    std::size_t junction = 0;
};
Splice spliceRoute(const std::vector<NodeAddress>& prefix,
                   const std::vector<NodeAddress>& repaired);

class InterZone {
public:
    /// `intra` is this node's intra-zone half (its IntraRT, selection, edge
    /// time and SeqNo counter); it and the clock must outlive the object.
    /// `observer` is the one `intra` was given, or null. The InterRT is
    /// registered with `intra` (IntraZone::trackInterRt), so an InterZone
    /// stays where it was constructed.
    InterZone(const Config& config, IntraZone& intra, const IClock& clock,
              swarm::core::IRouterObserver* observer = nullptr);
    InterZone(const InterZone&) = delete;
    InterZone& operator=(const InterZone&) = delete;

    /// A data packet at this node: from the local transport (`from` =
    /// kInvalidAddress, header.source = self) or from neighbour `from`. Fills
    /// in the header at the source; Deliver, Unicast (the packet to
    /// nextHop), Queue (a discovery runs: hold it, re-offer on routeReady) or
    /// Drop (no pheromone toward the target, [W07] p. 34).
    Outcome routeData(DataHeader& header, NodeAddress from);

    /// A packet the adapter held on a Queue decision, offered again on
    /// routeReady: a packet with this node as Source as from the transport,
    /// keeping its `travelled` (discards()); another a local repair buffered
    /// goes on, on the repaired route (#5 (i)).
    Outcome resume(DataHeader& header);

    /// Every ant this node receives, from neighbour `from`. The intra-zone ants
    /// go to IntraZone::onReceive; external forward ants and external backward
    /// ants (target set) are handled here.
    Outcome onReceive(const Ant& ant, NodeAddress from);

    /// The unicast of a data packet to `nextHop` failed (the adapter reports
    /// MAC failures): the neighbour's row goes at once, and the packet takes
    /// another neighbour with pheromone toward its target, if there is one
    /// (#5 (e)). Otherwise an intra-zone packet is dropped (the IntraRT heals,
    /// [W07] §4.3); at its source an inter-zone packet's record goes and a
    /// discovery starts (#5 (i)); elsewhere a local repair starts, or the
    /// packet joins the one running (Queue).
    Outcome onDataSendFailure(DataHeader& header, NodeAddress nextHop);

    /// The wait of repair `repairId` (Outcome::repairId) for `dest` is over: if
    /// no backward ant came, every source of the packets buffered for it gets
    /// an error ant, and the packets are discarded (DiscardPending, for the
    /// held packets discards() names). What stays is offered to resume()
    /// (Outcome::routeReady) if `dest` is inside the zone by then: with
    /// Config::resumeOnZoneRoute, the signal held back during the repair. Nothing
    /// when that repair already ended, a later one for `dest` included. The
    /// caller's timer says when: the clock is not read, since a simulator's
    /// rounded timer can fire just before the wait computed in doubles (#362).
    Outcome onRepairTimeout(NodeAddress dest, std::uint64_t repairId);
    /// Whether DiscardPending(dest) takes a held packet with this header: those
    /// for `dest` that a neighbour sent here. This node's own waits for its
    /// discovery, not for the repair, and stays (#386, a repo choice: [W07] is
    /// silent). Own = its Source, and not yet travelled: one that came back, or
    /// claims this Source, travelled at least a hop (routeData refuses 0).
    bool discards(const DataHeader& header, NodeAddress dest) const {
        return header.destination == dest &&
               (header.source != intra_.self() || header.travelled > 0);
    }

    /// An ant this node overheard, addressed to another node (the adapter's
    /// promiscuous reception, #5 (s)): an external forward ant's query is
    /// detected as at a transit relay (a directed copy is not), and a
    /// bordercast waiting here learns from it (#5 (t)). Never sends, never
    /// forwards, never touches a table; nothing with Config::queryOverhearing
    /// or Config::queryDetection off. Not reported to the observer.
    void overhear(const Ant& ant);
    /// Queries detected and still remembered (#5 (q), (s)).
    std::size_t detections() const { return detected_.size(); }

    /// The query-processing delay of (source, seq) is over (#5 (t)): the
    /// waiting bordercast goes out, without the peripheral nodes learned in
    /// the wait, or the ant dies if this node's zone was covered meanwhile.
    /// Nothing when no bordercast waits for it.
    Outcome onQueryDelay(NodeAddress source, std::uint32_t seq);

    /// The node went down (#88): both halves lose everything they learned (the
    /// IntraRT, the InterRT, the histories, the discoveries, repairs and
    /// bordercasts under way), as freshly constructed with the configuration
    /// kept. The one thing that stays is the SeqNo counter: a (source, SeqNo)
    /// pair identifies one ant generation ([W07] p. 25), and a counter back at
    /// 0 would have the other nodes discard this node's new ants as old ones
    /// (fidelity, "A node that leaves and comes back"). The adapter cancels
    /// its timers and drops the packets it holds.
    void reset();

    /// The configuration this node routes with: the given one, its
    /// maxPathLength at most what the wire can count (65535).
    const Config& config() const { return config_; }

    /// A local repair toward `dest` is running here.
    bool repairing(NodeAddress dest) const { return repairs_.count(dest) > 0; }

    /// Starts a route discovery for `dest` unless one started less than
    /// Config::discoveryRetryInterval ago: one external forward ant per
    /// peripheral node, [W07] p. 27. Empty when none starts or there is no
    /// peripheral node to send to (never a Drop: nothing was received).
    std::vector<Decision> discover(NodeAddress dest);

    const InterZoneTable& table() const { return table_; }
    /// The highest SeqNo this node, as a destination, accepted from `source`.
    std::uint32_t acceptedSeq(NodeAddress source) const;

private:
    /// A running local repair ([W07] §4.3).
    struct Repair {
        std::uint64_t id = 0;                // what its timer hands back
        NodeAddress lost = kInvalidAddress;  // the target the failed packet was routed to
        /// Per source, the newest packet buffered from it (#5 (l)); at most
        /// Config::repairBufferCapacity sources.
        std::map<NodeAddress, DataHeader> sources;
    };

    // The public entry points, unobserved; the public ones report what these
    // return (hopnet-observe.h).
    Outcome routeDataInner(DataHeader& header, NodeAddress from);
    Outcome resumeInner(DataHeader& header);
    Outcome onDataSendFailureInner(DataHeader& header, NodeAddress nextHop);
    Outcome onRepairTimeoutInner(NodeAddress dest, std::uint64_t repairId);
    std::vector<Decision> discoverInner(NodeAddress dest);
    /// Reports the ants `o` sends, and, for a data entry point, its data
    /// decisions for `dest`; then the footprint. Returns `o` unchanged.
    Outcome observed(Outcome o, NodeAddress dest, bool data);
    /// As observed() for the ant just received.
    Outcome observedAnt(Outcome o, const Ant& received);

    Outcome onIntraZoneAnt(const Ant& ant, NodeAddress from);
    Outcome onExternalForward(const Ant& ant, NodeAddress from);
    Outcome onExternalBackward(const Ant& ant, NodeAddress from);
    Outcome atDestination(const Ant& ant);
    Outcome atBordercaster(const Ant& ant, NodeAddress from);
    /// `skip`: peripheral nodes known to have bordercast the query (#5 (t)).
    std::vector<Decision> bordercast(const Ant& ant, NodeAddress from,
                                     const std::set<NodeAddress>* skip = nullptr);
    bool acceptGeneration(NodeAddress source, std::uint32_t seq);
    /// Query detection (#5 (q)): records the query of `ant` as sent by the
    /// bordercaster `prev`, the first time; false when it was detected before
    /// from another bordercaster (this node's zone is covered). Always true
    /// with Config::queryDetection off.
    bool detect(const Ant& ant, NodeAddress prev);
    /// A copy of a query this node handled or overheard (#5 (t)): a bordercast
    /// waiting for that query learns the copy's Path nodes, and that this
    /// node's zone is covered when `zoneCovered`. Nothing with
    /// Config::queryDetection off.
    void learn(const Ant& ant, bool zoneCovered);
    /// A copy is directed, not bordercast: sent to the destination itself, or
    /// following a cached InterRT route (its target on Path).
    static bool directed(const Ant& ant);
    /// The ant forwarded one hop toward its target by the selection rule,
    /// never through `exclude`; `appendSelf` adds this node to Path (a
    /// bordercaster). Unicast, or Drop with no next hop ([W07] p. 34), a full
    /// Path or the travelled bound.
    Decision relay(Ant ant, bool appendSelf, NodeAddress exclude = kInvalidAddress);
    Decision sendData(DataHeader& header, NodeAddress exclude = kInvalidAddress);

    // Local repair (hopnet-repair.cc).
    /// A packet this node forwards, not its source: a packet still bound for a
    /// repaired segment takes the repair's record; one that cannot be sent
    /// while a repair for its destination runs is buffered.
    Outcome forward(DataHeader& header);
    Outcome startRepair(DataHeader& header);
    void buffer(Repair& repair, const DataHeader& header) const;
    std::vector<Decision> repairSucceeded(const Repair& repair, const InterRoute& record,
                                          const Ant& backward);
    /// The route prefix <S ... self> of a packet here: up to self when self is
    /// on its route, else up to the Path node before its target, then self (a
    /// transit relay).
    std::vector<NodeAddress> prefixHere(const DataHeader& header) const;
    bool rewrite(DataHeader& header, const InterRoute& record) const;
    Decision errorAnt(const DataHeader& header);
    Outcome onRepairAnt(const Ant& ant, NodeAddress from);
    bool invalidated(const InterRoute& record, const Ant& ant) const;

    Config config_;
    IntraZone& intra_;
    const IClock& clock_;
    swarm::core::IRouterObserver* observer_;
    InterZoneTable table_;
    swarm::core::DedupHistory bordercast_;  // external forward ants seen as a bordercaster
    /// Query detection (#5 (q)): per (source, seq), the bordercaster the first
    /// copy came from; historyCapacity queries, oldest first (org rule 7).
    std::map<std::pair<NodeAddress, std::uint32_t>, NodeAddress> detected_;
    std::deque<std::pair<NodeAddress, std::uint32_t>> detectedOrder_;
    std::map<NodeAddress, std::uint32_t> accepted_;  // per source, as a destination
    std::deque<NodeAddress> acceptedOrder_;          // FIFO eviction, historyCapacity
    std::map<NodeAddress, Time> discoveries_;        // last discovery per destination
    std::map<NodeAddress, Repair> repairs_;          // per destination, interRtCapacity
    std::uint64_t lastRepairId_ = 0;                 // kept by reset(): no id is used twice
    /// A bordercast waiting out its query-processing delay (#5 (t)).
    struct Pending {
        Ant ant;                             // the copy addressed here
        NodeAddress from = kInvalidAddress;  // the neighbour it came from
        bool covered = false;                // detected from another bordercaster since
        std::set<NodeAddress> seen;          // Path nodes of copies since; maxPathLength
    };
    /// Per (source, seq); at most historyCapacity (org rule 7).
    std::map<std::pair<NodeAddress, std::uint32_t>, Pending> pending_;
};

}  // namespace hopnet::core

#endif  // HOPNET_CORE_INTERZONE_H
