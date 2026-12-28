// Copyright (c) 2026 Daniel Joppi (https://github.com/swarm-routing)
// SPDX-License-Identifier: MIT OR GPL-2.0-only
#include "hopnet-intrazone.h"

#include "hopnet-observe.h"
#include "swarm-selection.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace hopnet::core {

namespace {

bool positiveFinite(double v) {
    return std::isfinite(v) && v > 0.0;
}

}  // namespace

IntraZone::IntraZone(const Config& config, NodeAddress self, const IClock& clock,
                     const ILinkState& link, IRng& rng, swarm::core::IRouterObserver* observer)
    : config_(config), self_(self), clock_(clock), link_(link), rng_(rng),
      table_(config.intraRtCapacity, config.evaporation, observer, config.skipRedundantBackward),
      forwarded_(config.historyCapacity), observer_(observer) {}

Decision IntraZone::onInternalAntTimer() {
    purgeStaleNeighbours();
    if (config_.zoneRadius < 1) return Decision::none();
    Ant ant{.type = AntType::InternalForward,
            .source = self_,
            .destination = kInvalidAddress,  // blank, [W07] p. 25
            .seq = ++seq_,
            .hops = static_cast<std::uint16_t>(
                std::min(config_.zoneRadius, int{std::numeric_limits<std::uint16_t>::max()})),
            .time = edgeTime(kInvalidAddress),
            .path = VisitedPath(config_.maxPathLength)};
    ant.path.push(self_, ant.time);
    Decision d = Decision::broadcast(ant);
    observeSent(observer_, d);
    return d;
}

Decision IntraZone::onReceive(const Ant& ant, NodeAddress from) {
    if (from == self_ || from == kInvalidAddress) return Decision::drop();
    Decision d;
    switch (ant.type) {
    case AntType::InternalForward:
        observeReceived(observer_, ant);
        d = onInternalForward(ant, from);
        break;
    case AntType::Backward:
        if (ant.target == kInvalidAddress) observeReceived(observer_, ant);  // else external
        d = onInternalBackward(ant, from);
        break;
    default:
        return Decision::drop();  // the inter-zone half's: InterZone::onReceive
    }
    observeSent(observer_, d);
    reportState();
    return d;
}

Decision IntraZone::onInternalForward(const Ant& ant, NodeAddress from) {
    // A copy that already passed here (the source included) is a loop, and a
    // malformed ant would deposit nonsense: both are dropped untouched. A hop
    // budget above the zone radius ([W07] p. 25) would let one ant flood past
    // the zone, so it is malformed too.
    if (ant.source == kInvalidAddress || ant.target != kInvalidAddress || ant.path.empty() ||
        ant.path.back().node != from || ant.path.hops().front().node != ant.source ||
        ant.hops < 1 || ant.hops > config_.zoneRadius || !positiveFinite(ant.time)) {
        return Decision::drop();
    }
    if (ant.path.contains(self_)) {
        if (config_.skipRedundantBackward && ant.source == self_ && ant.seq <= seq_ &&
            ant.path.size() == 2 && table_.hasNeighbour(from)) {
            relayedOwn_[from] = clock_.now();  // a neighbour re-broadcasts this node's ant
        }
        return Decision::drop();
    }
    // Eq. 4.1 at v_j = self from v_i = from: cell (from, S) gains
    // eps / (T(S, v_i) + w(v_i, v_j)), the Time the ant carries.
    table_.update(ant.source, from, config_.epsilon / ant.time, static_cast<int>(ant.path.size()),
                  ant.seq, clock_.now());
    heard(from);
    if (!forwarded_.record(ant.source, ant.seq)) return Decision::none();  // a later copy

    if (ant.hops > 1) {  // the zone-limited flood (#5 (f))
        Ant next = ant;
        next.hops = static_cast<std::uint16_t>(ant.hops - 1);
        next.time = ant.time + edgeTime(kInvalidAddress);
        if (!next.path.push(self_, next.time)) return Decision::drop();  // Path cap
        return Decision::broadcast(next);
    }
    if (config_.skipRedundantBackward && backwardRedundant(ant.source)) return Decision::none();
    // The hop budget ends here: the first copy becomes the internal backward
    // ant, back along Path to its source ([W07] p. 26).
    Ant back{.type = AntType::Backward,
             .source = self_,
             .destination = ant.source,
             .seq = ++seq_,
             .hops = 1,
             .time = ant.time,  // T(S, D)
             .path = ant.path};
    return Decision::unicast(from, back);
}

bool IntraZone::backwardRedundant(NodeAddress source) const {
    const Time now = clock_.now();
    for (const auto& [relay, at] : relayedOwn_) {
        if (now - at > config_.internalAntPeriod) continue;
        const auto cell = table_.cell(source, relay);
        if (cell && cell->hops <= 2) return true;  // `source` is a neighbour of `relay`
    }
    return false;
}

Decision IntraZone::onInternalBackward(const Ant& ant, NodeAddress from) {
    // Path is the forward ant's, so it starts at the node this ant answers.
    if (ant.source == kInvalidAddress || ant.source == self_ || ant.target != kInvalidAddress ||
        ant.path.empty() || ant.path.back().node != self_ ||
        ant.path.hops().front().node != ant.destination || ant.hops < 1 ||
        !positiveFinite(ant.time)) {
        return Decision::drop();
    }
    // Eq. 4.3 with T' = T(S, D) - T(S, v_k) (#5 (a)): the time from here to
    // D through `from`. T(S, v_k) is when the forward ant left the node before
    // this one on Path (0 at the source).
    const auto hops = ant.path.hops();
    const double arrival = hops.size() >= 2 ? hops[hops.size() - 2].time : 0.0;
    const double tPrime = ant.time - arrival;
    if (!positiveFinite(tPrime)) return Decision::drop();
    table_.update(ant.source, from, config_.epsilon / tPrime, ant.hops, ant.seq, clock_.now());
    heard(from);

    if (hops.size() == 1) {
        return ant.destination == self_ ? Decision::none() : Decision::drop();
    }
    Ant next = ant;
    next.path.pop();
    next.hops = static_cast<std::uint16_t>(ant.hops + 1);
    const NodeAddress to = next.path.back().node;
    return Decision::unicast(to, next);
}

void IntraZone::heard(NodeAddress neighbour) {
    if (table_.hasNeighbour(neighbour)) lastHeard_[neighbour] = clock_.now();
}

void IntraZone::onLinkFailure(NodeAddress neighbour) {
    lastHeard_.erase(neighbour);
    relayedOwn_.erase(neighbour);
    table_.removeNeighbour(neighbour);  // last: it reports (#406)
    reportState();
}

void IntraZone::purgeStaleNeighbours() {
    const Time now = clock_.now();
    std::vector<NodeAddress> silent;
    std::erase_if(lastHeard_, [&](const auto& kv) {
        if (now - kv.second < config_.neighbourTimeout()) return false;
        silent.push_back(kv.first);
        return true;
    });
    for (NodeAddress neighbour : silent) {
        // An observer of the removal before may have heard this one again.
        if (!lastHeard_.contains(neighbour)) table_.removeNeighbour(neighbour);
    }
    // The stale-entry rule: the same timeout, per cell. A row it empties has
    // no loss timer to keep (lastHeard_ holds rows only).
    if (table_.removeStale(now, config_.neighbourTimeout()) > 0) {
        std::erase_if(lastHeard_, [&](const auto& kv) { return !table_.hasNeighbour(kv.first); });
    }
    std::erase_if(relayedOwn_, [&](const auto& kv) { return !table_.hasNeighbour(kv.first); });
    reportState();
}

void IntraZone::reset() {
    table_.clear();
    forwarded_.clear();
    lastHeard_.clear();
    relayedOwn_.clear();
    reportState();
}

void IntraZone::reportState() {
    if (!observer_) return;
    const std::size_t entries = table_.size() + (interTable_ ? interTable_->size() : 0);
    const std::size_t bytes = table_.bytes() + (interTable_ ? interTable_->bytes() : 0);
    const auto e = static_cast<std::uint32_t>(entries);
    const auto b = static_cast<std::uint32_t>(bytes);
    if (e == reportedEntries_ && b == reportedBytes_) return;
    reportedEntries_ = e;
    reportedBytes_ = b;
    observer_->onStateSize(e, b);
}

NodeAddress IntraZone::selectNextHop(NodeAddress dest, NodeAddress exclude) {
    if (config_.deterministicMath) {
        return swarm::core::det::selectNextHop(table_.pheromone(), dest, config_.beta, rng_,
                                               weights_, exclude);
    }
    return swarm::core::selectNextHop(table_.pheromone(), dest, config_.beta, rng_, weights_,
                                      exclude);
}

double IntraZone::edgeTime(NodeAddress nextHop) const {
    const double service = link_.macServiceTime(nextHop);
    if (!positiveFinite(service)) return config_.defaultHopTime;
    return (std::max(link_.macQueueLength(nextHop), 0) + 1) * service;
}

}  // namespace hopnet::core
