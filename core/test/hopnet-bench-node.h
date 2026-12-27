// Copyright (c) 2026 Daniel Joppi (https://github.com/swarm-routing)
// SPDX-License-Identifier: MIT OR GPL-2.0-only
//
// HOPNET's adapter on swarm-core's discrete-event testbench
// (testbench/swarm-testbench.h): one IntraZone + InterZone pair per node,
// ants and data both on the air. It does with the core's decisions what the
// ns-3 adapter (ns3/model/hopnet-routing-protocol.cc) does: the internal-ant
// timer with its first tick at U[0, period), the repair and query timers, the
// queue of packets waiting for a route (Config::repairBufferCapacity packets,
// each at most Config::repairBufferTimeout). The testbench has no promiscuous
// reception, so overhearing (#5 (s)) is not exercised on it; hopnet-net.h's
// tests cover it. Shared by test-contract.cc (swarm-core's contract suite,
// #188) and test-trends.cc (the algorithmic trends, #124).
#ifndef HOPNET_CORE_TEST_BENCH_NODE_H
#define HOPNET_CORE_TEST_BENCH_NODE_H

#include "../hopnet-ant.h"
#include "../hopnet-config.h"
#include "../hopnet-data.h"
#include "../hopnet-interzone.h"
#include "../hopnet-intrazone.h"
#include "testbench/swarm-testbench.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <vector>

namespace hopnet::core::test {

namespace tb = swarm::core::testbench;
using swarm::core::RouteAction;

/// One frame on the testbench's air: an ant, or a data packet's header.
struct Frame {
    std::optional<Ant> ant;
    std::optional<DataHeader> data;
};

/// A link-state port with no sample, for a run without one: the core takes
/// its ILinkState by reference, so "no such port" is a port that knows
/// nothing (the edge time is then Config::defaultHopTime).
struct NoLinkState : swarm::core::ILinkState {
    int macQueueLength(NodeAddress /*nextHop*/) const override { return 0; }
    Time macServiceTime(NodeAddress /*nextHop*/) const override { return 0.0; }
};

/// Node `source` sends one data packet to `dest` every `period` s in
/// [start, stop); no traffic with dest = kInvalidAddress.
struct Traffic {
    NodeAddress source = 0;
    NodeAddress dest = kInvalidAddress;
    Time start = 0.0;
    Time stop = 0.0;
    Time period = 1.0;
};

class BenchNode : public tb::INodeAdapter<Frame> {
public:
    /// `linkState` and `observer` (null: none) must outlive the node.
    BenchNode(tb::NodePorts<Frame>& p, const Config& config, const Traffic& traffic,
              const swarm::core::ILinkState& linkState,
              swarm::core::IRouterObserver* observer = nullptr)
        : p_(p), config_(config), traffic_(traffic),
          intra_(config, p.address(), p.clock(), linkState, p.rng(), observer),
          inter_(config, intra_, p.clock(), observer) {}

    void start() override {
        // The first internal ant at U[0, period), as the ns-3 adapter.
        const double draw = p_.rng().uniform();
        p_.timers().schedule(draw * config_.internalAntPeriod, [this] { tick(); });
        if (p_.address() == traffic_.source && traffic_.dest != kInvalidAddress)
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

    /// A data packet from this node's transport, then the next one.
    void send() {
        if (p_.clock().now() >= traffic_.stop) return;
        DataHeader h{.source = p_.address(), .destination = traffic_.dest};
        ++sentData;
        process(inter_.routeData(h, kInvalidAddress), &h);
        p_.timers().schedule(traffic_.period, [this] { send(); });
    }
    void tick() {
        sendAnt(intra_.onInternalAntTimer());
        purge();
        p_.timers().schedule(config_.internalAntPeriod, [this] { tick(); });
    }
    void sendAnt(const Decision& d) {
        if (!d.message) return;
        if (d.action == RouteAction::Broadcast) p_.broadcast(Frame{*d.message, std::nullopt});
        if (d.action == RouteAction::Unicast)
            p_.unicast(d.nextHop, Frame{*d.message, std::nullopt});
    }
    void countDelivery() {
        ++delivered;
        lastDelivery = p_.clock().now();
        if (firstDelivery < 0.0) firstDelivery = lastDelivery;
    }
    void process(const Outcome& o, DataHeader* h) {
        bool handled = false;  // a call decides once about the packet in hand
        for (const Decision& d : o.decisions) {
            const bool aboutData = h && !d.message && !handled;
            switch (d.action) {
            case RouteAction::Broadcast:
                sendAnt(d);
                break;
            case RouteAction::Unicast:
                if (d.message) {
                    sendAnt(d);
                } else if (aboutData) {
                    lastDataHop = d.nextHop;
                    p_.unicast(d.nextHop, Frame{std::nullopt, *h});
                    handled = true;
                }
                break;
            case RouteAction::Deliver:
                if (aboutData) {
                    countDelivery();
                    handled = true;
                }
                break;
            case RouteAction::Drop:
                if (aboutData) handled = true;
                break;
            case RouteAction::Queue:
                if (aboutData) {
                    hold(*h);
                    handled = true;
                }
                break;
            case RouteAction::DiscardPending:
                std::erase_if(waiting_,
                              [&](const Held& w) { return inter_.discards(w.header, d.nextHop); });
                break;
            default:
                break;
            }
        }
        if (o.repairFor != kInvalidAddress) {
            ++repairsStarted;
            const NodeAddress dest = o.repairFor;
            p_.timers().schedule(o.repairWait, [this, dest, id = o.repairId] {
                process(inter_.onRepairTimeout(dest, id), nullptr);
            });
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
    void hold(const DataHeader& h) {
        purge();
        if (waiting_.size() >= std::max<std::size_t>(config_.repairBufferCapacity, 1))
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
        while (!waiting_.empty() && now - waiting_.front().since > config_.repairBufferTimeout)
            waiting_.pop_front();
    }

    tb::NodePorts<Frame>& p_;
    Config config_;
    Traffic traffic_;
    IntraZone intra_;
    InterZone inter_;
    std::deque<Held> waiting_;
};

}  // namespace hopnet::core::test

#endif  // HOPNET_CORE_TEST_BENCH_NODE_H
