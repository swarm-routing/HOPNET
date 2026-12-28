// Copyright (c) 2026 Daniel Joppi (https://github.com/swarm-routing)
// SPDX-License-Identifier: GPL-2.0-only
#include "hopnet-routing-protocol.h"

#include "hopnet-header.h"
#include "hopnet-interzone.h"
#include "hopnet-intrazone.h"

#include "ns3/abort.h"
#include "ns3/boolean.h"
#include "ns3/double.h"
#include "ns3/ipv4-header.h"
#include "ns3/ipv4.h"
#include "ns3/log.h"
#include "ns3/loopback-net-device.h"
#include "ns3/node.h"
#include "ns3/simulator.h"
#include "ns3/socket.h"
#include "ns3/swarm-ns3-ports.h"
#include "ns3/udp-header.h"
#include "ns3/uinteger.h"

#include <limits>
#include <utility>
#include <vector>

namespace ns3 {
namespace hopnet {

NS_LOG_COMPONENT_DEFINE("HopnetRoutingProtocol");
NS_OBJECT_ENSURE_REGISTERED(RoutingProtocol);

namespace {

constexpr uint8_t kUdpProtocol = 17;
/// EtherType of IPv4, the frames the promiscuous handler reads. Spelled out:
/// ns-3 deprecates its protocol-number constants between releases.
constexpr uint16_t kIpv4EtherType = 0x0800;
/// core::Config's defaults, each sourced in docs/fidelity.md: every
/// attribute's default, and the bounded sizes the adapter does not expose.
/// The adapter has no constant of its own.
const core::Config kDefaults{};

using swarm::core::RouteAction;

/// True when `dst` is the subnet-directed broadcast address of one of the
/// node's interfaces (Ipv4Address::IsBroadcast knows 255.255.255.255 only).
bool SubnetBroadcast(Ptr<Ipv4> ipv4, Ipv4Address dst) {
    for (uint32_t i = 0; i < ipv4->GetNInterfaces(); ++i) {
        for (uint32_t j = 0; j < ipv4->GetNAddresses(i); ++j) {
            if (ipv4->GetAddress(i, j).GetBroadcast() == dst) return true;
        }
    }
    return false;
}

}  // namespace

struct RoutingProtocol::Received {
    core::Ant ant;
    LeadingData data;
};

TypeId RoutingProtocol::GetTypeId() {
    static TypeId tid =
        TypeId("ns3::hopnet::RoutingProtocol")
            .SetParent<SwarmRoutingBase>()
            .SetGroupName("Hopnet")
            .AddConstructor<RoutingProtocol>()
            // core::Config's fields (#94); docs/configuration.md has one row
            // per attribute.
            .AddAttribute("ZoneRadius",
                          "Zone radius in hops, also the internal forward ant's hop limit "
                          "(fidelity \"Zone radius (hops)\"). At least 1.",
                          UintegerValue(kDefaults.zoneRadius),
                          MakeUintegerAccessor(&RoutingProtocol::m_zoneRadius),
                          MakeUintegerChecker<uint16_t>(1))
            .AddAttribute("InternalAntPeriod",
                          "Period of a node's internal forward ants, seconds (fidelity "
                          "\"Internal forward ant period\"). Above 0.",
                          DoubleValue(kDefaults.internalAntPeriod),
                          MakeDoubleAccessor(&RoutingProtocol::m_internalAntPeriod),
                          MakeDoubleChecker<double>(0.0))
            .AddAttribute("AllowedAntLoss",
                          "Internal-ant periods without an ant from a neighbour before it is "
                          "dropped (fidelity Mechanisms, neighbour discovery). At least 1.",
                          UintegerValue(kDefaults.allowedAntLoss),
                          MakeUintegerAccessor(&RoutingProtocol::m_allowedAntLoss),
                          MakeUintegerChecker<uint32_t>(1, std::numeric_limits<int>::max()))
            .AddAttribute(
                "Epsilon", "Deposit scale of eqs. 4.1 and 4.3 (fidelity \"epsilon\"). Above 0.",
                DoubleValue(kDefaults.epsilon), MakeDoubleAccessor(&RoutingProtocol::m_epsilon),
                MakeDoubleChecker<double>(0.0))
            .AddAttribute("Evaporation",
                          "Evaporation rate E of eq. 4.2 (fidelity \"Evaporation rate E, this "
                          "implementation\"). In [0, 1].",
                          DoubleValue(kDefaults.evaporation),
                          MakeDoubleAccessor(&RoutingProtocol::m_evaporation),
                          MakeDoubleChecker<double>(0.0, 1.0))
            .AddAttribute("Beta",
                          "Next-hop selection exponent for ants and data (fidelity \"Next-hop "
                          "selection exponent beta\"). At least 0.",
                          DoubleValue(kDefaults.beta), MakeDoubleAccessor(&RoutingProtocol::m_beta),
                          MakeDoubleChecker<double>(0.0))
            .AddAttribute("DeterministicMath",
                          "Select next hops with swarm-core's det::selectNextHop (det::pow, the "
                          "same bits on every platform) instead of libm pow (docs/fidelity.md, "
                          "\"Deterministic math\").",
                          BooleanValue(kDefaults.deterministicMath),
                          MakeBooleanAccessor(&RoutingProtocol::m_deterministicMath),
                          MakeBooleanChecker())
            .AddAttribute("DefaultHopTime",
                          "Edge time before the first MAC sample, seconds (fidelity \"Edge time "
                          "w(v_i, v_j)\"). Above 0.",
                          DoubleValue(kDefaults.defaultHopTime),
                          MakeDoubleAccessor(&RoutingProtocol::m_defaultHopTime),
                          MakeDoubleChecker<double>(0.0))
            .AddAttribute("RouteLifetime",
                          "An InterRT record expires this long after its last use, seconds "
                          "(fidelity \"InterRT Expire time\"). Above 0.",
                          DoubleValue(kDefaults.routeLifetime),
                          MakeDoubleAccessor(&RoutingProtocol::m_routeLifetime),
                          MakeDoubleChecker<double>(0.0))
            .AddAttribute("DiscoveryRetryInterval",
                          "At most one route discovery per destination per this many seconds "
                          "(fidelity \"Route-discovery retry policy at the source\"). At least 0.",
                          DoubleValue(kDefaults.discoveryRetryInterval),
                          MakeDoubleAccessor(&RoutingProtocol::m_discoveryRetryInterval),
                          MakeDoubleChecker<double>(0.0))
            .AddAttribute("RepairWaitFactor",
                          "A local repair waits this many times the lost path's estimated delay "
                          "for the backward ant (fidelity \"Local-repair wait\"). Above 0.",
                          DoubleValue(kDefaults.repairWaitFactor),
                          MakeDoubleAccessor(&RoutingProtocol::m_repairWaitFactor),
                          MakeDoubleChecker<double>(0.0))
            .AddAttribute("RepairTimeout",
                          "A local repair's wait with no delay estimate, seconds (fidelity "
                          "\"Local-repair wait\"). Above 0.",
                          DoubleValue(kDefaults.repairTimeout),
                          MakeDoubleAccessor(&RoutingProtocol::m_repairTimeout),
                          MakeDoubleChecker<double>(0.0))
            .AddAttribute("RepairBufferCapacity",
                          "Data packets held while a route is found or repaired (fidelity "
                          "\"Local-repair buffer\"). At least 1.",
                          UintegerValue(kDefaults.repairBufferCapacity),
                          MakeUintegerAccessor(&RoutingProtocol::m_repairBufferCapacity),
                          MakeUintegerChecker<uint32_t>(1))
            .AddAttribute("RepairBufferTimeout",
                          "A held data packet is dropped after this many seconds (fidelity "
                          "\"Local-repair buffer\"). Above 0.",
                          DoubleValue(kDefaults.repairBufferTimeout),
                          MakeDoubleAccessor(&RoutingProtocol::m_repairBufferTimeout),
                          MakeDoubleChecker<double>(0.0))
            .AddAttribute("QueryDetection",
                          "ZRP's query detection and early termination on route discovery (#5 "
                          "(q); fidelity \"Query control\"); false = the skip rule (b) alone.",
                          BooleanValue(kDefaults.queryDetection),
                          MakeBooleanAccessor(&RoutingProtocol::m_queryDetection),
                          MakeBooleanChecker())
            .AddAttribute("QueryOverhearing",
                          "Query detection by overhearing, ZRP's QD2 (#5 (s)); acts only with "
                          "QueryDetection on.",
                          BooleanValue(kDefaults.queryOverhearing),
                          MakeBooleanAccessor(&RoutingProtocol::m_queryOverhearing),
                          MakeBooleanChecker())
            .AddAttribute("QueryProcessingDelay",
                          "A bordercast waits U[0, this) seconds first (#5 (t); fidelity "
                          "\"Query-processing delay\"). At least 0; 0 = at once.",
                          DoubleValue(kDefaults.queryProcessingDelay),
                          MakeDoubleAccessor(&RoutingProtocol::m_queryProcessingDelay),
                          MakeDoubleChecker<double>(0.0))
            .AddAttribute("NoPheromoneIsLinkFailure",
                          "Inter-zone data with no pheromone toward its next Path node is handled "
                          "as a failed transmission (#5 (r)); false = the drop of [W07] p. 34.",
                          BooleanValue(kDefaults.noPheromoneIsLinkFailure),
                          MakeBooleanAccessor(&RoutingProtocol::m_noPheromoneIsLinkFailure),
                          MakeBooleanChecker())
            .AddAttribute("ResumeOnZoneRoute",
                          "Held data is re-offered when an internal ant brings its destination "
                          "into the IntraRT (#304; fidelity \"Held data when the destination "
                          "enters the zone\"); false = only on an InterRT route.",
                          BooleanValue(kDefaults.resumeOnZoneRoute),
                          MakeBooleanAccessor(&RoutingProtocol::m_resumeOnZoneRoute),
                          MakeBooleanChecker())
            .AddAttribute("PurgeHeldOnExpiry",
                          "A held data packet is dropped when its RepairBufferTimeout expires, "
                          "by a timer (#305; fidelity \"Local-repair buffer\"); false = at the "
                          "next Hold, Resume or internal-ant tick after it.",
                          BooleanValue(kDefaults.purgeHeldOnExpiry),
                          MakeBooleanAccessor(&RoutingProtocol::m_purgeHeldOnExpiry),
                          MakeBooleanChecker())
            .AddAttribute("FloodJitter",
                          "A re-broadcast internal forward ant waits U[0, this) seconds first "
                          "(#306; fidelity \"Flood jitter\"). At least 0; 0 = at once.",
                          DoubleValue(kDefaults.floodJitter),
                          MakeDoubleAccessor(&RoutingProtocol::m_floodJitter),
                          MakeDoubleChecker<double>(0.0))
            .AddAttribute("SkipRedundantBackward",
                          "A node does not answer an internal forward ant whose source already "
                          "has it by a re-broadcast of its own ant, and eq. 4.2 spares a "
                          "neighbour's direct cell (#306; fidelity \"Skipped backward ants\"). "
                          "Meant to run with FloodJitter; false = every ant is answered.",
                          BooleanValue(kDefaults.skipRedundantBackward),
                          MakeBooleanAccessor(&RoutingProtocol::m_skipRedundantBackward),
                          MakeBooleanChecker())
            .AddTraceSource("AntTx",
                            "An ant this node sends (core::AntType byte, broadcast), fired just "
                            "before the send: a sink that takes the node down here stops it.",
                            MakeTraceSourceAccessor(&RoutingProtocol::m_antTx),
                            "ns3::hopnet::RoutingProtocol::AntTxCallback")
            .AddTraceSource("AntOverheard",
                            "An ant this node overheard, addressed to another node "
                            "(core::AntType byte).",
                            MakeTraceSourceAccessor(&RoutingProtocol::m_antOverheard),
                            "ns3::hopnet::RoutingProtocol::AntOverheardCallback");
    // The ant kinds' names for the observer's ControlTx/ControlRx readers
    // (#40), registered once with the TypeId: a table set later through
    // SwarmRoutingHelper::SetKindNames replaces it and is not reset here.
    [[maybe_unused]] static const bool kindNames = [] {
        SwarmRoutingBase::SetKindNames(tid, core::kindNames());
        return true;
    }();
    return tid;
}

RoutingProtocol::RoutingProtocol()
    : m_zoneRadius(static_cast<uint16_t>(kDefaults.zoneRadius)),
      m_internalAntPeriod(kDefaults.internalAntPeriod),
      m_allowedAntLoss(static_cast<uint32_t>(kDefaults.allowedAntLoss)),
      m_epsilon(kDefaults.epsilon), m_evaporation(kDefaults.evaporation), m_beta(kDefaults.beta),
      m_deterministicMath(kDefaults.deterministicMath), m_defaultHopTime(kDefaults.defaultHopTime),
      m_routeLifetime(kDefaults.routeLifetime),
      m_discoveryRetryInterval(kDefaults.discoveryRetryInterval),
      m_repairWaitFactor(kDefaults.repairWaitFactor), m_repairTimeout(kDefaults.repairTimeout),
      m_repairBufferCapacity(static_cast<uint32_t>(kDefaults.repairBufferCapacity)),
      m_repairBufferTimeout(kDefaults.repairBufferTimeout),
      m_queryDetection(kDefaults.queryDetection), m_queryOverhearing(kDefaults.queryOverhearing),
      m_queryProcessingDelay(kDefaults.queryProcessingDelay),
      m_noPheromoneIsLinkFailure(kDefaults.noPheromoneIsLinkFailure),
      m_resumeOnZoneRoute(kDefaults.resumeOnZoneRoute),
      m_purgeHeldOnExpiry(kDefaults.purgeHeldOnExpiry), m_floodJitter(kDefaults.floodJitter),
      m_skipRedundantBackward(kDefaults.skipRedundantBackward) {
    m_received = std::make_unique<Received>();
}

core::Config RoutingProtocol::CoreConfig() const {
    // The checkers hold the inclusive bounds; what a checker cannot say (a
    // value that must be above 0) is refused here, before the core runs.
    // The internal-ant timer reschedules itself: a period that rounds to no
    // simulator time would loop at one instant.
    NS_ABORT_MSG_UNLESS(Seconds(m_internalAntPeriod).IsStrictlyPositive(),
                        "hopnet: InternalAntPeriod must be above 0 at the simulator's time "
                        "resolution");
    NS_ABORT_MSG_UNLESS(m_epsilon > 0.0, "hopnet: Epsilon must be above 0");
    NS_ABORT_MSG_UNLESS(m_defaultHopTime > 0.0, "hopnet: DefaultHopTime must be above 0");
    NS_ABORT_MSG_UNLESS(m_routeLifetime > 0.0, "hopnet: RouteLifetime must be above 0");
    NS_ABORT_MSG_UNLESS(m_repairWaitFactor > 0.0, "hopnet: RepairWaitFactor must be above 0");
    NS_ABORT_MSG_UNLESS(m_repairTimeout > 0.0, "hopnet: RepairTimeout must be above 0");
    NS_ABORT_MSG_UNLESS(m_repairBufferTimeout > 0.0, "hopnet: RepairBufferTimeout must be above 0");
    core::Config c = kDefaults;
    c.zoneRadius = m_zoneRadius;
    c.internalAntPeriod = m_internalAntPeriod;
    c.allowedAntLoss = static_cast<int>(m_allowedAntLoss);
    c.epsilon = m_epsilon;
    c.evaporation = m_evaporation;
    c.beta = m_beta;
    c.deterministicMath = m_deterministicMath;
    c.defaultHopTime = m_defaultHopTime;
    c.routeLifetime = m_routeLifetime;
    c.discoveryRetryInterval = m_discoveryRetryInterval;
    c.repairWaitFactor = m_repairWaitFactor;
    c.repairTimeout = m_repairTimeout;
    c.repairBufferCapacity = m_repairBufferCapacity;
    c.repairBufferTimeout = m_repairBufferTimeout;
    c.queryDetection = m_queryDetection;
    c.queryOverhearing = m_queryOverhearing;
    c.queryProcessingDelay = m_queryProcessingDelay;
    c.noPheromoneIsLinkFailure = m_noPheromoneIsLinkFailure;
    c.resumeOnZoneRoute = m_resumeOnZoneRoute;
    c.purgeHeldOnExpiry = m_purgeHeldOnExpiry;
    c.floodJitter = m_floodJitter;
    c.skipRedundantBackward = m_skipRedundantBackward;
    return c;
}

RoutingProtocol::~RoutingProtocol() = default;

void RoutingProtocol::DoInitialize() {
    // The interfaces are up by now (addresses are assigned before the
    // simulation starts), so the node's address is known.
    const swarm::core::NodeAddress self = ToNodeAddress(MainAddress());
    const core::Config config = CoreConfig();
    m_intra =
        std::make_unique<core::IntraZone>(config, self, Clock(), LinkState(), Rng(), &Observer());
    m_inter = std::make_unique<core::InterZone>(config, *m_intra, Clock(), &Observer());
    if (!IsDown()) ScheduleFirstInternalAnt();  // down already: DoNodeStart does
    // Query detection by overhearing (#5 (s)): frames addressed to other
    // nodes, on every device but the loopback, as Termite's adapter does.
    if (config.queryDetection && config.queryOverhearing) {
        if (Ptr<Node> node = GetObject<Node>()) {
            for (uint32_t i = 0; i < node->GetNDevices(); ++i) {
                Ptr<NetDevice> dev = node->GetDevice(i);
                if (DynamicCast<LoopbackNetDevice>(dev)) continue;
                node->RegisterProtocolHandler(MakeCallback(&RoutingProtocol::Overhear, this),
                                              kIpv4EtherType, dev, true);
            }
        }
    }
    SwarmRoutingBase::DoInitialize();
}

void RoutingProtocol::DoDispose() {
    // The base cancels the pending timers first; then the cores go.
    SwarmRoutingBase::DoDispose();
    m_waiting.clear();
    m_inter.reset();
    m_intra.reset();
}

void RoutingProtocol::DoNodeShutdown() {
    ClearState();  // [W07] has no leaving control: nothing to send first
}

void RoutingProtocol::DoNodeCrash() {
    ClearState();
}

void RoutingProtocol::DoNodeStart() {
    if (m_intra) ScheduleFirstInternalAnt();
}

void RoutingProtocol::ClearState() {
    // The base cancels every timer right after this (GoDown), so what counts
    // or flags a pending one starts over, and a tick under way is the last of
    // its chain (InternalAntTick).
    ++m_life;
    m_purgeTimer = swarm::core::kNoTimer;
    m_repairTimers.clear();
    m_jitteredBroadcasts = 0;
    std::deque<Held> held;
    held.swap(m_waiting);
    for (const Held& h : held)
        DropData(h.data);
    ++m_resets;
    if (m_coreCalls == 0) ResetCore();  // else InCore does, once the call is over
}

void RoutingProtocol::ResetCore() {
    // Resetting reports each route it removes, inside a core call as any other:
    // a sink that takes the node down there makes one more reset due.
    // Each counts as pending until it is over.
    for (; m_resets > 0; --m_resets) {
        if (!m_inter) continue;
        ++m_coreCalls;
        m_inter->reset();
        --m_coreCalls;
    }
}

template <class Call> auto RoutingProtocol::InCore(Call call) {
    ++m_coreCalls;
    auto result = call();
    if (--m_coreCalls == 0) ResetCore();
    return result;
}

void RoutingProtocol::ScheduleFirstInternalAnt() {
    // At U[0, period) (fidelity, "First internal ant"), drawn into a named
    // local from the seeded stream (org rule 5).
    const double draw = Rng().uniform();
    Timers().schedule(draw * m_intra->config().internalAntPeriod, [this] { InternalAntTick(); });
}

uint32_t RoutingProtocol::IntraRtCells() const {
    return m_intra ? static_cast<uint32_t>(m_intra->table().size()) : 0;
}

bool RoutingProtocol::CoreDeterministicMath() const {
    return m_intra && m_intra->config().deterministicMath;
}

uint32_t RoutingProtocol::InterRtRecords() const {
    return m_inter ? static_cast<uint32_t>(m_inter->table().size()) : 0;
}

uint32_t RoutingProtocol::QueriesDetected() const {
    return m_inter ? static_cast<uint32_t>(m_inter->detections()) : 0;
}

void RoutingProtocol::InternalAntTick() {
    if (!m_intra) return;
    // Each step runs callbacks (the core's traces, AntTx, a dropped packet's
    // error callback): one that takes the node down ends this chain, and
    // DoNodeStart begins the next one.
    const uint32_t life = m_life;
    const auto ant = InCore([&] { return m_intra->onInternalAntTimer(); });
    if (life != m_life) return;
    SendAnt(ant);
    PurgeWaiting();
    if (life != m_life) return;
    Timers().schedule(m_intra->config().internalAntPeriod, [this] { InternalAntTick(); });
}

void RoutingProtocol::SendAnt(const swarm::core::RouteDecision<core::Ant>& d) {
    const uint32_t life = m_life;
    if (d.message && (d.action == RouteAction::Unicast || d.action == RouteAction::Broadcast)) {
        m_antTx(static_cast<uint8_t>(d.message->type), d.action == RouteAction::Broadcast);
    }
    if (life != m_life) return;  // AntTx took the node down: this ant went with it
    Execute(d, [](const core::Ant& a) { return MakeAntPacket(a); });
}

template <class Call>
void RoutingProtocol::Handle(Call call, Data* data, core::DataHeader* header) {
    if (m_resets > 0) {
        // A trace restarted the node inside a core call, and its tables are
        // still those from before: it takes nothing in until they are reset.
        if (data) DropData(*data);
        return;
    }
    const uint32_t life = m_life;
    const core::Outcome o = InCore(call);
    Process(o, life, data, header);
}

void RoutingProtocol::Process(const core::Outcome& o, uint32_t life, Data* data,
                              core::DataHeader* header) {
    if (IsDown() || life != m_life) {
        // A trace the core reports to took the node down inside the call that
        // gave `o`, and may have started it again: `o` is of the state it
        // lost. SwarmRoutingBase::ForwardData does not check for a node that
        // is down itself (swarm-routing/swarm-adapter-ns3#381).
        if (data) DropData(*data);
        return;
    }
    // By the repair's id: a trace may already have handed this node a packet
    // that started the next repair for the same destination.
    if (const auto it = m_repairTimers.find(o.repairEnded); it != m_repairTimers.end()) {
        Timers().cancel(it->second);
        m_repairTimers.erase(it);
    }
    bool handled = false;  // a call decides once about the packet in hand
    for (const auto& d : o.decisions) {
        if (life != m_life) break;
        switch (d.action) {
        case RouteAction::Broadcast:
            // The flood jitter (#306): at most historyCapacity broadcasts
            // wait; past that one goes at once (org rule 7), as a bordercast
            // past the query-processing delay's bound does.
            if (o.broadcastWait > 0.0 && m_intra &&
                m_jitteredBroadcasts < m_intra->config().historyCapacity) {
                ++m_jitteredBroadcasts;
                Timers().schedule(o.broadcastWait, [this, d] {
                    --m_jitteredBroadcasts;
                    if (m_intra) SendAnt(d);
                });
            } else {
                SendAnt(d);
            }
            break;
        case RouteAction::Unicast:
            if (d.message) {
                SendAnt(d);
            } else if (data && header && !handled) {
                SendData(*data, *header, ToIpv4Address(d.nextHop));
                handled = true;
            }
            break;
        case RouteAction::Deliver:
            if (data && !handled) {
                Ipv4Header out = data->ip;
                out.SetPayloadSize(data->payload->GetSize());
                if (!data->lcb.IsNull()) data->lcb(data->payload, out, data->iif);
                handled = true;
            }
            break;
        case RouteAction::Queue:
            if (data && header && !handled) {
                Hold(*data, *header);
                handled = true;
            }
            break;
        case RouteAction::Drop:
            // In an ant's outcome a Drop is the ant's: nothing to carry out.
            if (data && !handled && !d.message) {
                DropData(*data);
                handled = true;
            }
            break;
        case RouteAction::DiscardPending:
            Discard(d.nextHop);
            break;
        default:
            break;
        }
    }
    if (life != m_life) {
        // A callback took the node down on the way: the rest of `o` is of the
        // state it lost, and the packet in hand goes as the held ones did.
        if (data && !handled) DropData(*data);
        return;
    }
    if (o.repairFor != swarm::core::kInvalidAddress) {
        const swarm::core::NodeAddress dest = o.repairFor;
        const uint64_t id = o.repairId;
        m_repairTimers[id] = Timers().scheduleCancellable(o.repairWait, [this, dest, id] {
            m_repairTimers.erase(id);
            if (m_inter) Handle([&] { return m_inter->onRepairTimeout(dest, id); });
        });
    }
    if (o.querySource != swarm::core::kInvalidAddress) {  // #5 (t)
        const swarm::core::NodeAddress source = o.querySource;
        const uint32_t seq = o.querySeq;
        Timers().schedule(o.queryWait, [this, source, seq] {
            if (m_inter) Handle([&] { return m_inter->onQueryDelay(source, seq); });
        });
    }
    if (o.routeReady != swarm::core::kInvalidAddress) Resume(o.routeReady);
}

void RoutingProtocol::SendData(const Data& data, const core::DataHeader& header, Ipv4Address next) {
    Ptr<Packet> q = AddDataHeader(data.payload, data.ip.GetProtocol(), header);
    Ipv4Header out = data.ip;
    out.SetPayloadSize(q->GetSize());
    if (!data.ucb.IsNull()) {
        ForwardData(q, out, next, data.ucb);
    } else if (!ResendData(q, out, next)) {
        NS_LOG_DEBUG("could not resend a data packet to " << next);
    }
}

void RoutingProtocol::DropData(const Data& data) {
    if (data.ecb.IsNull()) return;
    Ipv4Header out = data.ip;
    out.SetPayloadSize(data.payload->GetSize());
    data.ecb(data.payload, out, Socket::ERROR_NOROUTETOHOST);
}

void RoutingProtocol::Hold(const Data& data, const core::DataHeader& header) {
    // Config::repairBufferCapacity packets, none sent after repairBufferTimeout
    // (fidelity, "Local-repair buffer"): the oldest go while it is full, so a
    // capacity lowered at run time holds from the next packet on.
    const uint32_t life = m_life;
    PurgeWaiting();
    while (m_waiting.size() >= std::max<std::size_t>(m_repairBufferCapacity, 1))
        DropOldest();
    if (life != m_life) {  // an error callback took the node down
        DropData(data);
        return;
    }
    m_waiting.push_back(Held{data, std::make_unique<core::DataHeader>(header), Simulator::Now()});
    ArmPurge();
}

void RoutingProtocol::ArmPurge() {
    // m_waiting is oldest first (Hold appends; Resume and Discard keep the
    // order), so the front expires first; a timer set for a packet that has
    // left the front is stale and goes. A packet is past its timeout once
    // Now() - since exceeds it (PurgeWaiting), hence one time step after (a
    // nanosecond at ns-3's default resolution; never zero at a coarser one).
    if (!m_purgeHeldOnExpiry) return;
    const Time due = m_waiting.empty()
                         ? Time()
                         : m_waiting.front().since + Seconds(m_repairBufferTimeout) + TimeStep(1);
    if (m_purgeTimer != swarm::core::kNoTimer) {
        if (due == m_purgeDue) return;
        Timers().cancel(m_purgeTimer);
        m_purgeTimer = swarm::core::kNoTimer;
    }
    if (m_waiting.empty()) return;
    m_purgeDue = due;
    m_purgeTimer = Timers().scheduleCancellable((due - Simulator::Now()).GetSeconds(), [this] {
        m_purgeTimer = swarm::core::kNoTimer;
        PurgeWaiting();
        ArmPurge();
    });
}

template <typename Match>
std::vector<RoutingProtocol::Held> RoutingProtocol::TakeHeld(Match match) {
    std::vector<Held> taken;
    for (auto it = m_waiting.begin(); it != m_waiting.end();) {
        if (match(*it->header)) {
            taken.push_back(std::move(*it));
            it = m_waiting.erase(it);
        } else {
            ++it;
        }
    }
    ArmPurge();
    return taken;
}

void RoutingProtocol::Resume(swarm::core::NodeAddress dest) {
    PurgeWaiting();
    const uint32_t life = m_life;
    for (Held& h : TakeHeld([dest](const core::DataHeader& h) { return h.destination == dest; })) {
        if (life != m_life) {  // a callback took the node down: the rest goes too
            DropData(h.data);
            continue;
        }
        if (!m_inter) return;
        Handle([&] { return m_inter->resume(*h.header); }, &h.data, h.header.get());
    }
}

void RoutingProtocol::Discard(swarm::core::NodeAddress dest) {
    if (!m_inter) return;
    // Taken out first: an error callback may take the node down (ClearState).
    for (const Held& h :
         TakeHeld([this, dest](const core::DataHeader& h) { return m_inter->discards(h, dest); }))
        DropData(h.data);
}

void RoutingProtocol::DropOldest() {
    // Out of the queue first: the error callback may take the node down, which
    // drops the queue (ClearState).
    const Held oldest = std::move(m_waiting.front());
    m_waiting.pop_front();
    DropData(oldest.data);
}

void RoutingProtocol::PurgeWaiting() {
    const Time limit = Seconds(m_repairBufferTimeout);
    while (!m_waiting.empty() && Simulator::Now() - m_waiting.front().since > limit)
        DropOldest();
}

Ipv4Address RoutingProtocol::SelectNextHop(Ipv4Address /*dst*/, Ipv4Address /*src*/,
                                           Ipv4Address /*prev*/, Ptr<const Packet> /*p*/) {
    // No next hop in RouteOutput: the transport header is added after it, and
    // the DataHeader goes in front of the transport header. The base sends
    // the packet through the loopback device to RouteInput, which originates it.
    return Ipv4Address();
}

void RoutingProtocol::StartDiscovery(Ipv4Address dst) {
    // RouteInput handles every data packet, so the base never holds one.
    DiscardDeferred(dst);
}

bool RoutingProtocol::RouteInput(Ptr<const Packet> p, const Ipv4Header& header,
                                 Ptr<const NetDevice> idev, const UnicastForwardCallback& ucb,
                                 const MulticastForwardCallback& mcb,
                                 const LocalDeliverCallback& lcb, const ErrorCallback& ecb) {
    const Ipv4Address dst = header.GetDestination();
    Ptr<Ipv4> ipv4 = idev ? idev->GetNode()->GetObject<Ipv4>() : nullptr;
    bool control = false;
    if (header.GetProtocol() == kUdpProtocol) {
        UdpHeader udp;
        // A control datagram leaves a socket bound to kHopnetPort, so both
        // its ports are; a data datagram keeps its own UDP header first. A
        // payload shorter than a UDP header is no control (and not peeked:
        // UdpHeader::Deserialize reads eight bytes regardless).
        control = p->GetSize() >= udp.GetSerializedSize() && p->PeekHeader(udp) &&
                  udp.GetSourcePort() == kHopnetPort && udp.GetDestinationPort() == kHopnetPort;
    }
    // Control packets, broadcast (limited or subnet-directed) and multicast
    // are the base's: only unicast data carries a DataHeader.
    // So is refusing every packet while the node is down.
    if (!m_inter || IsDown() || !ipv4 || control || dst.IsBroadcast() || dst.IsMulticast() ||
        SubnetBroadcast(ipv4, dst)) {
        return SwarmRoutingBase::RouteInput(p, header, idev, ucb, mcb, lcb, ecb);
    }
    const int32_t iif = ipv4->GetInterfaceForDevice(idev);
    if (DynamicCast<const LoopbackNetDevice>(idev)) {
        if (ipv4->IsDestinationAddress(dst, iif)) {
            return SwarmRoutingBase::RouteInput(p, header, idev, ucb, mcb, lcb, ecb);
        }
        // This node's own data, sent here by RouteOutput. It leaves through
        // ucb -> IpForward, which decrements the TTL for a hop no radio
        // carried: add it back (as SwarmRoutingBase does for its loopback).
        Ipv4Header own = header;
        own.SetTtl(header.GetTtl() + 1);
        core::DataHeader h;
        h.source = ToNodeAddress(MainAddress());
        h.destination = ToNodeAddress(dst);
        Data d{p, own, ucb, lcb, ecb, static_cast<uint32_t>(iif)};
        Handle([&] { return m_inter->routeData(h, swarm::core::kInvalidAddress); }, &d, &h);
        return true;
    }
    // From a neighbour: the payload carries the DataHeader.
    LeadingData lead = std::move(m_received->data);
    if (!ReadDataHeader(p, header.GetProtocol(), kDefaults.maxPathLength, lead) ||
        lead.header.destination != ToNodeAddress(dst)) {
        NS_LOG_DEBUG("no valid HOPNET data header on a data packet for " << dst);
        return false;
    }
    // Every HOPNET sender stamps the tag. Without one the packet must not pass
    // for this node's own: no previous hop is how the core knows those.
    SwarmPrevHopTag tag;
    if (!p->PeekPacketTag(tag) || tag.Get() == Ipv4Address()) {
        NS_LOG_DEBUG("no previous hop on a data packet for " << dst);
        return false;
    }
    const Ipv4Address prev = tag.Get();
    core::DataHeader& h = lead.header;
    Data d{StripDataHeader(p, header.GetProtocol(), lead.size),
           header,
           ucb,
           lcb,
           ecb,
           static_cast<uint32_t>(iif)};
    Handle([&] { return m_inter->routeData(h, ToNodeAddress(prev)); }, &d, &h);
    m_received->data = std::move(lead);
    return true;
}

void RoutingProtocol::RecvControl(Ptr<Packet> p, Ipv4Address from, Ipv4Address /*receiver*/) {
    if (!m_inter) return;
    core::Ant ant = std::move(m_received->ant);
    if (!DecodeAntPacket(p, ant)) {
        NS_LOG_DEBUG("dropped a malformed ant from " << from);
        return;
    }
    Handle([&] { return m_inter->onReceive(ant, ToNodeAddress(from)); });
    m_received->ant = std::move(ant);
}

void RoutingProtocol::Overhear(Ptr<NetDevice> /*device*/, Ptr<const Packet> frame,
                               uint16_t /*protocol*/, const Address& /*from*/,
                               const Address& /*to*/, NetDevice::PacketType type) {
    // Only frames addressed to another node: the rest arrive through the
    // control socket. Only HOPNET's ants (UDP kHopnetPort both ways); the core
    // decides what an overheard ant means.
    if (type != NetDevice::PACKET_OTHERHOST || !m_inter || IsDown() || m_resets > 0) return;
    Ptr<Packet> q = frame->Copy();
    Ipv4Header ip;
    if (q->GetSize() < ip.GetSerializedSize()) return;
    q->RemoveHeader(ip);
    if (ip.GetProtocol() != kUdpProtocol || ip.GetFragmentOffset() != 0) return;
    UdpHeader udp;
    if (q->GetSize() < udp.GetSerializedSize()) return;
    q->RemoveHeader(udp);
    if (udp.GetSourcePort() != kHopnetPort || udp.GetDestinationPort() != kHopnetPort) return;
    core::Ant ant = std::move(m_received->ant);
    if (!DecodeAntPacket(q, ant)) return;
    const uint32_t life = m_life;
    m_antOverheard(static_cast<uint8_t>(ant.type));
    if (life != m_life) return;  // the callback took the node down
    m_inter->overhear(ant);
    m_received->ant = std::move(ant);
}

void RoutingProtocol::OnLinkFailure(Ipv4Address neighbor) {
    if (!m_intra || m_resets > 0) return;
    InCore([&] {
        m_intra->onLinkFailure(ToNodeAddress(neighbor));
        return true;
    });
}

void RoutingProtocol::OnDataUndelivered(Ptr<const Packet> p, const Ipv4Header& header,
                                        Ipv4Address failedNext, Ipv4Address /*prev*/) {
    // The MAC gave the packet back at its retry limit ([W07] §4.3, fidelity
    // "How a broken link is detected"): the core re-routes it or starts a
    // local repair; a resend goes through ResendData (no stack callbacks here).
    if (!m_inter) return;
    LeadingData lead = std::move(m_received->data);
    if (!ReadDataHeader(p, header.GetProtocol(), kDefaults.maxPathLength, lead)) return;
    core::DataHeader& h = lead.header;
    Data d{StripDataHeader(p, header.GetProtocol(), lead.size), header, {}, {}, {}, 0};
    Handle([&] { return m_inter->onDataSendFailure(h, ToNodeAddress(failedNext)); }, &d, &h);
    m_received->data = std::move(lead);
}

}  // namespace hopnet
}  // namespace ns3
