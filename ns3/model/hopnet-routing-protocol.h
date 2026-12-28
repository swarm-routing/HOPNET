// Copyright (c) 2026 Daniel Joppi (https://github.com/swarm-routing)
// SPDX-License-Identifier: GPL-2.0-only
//
// HOPNET's ns-3 adapter: an ns3::SwarmRoutingBase that hosts one node's two
// core halves (core/hopnet-intrazone.h, core/hopnet-interzone.h) and carries
// out their decisions (HOPNET golden rule 10). It only converts and executes:
// ants between UDP payloads and core::Ant, data between the DataHeader
// (right after a UDP header, hopnet-header.h) and core::DataHeader, IPv4 addresses to core
// addresses, and the cores' decisions into sends, deliveries, drops and held
// packets. Time, randomness and timers are swarm-core's ports over ns-3
// (Clock(), Rng() pinned by AssignStreams, Timers()), and the edge time is the
// node's WifiLinkMonitor through LinkState(), so a fixed seed gives
// byte-identical runs (org rule 5). Written fresh (HOPNET golden rule 13).
//
// What the cores decide, the adapter does:
//  - every Config::internalAntPeriod: IntraZone::onInternalAntTimer's
//    broadcast. Each node's first tick is drawn from Rng() in [0, period)
//    (fidelity, "First internal ant"), so the nodes do not all broadcast at
//    once;
//  - every ant received: InterZone::onReceive, its decisions in order; a
//    Broadcast after Outcome::broadcastWait (Config::floodJitter, #306);
//  - data: RouteInput handles every unicast data packet (RouteOutput sends a
//    node's own through the loopback first, so its transport header is on it).
//    InterZone::routeData decides: Deliver (DataHeader off, to the transport),
//    Unicast (DataHeader on, as the call left it, to the next hop), Queue (held
//    here, Config::repairBufferCapacity packets, each never sent after
//    Config::repairBufferTimeout and dropped at its expiry by a timer
//    (Config::purgeHeldOnExpiry, #305; off, at the next Hold, Resume or
//    internal-ant tick after it, so held up to repairBufferTimeout +
//    internalAntPeriod), offered to resume() when an InterRT route to its
//    destination is stored or, with Config::resumeOnZoneRoute (#304), when
//    an internal ant brings it into the IntraRT: Outcome::routeReady),
//    Drop (through the stack's error callback);
//    DiscardPending drops what is held for a destination, but the node's own
//    packets (InterZone::discards, #386);
//  - a local repair's wait: InterZone::onRepairTimeout after repairWait, the
//    timer cancelled when the repair ends first (Outcome::repairEnded);
//  - a bordercast's query-processing delay (#5 (t)): InterZone::onQueryDelay
//    after queryWait;
//  - promiscuous reception (#5 (s), with Config::queryOverhearing and
//    queryDetection on): a HOPNET ant in a frame addressed to another node
//    goes to InterZone::overhear, which only detects; nothing is sent;
//  - a link failure (WifiLinkMonitor, OnLinkFailure): IntraZone::onLinkFailure;
//    a data packet the MAC gave back (OnDataUndelivered):
//    InterZone::onDataSendFailure, its packet resent through ResendData;
//  - a shutdown or a crash (#88): the held packets dropped, the cores reset
//    (InterZone::reset); a start: the internal ants again, from a fresh draw.
//
// Parameters (#94): every core::Config field a study varies is an attribute
// (ZoneRadius, InternalAntPeriod, ...; docs/fidelity.md "Parameters" names
// each one's row), its default read from core::Config{}, so the adapter has
// no constant of its own. Times are doubles in seconds, as in the core. The
// bounded sizes (history, Path cap, table capacities) stay core::Config{}'s:
// the readers' Path cap is one of them.
#ifndef HOPNET_ROUTING_PROTOCOL_H
#define HOPNET_ROUTING_PROTOCOL_H

#include "ns3/net-device.h"
#include "ns3/nstime.h"
#include "ns3/swarm-routing-base.h"
#include "ns3/traced-callback.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>

namespace hopnet::core {
class IntraZone;
class InterZone;
struct Ant;
struct Config;
struct DataHeader;
struct Outcome;
}  // namespace hopnet::core

namespace ns3 {
namespace hopnet {

/// HOPNET's simulator-free core (core/), from inside ns3::hopnet.
namespace core = ::hopnet::core;

class RoutingProtocol : public SwarmRoutingBase {
public:
    /// UDP port of HOPNET's ants (fidelity, "Control port").
    static constexpr uint16_t kHopnetPort = 5545;

    static TypeId GetTypeId();
    RoutingProtocol();
    ~RoutingProtocol() override;

    /// Data packets held while a route is found or repaired.
    uint32_t Waiting() const { return static_cast<uint32_t>(m_waiting.size()); }
    /// IntraRT cells and InterRT records this node holds.
    uint32_t IntraRtCells() const;
    uint32_t InterRtRecords() const;
    /// Queries this node remembers having detected (InterZone::detections).
    uint32_t QueriesDetected() const;
    /// Config::deterministicMath of the running core (false before it starts).
    bool CoreDeterministicMath() const;

    /// An ant this node sent: (core::AntType byte, broadcast).
    typedef void (*AntTxCallback)(uint8_t type, bool broadcast);
    /// An ant this node overheard, addressed to another node (core::AntType byte).
    typedef void (*AntOverheardCallback)(uint8_t type);

    // Ipv4RoutingProtocol: every unicast data packet passes through here.
    bool RouteInput(Ptr<const Packet> p, const Ipv4Header& header, Ptr<const NetDevice> idev,
                    const UnicastForwardCallback& ucb, const MulticastForwardCallback& mcb,
                    const LocalDeliverCallback& lcb, const ErrorCallback& ecb) override;

protected:
    void DoInitialize() override;
    void DoDispose() override;
    /// The node's lifecycle (#88; fidelity, "A node that leaves and comes
    /// back"). Down, by either way: ClearState(), and nothing is sent, as
    /// [W07] has no leaving control. Start: the internal-ant timer again, its
    /// first tick drawn as at the start of the simulation.
    ///
    /// Crash() and Shutdown() drop the held packets, whose error callbacks may
    /// call back in. A Start() from there is undone when they finish, in every
    /// swarm-adapter-ns3 release up to v2.2.4: call Start() after they return.
    /// The first release with swarm-routing/swarm-adapter-ns3#382 (not out yet)
    /// runs such a Start() once they are done.
    void DoNodeShutdown() override;
    void DoNodeCrash() override;
    void DoNodeStart() override;

    uint16_t ControlPort() const override { return kHopnetPort; }
    Ipv4Address SelectNextHop(Ipv4Address dst, Ipv4Address src, Ipv4Address prev,
                              Ptr<const Packet> p) override;
    void StartDiscovery(Ipv4Address dst) override;
    void RecvControl(Ptr<Packet> p, Ipv4Address from, Ipv4Address receiver) override;
    void OnLinkFailure(Ipv4Address neighbor) override;
    void OnDataUndelivered(Ptr<const Packet> p, const Ipv4Header& header, Ipv4Address failedNext,
                           Ipv4Address prev) override;

private:
    /// A data packet in hand: its payload without the DataHeader, the IPv4
    /// header it travels with, and the stack's callbacks (null when the MAC
    /// gave it back: it is then resent with ResendData).
    struct Data {
        Ptr<const Packet> payload;
        Ipv4Header ip;
        UnicastForwardCallback ucb;
        LocalDeliverCallback lcb;
        ErrorCallback ecb;
        uint32_t iif = 0;
    };
    struct Held {
        Data data;
        std::unique_ptr<core::DataHeader> header;
        Time since;
    };

    /// core::Config{} with the attributes over it; aborts on a value the core
    /// cannot run with.
    core::Config CoreConfig() const;
    void InternalAntTick();
    void ScheduleFirstInternalAnt();
    /// Drops the held packets (through the error callback) and resets the
    /// cores (InterZone::reset); the base cancels the timers.
    void ClearState();
    void ResetCore();
    /// Runs `call`, one into the core that may report to a trace, and gives its
    /// result. A sink that takes the node down inside it leaves the core as it
    /// is until the call returns, as the call still walks the tables (#378).
    template <class Call> auto InCore(Call call);
    /// Promiscuous receive handler (#5 (s)): frames addressed to other nodes.
    void Overhear(Ptr<NetDevice> device, Ptr<const Packet> frame, uint16_t protocol,
                  const Address& from, const Address& to, NetDevice::PacketType type);
    /// Runs `call`, a call into the core that gives an Outcome, and carries
    /// the outcome out. With `data`, the data decisions are about that packet
    /// and `header` is its DataHeader, which the call may change.
    template <class Call>
    void Handle(Call call, Data* data = nullptr, core::DataHeader* header = nullptr);
    /// Carries out `o`; `life` is m_life from before the call that gave it. If
    /// the node went down since, `o` is refused and `data` dropped.
    void Process(const core::Outcome& o, uint32_t life, Data* data, core::DataHeader* header);
    void SendAnt(const swarm::core::RouteDecision<::hopnet::core::Ant>& d);
    void SendData(const Data& data, const core::DataHeader& header, Ipv4Address next);
    void DropData(const Data& data);
    void Hold(const Data& data, const core::DataHeader& header);
    void Resume(swarm::core::NodeAddress dest);
    void Discard(swarm::core::NodeAddress dest);
    /// Takes the held packets whose header `match` accepts out of the queue,
    /// oldest first.
    template <typename Match> std::vector<Held> TakeHeld(Match match);
    void DropOldest();
    void PurgeWaiting();
    /// With Config::purgeHeldOnExpiry (#305): a timer for the oldest held
    /// packet's expiry, unless one is set; it purges and sets the next.
    void ArmPurge();

    std::unique_ptr<core::IntraZone> m_intra;
    std::unique_ptr<core::InterZone> m_inter;
    std::deque<Held> m_waiting;
    /// The purge timer (kNoTimer: none is set) and when it fires.
    swarm::core::TimerHandle m_purgeTimer = swarm::core::kNoTimer;
    Time m_purgeDue;
    /// The timer of each running local repair, by its id: at most
    /// Config::interRtCapacity, as the core's repairs.
    std::map<uint64_t, swarm::core::TimerHandle> m_repairTimers;
    /// How many times the node went down (ClearState).
    uint32_t m_life = 0;
    /// The last ant and data header received, kept for the storage of their
    /// Path and route (#86). A receive moves it out and, once handled, back, so
    /// one inside another only finds no storage to reuse.
    struct Received;
    std::unique_ptr<Received> m_received;
    /// The calls into the core that are running (InCore), and how many resets
    /// of it are due or running: until there is none, the core takes nothing in.
    uint32_t m_coreCalls = 0;
    uint32_t m_resets = 0;
    /// Flood re-broadcasts waiting out their jitter (#306), at most
    /// Config::historyCapacity.
    std::size_t m_jitteredBroadcasts = 0;
    // The attributes, one per core::Config field a study varies; each starts
    // at core::Config{}'s value (the constructor) and DoInitialize() hands
    // them to the core. Times in seconds, as in the core.
    uint16_t m_zoneRadius;
    double m_internalAntPeriod;
    uint32_t m_allowedAntLoss;
    double m_epsilon;
    double m_evaporation;
    double m_beta;
    bool m_deterministicMath;
    double m_defaultHopTime;
    double m_routeLifetime;
    double m_discoveryRetryInterval;
    double m_repairWaitFactor;
    double m_repairTimeout;
    uint32_t m_repairBufferCapacity;
    double m_repairBufferTimeout;
    bool m_queryDetection;
    bool m_queryOverhearing;
    double m_queryProcessingDelay;
    bool m_noPheromoneIsLinkFailure;
    bool m_resumeOnZoneRoute;
    bool m_purgeHeldOnExpiry;
    double m_floodJitter;
    bool m_skipRedundantBackward;
    TracedCallback<uint8_t, bool> m_antTx;
    TracedCallback<uint8_t> m_antOverheard;
};

}  // namespace hopnet
}  // namespace ns3

#endif  // HOPNET_ROUTING_PROTOCOL_H
