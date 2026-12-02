// Copyright (c) 2026 Daniel Joppi (https://github.com/swarm-routing)
// SPDX-License-Identifier: MIT OR GPL-2.0-only
//
// swarm-core's protocol contract suite (its core/testbench/swarm-contract-tests.h,
// README "Protocol contract suite: how a protocol opts in") run on HOPNET's
// core: one IntraZone + InterZone pair per node on swarm-core's testbench, the
// adapter (hopnet-bench-node.h, shared with test-trends.cc) carrying out the
// decisions as ns3/model/hopnet-routing-protocol.cc does. The testbench has
// no promiscuous reception, so overhearing (#5 (s)) is not exercised here; the
// inter-zone tests cover it (hopnet-net.h).
//
// The scene: swarm-core's default 6-node line, 10 s; node 0 sends a data
// packet to node 5 (outside its radius-2 zone, so a discovery with its
// random query-processing delay, #5 (t)) every second from t = 3 s.
//
// ZeroTtlAndSelfLoopPacketsAreDropped probes the internal forward ant, the
// one HOPNET message with a hop limit in the suite's sense: Hops starts at the
// zone radius and loses one per hop (docs/fidelity.md rows "Internal forward
// ants are sent periodically ...", "How an internal forward ant moves past the
// first hop" and "Internal forward ant hop limit", [W07] p. 25). An ant that
// arrives with Hops 0, or whose Path already holds the receiver (a loop), is
// dropped untouched (IntraZone::onInternalForward); the backward ant starts
// only where an ant arrives with Hops 1 ([W07] p. 26). External ants and data
// carry no hop limit in [W07] (row "External forward ants carry no hop limit";
// `travelled` is a repo safety cap, row "Hops an external ant or a data packet
// may travel"), so they are not the probe. The live control's hop limit is the
// zone radius: the suite's default 8 is above it, which the core rejects as
// malformed, and so would not be live.
#include "hopnet-bench-node.h"
#include "testbench/swarm-contract-tests.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace {

using namespace hopnet::core;
using namespace hopnet::core::test;

/// The kind byte of a frame: the ant's wire type, 0xFF for data.
std::uint8_t kindOf(const Frame& f) {
    return f.ant ? static_cast<std::uint8_t>(f.ant->type) : 0xFF;
}

/// FNV-1a over the frame's encoded bytes (the ant or data codec).
std::uint64_t payloadHash(const Frame& f) {
    std::vector<std::uint8_t> bytes;
    if (f.ant) encode(*f.ant, bytes);
    if (f.data) encode(*f.data, bytes);
    std::uint64_t h = 0xCBF29CE484222325ull;
    for (std::uint8_t b : bytes) {
        h ^= b;
        h *= 0x100000001B3ull;
    }
    return h;
}

const Config kConfig{};
const NoLinkState kNoLink{};
// The scene's traffic (the suite wraps each adapter for payloadHash, so a
// script cannot reach one: the source drives itself): one packet a second
// to the line's far end, outside node 0's zone, in [3 s, 10 s).
const Traffic kTraffic{.source = 0, .dest = 5, .start = 3.0, .stop = 10.0, .period = 1.0};

}  // namespace

int main() {
    tb::ContractSpec<Frame> spec;  // a 6-node line, 10 s, seeds 1 and 2
    spec.factory = [](tb::NodePorts<Frame>& p, const tb::ContractProviders& prov) {
        return std::make_unique<BenchNode>(
            p, kConfig, kTraffic, prov.linkState ? *prov.linkState : kNoLink, prov.observer);
    };
    spec.kindOf = kindOf;
    spec.payloadHash = payloadHash;
    // The suite hands the probe to node 1 from node 0, so its Path ends at 0;
    // the origin's own loop is origin -> 0 -> 1. Internal forward ants have
    // no destination ([W07] p. 25), and the sequence number is one the
    // scene's 10 s never reach.
    spec.hopLimited = [](NodeAddress origin, NodeAddress /*dest*/, int hopLimit) {
        constexpr NodeAddress kSender = 0;
        constexpr Time kHop = 0.001;
        Ant ant{.type = AntType::InternalForward,
                .source = origin,
                .seq = 0xFFFFFFFFu,
                .hops = static_cast<std::uint16_t>(hopLimit),
                .time = kHop};
        ant.path.push(origin, 0.0);
        if (origin != kSender) {
            ant.time += kHop;
            ant.path.push(kSender, kHop);
        }
        return Frame{ant, std::nullopt};
    };
    spec.liveHopLimit = kConfig.zoneRadius;
    return tb::runProtocolContract(spec) == 0 ? 0 : 1;
}
