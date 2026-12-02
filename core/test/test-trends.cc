// Copyright (c) 2026 Daniel Joppi (https://github.com/swarm-routing)
// SPDX-License-Identifier: MIT OR GPL-2.0-only
//
// Algorithmic trends of HOPNET's core on swarm-core's discrete-event testbench
// (core/testbench/swarm-testbench.h; #124): one IntraZone + InterZone pair per
// node over a scripted topology and an ideal MAC, ants and data both on the
// air, no simulator. A failure here is the algorithm's, not a PHY's or a
// harness's. Asserted as trends and bounds, never exact counts
// (swarm-routing/AntHocNet#155); every bound is read from Config or from the
// run itself, never a hand number.
//
//   zones        a destination inside the source's zone is reached by the
//                proactive IntraRT alone, one outside it by a discovery
//                ([W07] §4.1 vs §4.2)
//   zone table   the internal ants keep the IntraRT current as links go down
//                and come back (linkAt)
//   control      the control traffic of readings (n)-(t) stays bounded: one
//                discovery per retry interval, each ant re-broadcast once, and
//                nothing left on the air once the source stops (a partition)
//   repair       a link on the route in use breaks: §4.3's local repair at
//                the transit relay finds the destination again, delivery
//                resumes, and the source starts no discovery of its own
//   determinism  one seed and script, one digest (org rule 5)
//
// The adapter does with the core's decisions what the ns-3 adapter
// (ns3/model/hopnet-routing-protocol.cc) and test-contract.cc do: the
// internal-ant timer with its first tick at U[0, period), the repair and
// query timers, the queue of packets waiting for a route. The testbench has
// no promiscuous reception, so overhearing (#5 (s)) is not exercised here
// (hopnet-net.h's tests cover it). A plain ctest executable, as the contract
// suite: the ns-3 suite builds core/ on a swarm-core module that need not
// ship the testbench.
#include "../hopnet-ant.h"
#include "../hopnet-config.h"
#include "../hopnet-data.h"
#include "../hopnet-interzone.h"
#include "../hopnet-intrazone.h"
#include "testbench/swarm-testbench.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <memory>
#include <optional>
#include <set>
#include <utility>
#include <vector>

namespace {

namespace tb = swarm::core::testbench;
using namespace hopnet::core;
using swarm::core::RouteAction;
using swarm::core::Time;

/// One frame on the testbench's air: an ant, or a data packet's header.
struct Frame {
    std::optional<Ant> ant;
    std::optional<DataHeader> data;
};

/// The kind byte for the counters and the trace: an ant's wire type in the
/// high nibble and its source (the node that originated it; every scene here
/// has at most 16 nodes) in the low one; data is kData.
constexpr std::uint8_t kData = 0xFF;
std::uint8_t kindOf(const Frame& f) {
    if (!f.ant) return kData;
    return static_cast<std::uint8_t>((static_cast<unsigned>(f.ant->type) << 4) |
                                     (static_cast<unsigned>(f.ant->source) & 0x0Fu));
}
AntType typeOf(std::uint8_t kind) {
    return static_cast<AntType>(kind >> 4);
}
NodeAddress originOf(std::uint8_t kind) {
    return static_cast<NodeAddress>(kind & 0x0Fu);
}

/// A link-state port with no sample: the edge time is Config::defaultHopTime.
struct NoLinkState : swarm::core::ILinkState {
    int macQueueLength(NodeAddress /*nextHop*/) const override { return 0; }
    Time macServiceTime(NodeAddress /*nextHop*/) const override { return 0.0; }
};

const Config kConfig{};

/// Node 0 sends one data packet to `dest` every `period` s in [start, stop).
struct Traffic {
    NodeAddress dest = kInvalidAddress;
    Time start = 0.0;
    Time stop = 0.0;
    Time period = 0.25;
};

class HopnetNode : public tb::INodeAdapter<Frame> {
public:
    HopnetNode(tb::NodePorts<Frame>& p, const Traffic& traffic)
        : p_(p), intra_(kConfig, p.address(), p.clock(), noLink_, p.rng()),
          inter_(kConfig, intra_, p.clock()), traffic_(traffic) {}

    void start() override {
        // The first internal ant at U[0, period), as the ns-3 adapter.
        const double draw = p_.rng().uniform();
        p_.timers().schedule(draw * kConfig.internalAntPeriod, [this] { tick(); });
        if (p_.address() == 0 && traffic_.dest != kInvalidAddress)
            p_.timers().schedule(traffic_.start, [this] { send(); });
    }
    void receive(NodeAddress from, const Frame& f) override {
        if (f.ant) {
            process(inter_.onReceive(*f.ant, from), nullptr);
        } else if (f.data) {
            DataHeader h = *f.data;
            process(inter_.routeData(h, from), &h);
        }
    }
    void undelivered(NodeAddress to, const Frame& f) override {
        ++macFailures;
        if (f.data) {  // the MAC's retry limit ([W07] §4.3)
            DataHeader h = *f.data;
            process(inter_.onDataSendFailure(h, to), &h);
        } else {
            intra_.onLinkFailure(to);
        }
    }

    const IntraZone& intra() const { return intra_; }
    const InterZone& inter() const { return inter_; }
    std::uint64_t sentData = 0;   ///< data packets this node's transport handed to the core
    std::uint64_t delivered = 0;  ///< data packets that reached this node, their destination
    Time firstDelivery = -1.0;
    Time lastDelivery = -1.0;
    std::uint64_t macFailures = 0;
    std::uint64_t repairsStarted = 0;
    NodeAddress lastDataHop = kInvalidAddress;  ///< where this node last sent a data packet

private:
    struct Held {
        DataHeader header;
        Time since;
    };

    void send() {
        const Time now = p_.clock().now();
        if (now >= traffic_.stop) return;
        DataHeader h{.source = p_.address(), .destination = traffic_.dest};
        ++sentData;
        process(inter_.routeData(h, kInvalidAddress), &h);
        p_.timers().schedule(traffic_.period, [this] { send(); });
    }
    void tick() {
        sendAnt(intra_.onInternalAntTimer());
        purge();
        p_.timers().schedule(kConfig.internalAntPeriod, [this] { tick(); });
    }
    void sendAnt(const Decision& d) {
        if (!d.message) return;
        if (d.action == RouteAction::Broadcast) p_.broadcast(Frame{*d.message, std::nullopt});
        if (d.action == RouteAction::Unicast)
            p_.unicast(d.nextHop, Frame{*d.message, std::nullopt});
    }
    void process(const Outcome& o, DataHeader* h) {
        bool handled = false;  // a call decides once about the packet in hand
        for (const Decision& d : o.decisions) {
            switch (d.action) {
            case RouteAction::Broadcast:
                sendAnt(d);
                break;
            case RouteAction::Unicast:
                if (d.message) {
                    sendAnt(d);
                } else if (h && !handled) {
                    lastDataHop = d.nextHop;
                    p_.unicast(d.nextHop, Frame{std::nullopt, *h});
                    handled = true;
                }
                break;
            case RouteAction::Deliver:
                if (h && !d.message && !handled) {
                    handled = true;
                    ++delivered;
                    lastDelivery = p_.clock().now();
                    if (firstDelivery < 0.0) firstDelivery = lastDelivery;
                }
                break;
            case RouteAction::Drop:
                if (h && !d.message) handled = true;
                break;
            case RouteAction::Queue:
                if (h && !handled) {
                    hold(*h);
                    handled = true;
                }
                break;
            case RouteAction::DiscardPending:
                std::erase_if(waiting_,
                              [&](const Held& w) { return w.header.destination == d.nextHop; });
                break;
            default:
                break;
            }
        }
        if (o.repairFor != kInvalidAddress) {
            ++repairsStarted;
            const NodeAddress dest = o.repairFor;
            p_.timers().schedule(o.repairWait,
                                 [this, dest] { process(inter_.onRepairTimeout(dest), nullptr); });
        }
        if (o.querySource != kInvalidAddress) {  // #5 (t)
            const NodeAddress source = o.querySource;
            const std::uint32_t seq = o.querySeq;
            p_.timers().schedule(o.queryWait, [this, source, seq] {
                process(inter_.onQueryDelay(source, seq), nullptr);
            });
        }
        if (o.routeReady != kInvalidAddress) resume(o.routeReady);
    }
    // Config::repairBufferCapacity packets, each at most repairBufferTimeout.
    void hold(const DataHeader& h) {
        purge();
        if (waiting_.size() >= std::max<std::size_t>(kConfig.repairBufferCapacity, 1))
            waiting_.pop_front();
        waiting_.push_back({h, p_.clock().now()});
    }
    void resume(NodeAddress dest) {
        purge();
        std::vector<DataHeader> ready;
        std::erase_if(waiting_, [&](const Held& w) {
            if (w.header.destination != dest) return false;
            ready.push_back(w.header);
            return true;
        });
        for (DataHeader& r : ready)
            process(inter_.resume(r), &r);
    }
    void purge() {
        const Time now = p_.clock().now();
        while (!waiting_.empty() && now - waiting_.front().since > kConfig.repairBufferTimeout)
            waiting_.pop_front();
    }

    tb::NodePorts<Frame>& p_;
    NoLinkState noLink_;
    IntraZone intra_;
    InterZone inter_;
    Traffic traffic_;
    std::deque<Held> waiting_;
};

int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) {
        ++failures;
        std::printf("FAIL  %s\n", what);
    }
}

using Net = tb::Network<Frame>;

std::unique_ptr<Net> makeNetwork(tb::Topology topology, std::uint64_t seed,
                                 const Traffic& traffic) {
    auto net = std::make_unique<Net>(std::move(topology), tb::NetworkConfig{.seed = seed}, kindOf);
    net->install(
        [traffic](tb::NodePorts<Frame>& p) { return std::make_unique<HopnetNode>(p, traffic); });
    return net;
}

HopnetNode& node(Net& net, NodeAddress a) {
    return net.nodeAs<HopnetNode>(a);
}

constexpr NodeAddress kAny = kInvalidAddress;

/// Ants of `type` sent (a broadcast counts once) in (after, until], by `from`
/// (kAny: every node), originated by `origin` (kAny: any).
std::uint64_t antsSent(const Net& net, AntType type, Time after, Time until,
                       NodeAddress from = kAny, NodeAddress origin = kAny) {
    std::uint64_t n = 0;
    for (const tb::TraceRecord& r : net.trace()) {
        const bool send =
            r.event == tb::TraceEvent::Broadcast || r.event == tb::TraceEvent::Unicast;
        n += send && r.kind != kData && typeOf(r.kind) == type && r.t > after && r.t <= until &&
             (from == kAny || r.from == from) && (origin == kAny || originOf(r.kind) == origin);
    }
    return n;
}

/// The time of the last ant of `type` sent by anyone, -1 without one.
Time lastAnt(const Net& net, AntType type) {
    Time t = -1.0;
    for (const tb::TraceRecord& r : net.trace()) {
        const bool send =
            r.event == tb::TraceEvent::Broadcast || r.event == tb::TraceEvent::Unicast;
        if (send && r.kind != kData && typeOf(r.kind) == type) t = r.t;
    }
    return t;
}

/// The times node `origin` started a discovery: the instants it sent external
/// forward ants of its own (one bordercast sends one per peripheral node, all
/// at once).
std::vector<Time> discoveries(const Net& net, NodeAddress origin) {
    std::vector<Time> out;
    for (const tb::TraceRecord& r : net.trace()) {
        if (r.event == tb::TraceEvent::Unicast && r.kind != kData && r.from == origin &&
            typeOf(r.kind) == AntType::ExternalForward && originOf(r.kind) == origin &&
            (out.empty() || out.back() != r.t))
            out.push_back(r.t);
    }
    return out;
}

bool inZone(Net& net, NodeAddress at, NodeAddress member) {
    const std::vector<NodeAddress> z = node(net, at).intra().table().zone();
    return std::find(z.begin(), z.end(), member) != z.end();
}

// Every internal ant has had its round trip: each node has sent at least one
// (the first tick is at U[0, period)) and the backward ants are back (a few
// macDelay later), so every node knows its zone.
const Time kZonesKnown = 2 * kConfig.internalAntPeriod;
// The bench's one-hop delay.
const Time kMacDelay = tb::NetworkConfig{}.macDelay;

// Inside vs outside the zone, on the 6-node line (zone radius 2): node 0 sends
// four packets a second for 10 s to node 2 (in its zone) or to node 5 (out).
// - Inside: the IntraRT that the internal ants keep alone carries every
//   packet; no external ant is sent anywhere ([W07] §4.1).
// - Outside: the first packet starts a discovery ([W07] §4.2); the packets
//   wait in the queue and resume on its backward ant, so every one arrives.
//   Each packet refreshes the InterRT record (Config::routeLifetime is longer
//   than the send period), so one discovery serves the whole flow.
// - The discovery is the price of leaving the zone: the first inter-zone
//   delivery comes later than the first intra-zone one.
void zonesTrend(std::uint64_t seed) {
    const Traffic intraFlow{2, kZonesKnown, kZonesKnown + 10.0, 0.25};
    const Traffic interFlow{5, kZonesKnown, kZonesKnown + 10.0, 0.25};
    auto intra = makeNetwork(tb::Topology::line(6), seed, intraFlow);
    auto inter = makeNetwork(tb::Topology::line(6), seed, interFlow);
    intra->run(intraFlow.stop + 1.0);
    inter->run(interFlow.stop + 1.0);
    check(node(*intra, 0).sentData > 0, "zones: the source sent");
    check(node(*intra, 2).delivered == node(*intra, 0).sentData,
          "zones: inside the zone every packet arrives");
    check(antsSent(*intra, AntType::ExternalForward, -1.0, intraFlow.stop + 1.0) == 0,
          "zones: inside the zone no external ant is sent");
    check(discoveries(*inter, 0).size() == 1,
          "zones: outside the zone one discovery serves the flow");
    check(node(*inter, 5).delivered == node(*inter, 0).sentData,
          "zones: outside the zone every packet arrives, the first ones after the discovery");
    check(node(*inter, 5).firstDelivery > node(*intra, 2).firstDelivery,
          "zones: the discovery delays the first inter-zone delivery");
}

// The IntraRT follows the links (the internal ants, [W07] §4.1, and the stale
// cells' purge, #93). On the line, node 0 reaches node 2 through node 1; the
// link 1-2 goes down at tDown and comes back at tUp, while node 0 sends to 2.
// - Down: no ant refreshes node 0's cell for 2 any more, so it is gone once
//   Config::neighbourTimeout() has passed and the next tick has purged it
//   (tDown + neighbourTimeout + internalAntPeriod).
// - Up: node 2's next internal ant (within a period) reaches node 0 again, so
//   by tUp + 2 periods node 2 is back in node 0's zone, and the flow resumes.
void zoneTableTrend(std::uint64_t seed) {
    const Time period = kConfig.internalAntPeriod;
    const Time tDown = 5 * period;
    const Time gone = tDown + kConfig.neighbourTimeout() + period;
    const Time tUp = gone + period;
    const Traffic flow{2, kZonesKnown, tUp + 5 * period, 0.25};
    auto net = makeNetwork(tb::Topology::line(6), seed, flow);
    net->linkAt(tDown, 1, 2, false);
    net->linkAt(tUp, 1, 2, true);
    net->run(tDown - kMacDelay);
    check(inZone(*net, 0, 2), "zone table: node 2 in node 0's zone before the break");
    net->run(gone);
    check(!inZone(*net, 0, 2), "zone table: node 2 leaves node 0's zone after the break");
    net->run(tUp + 2 * period);
    check(inZone(*net, 0, 2), "zone table: node 2 back in node 0's zone after the link returns");
    net->run(flow.stop + 1.0);
    check(node(*net, 2).lastDelivery >= flow.stop - flow.period,
          "zone table: the flow reaches node 2 again to its end");
}

// Control traffic stays bounded on a partition (readings (n)-(t), ADR-0002).
// The 6-node line with link 2-3 down for the whole run: node 0 sends four
// packets a second for 10 s to node 5, which it can never reach.
// - Discoveries: at most one per Config::discoveryRetryInterval (o), so at
//   most (stop - start) / interval + 1 of them, and none closer than the
//   interval.
// - A discovery's ants die out: each bordercaster handles a query once
//   (detection (q)) after at most queryProcessingDelay (t), and relays it over
//   at most N hops, so no external forward ant is on the air later than
//   N x (queryProcessingDelay + N x macDelay) after the last discovery.
// - Internal ants: each node originates one per Config::internalAntPeriod (n),
//   and each node re-broadcasts a given ant at most once, so at most N x the
//   originations are broadcast in all.
void controlBoundedTrend(std::uint64_t seed) {
    constexpr NodeAddress kN = 6;
    const Traffic flow{5, kZonesKnown, kZonesKnown + 10.0, 0.25};
    const Time end = flow.stop + 5 * kConfig.discoveryRetryInterval;
    tb::Topology t = tb::Topology::line(kN);
    t.disconnect(2, 3);
    auto net = makeNetwork(std::move(t), seed, flow);
    net->run(end);
    check(net->traceDropped() == 0, "control: the trace kept every record");
    check(node(*net, 5).delivered == 0, "control: nothing crosses the partition");

    const std::vector<Time> d = discoveries(*net, 0);
    const Time retry = kConfig.discoveryRetryInterval;
    check(!d.empty(), "control: the source tried to discover");
    check(d.size() <= static_cast<std::size_t>((flow.stop - flow.start) / retry) + 1,
          "control: at most one discovery per retry interval");
    bool spaced = true;
    for (std::size_t i = 1; i < d.size(); ++i)
        spaced = spaced && d[i] - d[i - 1] >= retry;
    check(spaced, "control: no two discoveries closer than the retry interval");
    const Time dieOut = kN * (kConfig.queryProcessingDelay + kN * kMacDelay);
    check(!d.empty() && lastAnt(*net, AntType::ExternalForward) <= d.back() + dieOut,
          "control: no external ant on the air once the last discovery has died out");

    std::uint64_t originated = 0;
    const auto ticks = static_cast<std::uint64_t>(end / kConfig.internalAntPeriod) + 1;
    bool perNode = true;
    for (NodeAddress a = 0; a < kN; ++a) {
        const std::uint64_t own = antsSent(*net, AntType::InternalForward, -1.0, end, a, a);
        perNode = perNode && own > 0 && own <= ticks;
        originated += own;
    }
    check(perNode, "control: each node originates one internal ant per period");
    check(antsSent(*net, AntType::InternalForward, -1.0, end) <= kN * originated,
          "control: each internal ant is re-broadcast at most once per node");
}

// §4.3's local repair (readings (i)-(m)). The ring 0-1-...-7-0, node 0 sending
// four packets a second to node 4 (outside its zone, two ways round). At
// tBreak the last link of the route in use goes down (which way the discovery
// settled depends on the seed, so the route is read, not assumed). The relay
// before node 4 is a transit relay with no other neighbour holding pheromone
// toward 4, so the next packet's MAC failure starts a repair there (m): its
// own external forward ant finds node 4 the other way round, the buffered
// packets go on, and a notification ant tells the source the new route.
// - The repair is local: the source starts no discovery of its own after the
//   break, and the relay's search costs no more external forward ants than
//   the source's own discovery did before it.
// - Delivery resumes and lasts to the end of the flow; no error ant is sent.
struct RingBreak {
    NodeAddress relay = kInvalidAddress;  // the node before 4 on the route in use
    bool onRoute = false;                 // the relay was sending to 4
};
std::unique_ptr<Net> ring(std::uint64_t seed, const Traffic& flow) {
    tb::Topology t(8);
    for (NodeAddress i = 0; i < 8; ++i)
        t.connect(i, (i + 1) % 8);
    return makeNetwork(std::move(t), seed, flow);
}
const Traffic kRingFlow{4, kZonesKnown, kZonesKnown + 20.0, 0.25};
const Time kBreak = kZonesKnown + 5.0;
RingBreak breakRing(Net& net) {
    net.run(kBreak);
    RingBreak b;
    b.relay = node(net, 0).lastDataHop == 1 ? 3 : 5;
    b.onRoute = node(net, b.relay).lastDataHop == 4;
    net.setLink(b.relay, 4, false);
    return b;
}
void repairTrend(std::uint64_t seed) {
    auto net = ring(seed, kRingFlow);
    const RingBreak b = breakRing(*net);
    const std::uint64_t before = node(*net, 4).delivered;
    check(before > 0, "repair: data delivered before the break");
    check(b.onRoute, "repair: the cut link is on the route in use");
    const Time end = kRingFlow.stop + 1.0;
    net->run(end);
    check(net->undeliveredTotal() > 0, "repair: the MAC saw the broken link");
    check(node(*net, b.relay).repairsStarted > 0, "repair: the relay before the break repairs");
    const std::vector<Time> d = discoveries(*net, 0);
    check(std::none_of(d.begin(), d.end(), [](Time t) { return t > kBreak; }),
          "repair: the source starts no discovery after the break");
    const std::uint64_t search = antsSent(*net, AntType::ExternalForward, -1.0, kBreak, kAny, 0);
    const std::uint64_t repair =
        antsSent(*net, AntType::ExternalForward, kBreak, end, kAny, b.relay);
    check(repair > 0 && repair <= search,
          "repair: the repair costs no more external ants than the source's discovery");
    check(antsSent(*net, AntType::Notification, kBreak, end) > 0,
          "repair: a notification ant tells the source");
    check(antsSent(*net, AntType::Error, kBreak, end) == 0, "repair: no error ant");
    check(node(*net, 4).delivered > before, "repair: delivery resumes after the break");
    check(node(*net, 4).lastDelivery >= kRingFlow.stop - kRingFlow.period,
          "repair: delivery lasts to the end of the flow");
}

std::uint64_t ringDigest(std::uint64_t seed) {
    auto net = ring(seed, kRingFlow);
    (void)breakRing(*net);
    net->run(kRingFlow.stop + 1.0);
    return net->digest();
}

// One seed and script, one digest (org rule 5); the digest sees the seed.
void determinism() {
    const std::uint64_t firstRun = ringDigest(1);
    const std::uint64_t secondRun = ringDigest(1);
    const std::uint64_t otherSeed = ringDigest(2);
    check(firstRun == secondRun, "determinism: one seed and script, one digest");
    check(firstRun != otherSeed, "determinism: another seed, another digest");
}

}  // namespace

int main() {
    // Each trend on a few seeds: the internal ants' phases and the
    // query-processing delays differ, the trend must not.
    for (std::uint64_t seed = 1; seed <= 5; ++seed) {
        zonesTrend(seed);
        zoneTableTrend(seed);
        controlBoundedTrend(seed);
        repairTrend(seed);
    }
    determinism();
    std::printf("%s: %d failure(s)\n", failures == 0 ? "ok" : "FAIL", failures);
    return failures == 0 ? 0 : 1;
}
