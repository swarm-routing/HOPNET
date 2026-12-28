// Copyright (c) 2026 Daniel Joppi (https://github.com/swarm-routing)
// SPDX-License-Identifier: MIT OR GPL-2.0-only
#include "hopnet-intrazone-table.h"

#include <cmath>
#include <limits>

namespace hopnet::core {

IntraZoneTable::IntraZoneTable(std::size_t capacity, double evaporation,
                               swarm::core::IRouterObserver* observer, bool spareDirect)
    : pheromone_(capacity), retain_(1.0 - evaporation), observer_(observer),
      spareDirect_(spareDirect) {}

bool IntraZoneTable::update(NodeAddress column, NodeAddress neighbour, double deposit, int hops,
                            std::uint32_t seq, Time now) {
    if (!std::isfinite(deposit) || deposit <= 0.0) return false;
    const Key key{column, neighbour};
    // One walk of meta_: the cell, or the place a new one goes (#41).
    auto it = meta_.lower_bound(key);
    const bool created = it == meta_.end() || it->first != key;
    if (!created && it->second.seq == seq) return false;
    if (!pheromone_.add(column, neighbour, deposit)) return false;  // full: no new cell
    if (created) {
        it = meta_.emplace_hint(it, key, Cell{});
        ++rows_[neighbour];
    }
    Cell& c = it->second;
    const bool hopsChanged = created || c.hops != hops;
    c.hops = hops;
    c.seq = seq;
    c.refreshed = now;
    ++c.visits;
    if (hopsChanged) refreshMinHops(column);
    // eq. 4.2, over the row itself: set() on a cell that exists keeps the
    // view valid, so the update copies nothing (#42).
    for (const auto& e : pheromone_.row(column)) {
        if (e.neighbor == neighbour || (spareDirect_ && e.neighbor == column)) continue;
        pheromone_.set(column, e.neighbor, e.value * retain_);
    }
    if (created && observer_) observer_->onRouteChanged(column, neighbour, true);
    return true;
}

std::optional<Cell> IntraZoneTable::cell(NodeAddress column, NodeAddress neighbour) const {
    const auto it = meta_.find({column, neighbour});
    if (it == meta_.end()) return std::nullopt;
    Cell c = it->second;
    c.pheromone = pheromone_.get(column, neighbour);
    return c;
}

std::size_t IntraZoneTable::removeNeighbour(NodeAddress neighbour) {
    if (rows_.erase(neighbour) == 0) return 0;  // not a row: no cell to look for
    std::vector<Key> lost;                      // ascending
    std::erase_if(meta_, [&](const auto& kv) {
        if (kv.first.second != neighbour) return false;
        lost.push_back(kv.first);
        return true;
    });
    for (const Key& key : lost)
        refreshMinHops(key.first);
    const std::size_t removed = pheromone_.eraseNeighbor(neighbour);
    reportLost(lost);
    return removed;
}

std::size_t IntraZoneTable::removeStale(Time now, Time timeout) {
    std::vector<Key> lost;  // ascending
    std::erase_if(meta_, [&](const auto& kv) {
        if (now - kv.second.refreshed < timeout) return false;
        const auto [column, neighbour] = kv.first;
        pheromone_.erase(column, neighbour);
        if (const auto row = rows_.find(neighbour); --row->second == 0) rows_.erase(row);
        lost.push_back(kv.first);
        return true;
    });
    for (std::size_t i = 0; i < lost.size(); ++i)  // each column once
        if (i == 0 || lost[i].first != lost[i - 1].first) refreshMinHops(lost[i].first);
    reportLost(lost);
    return lost.size();
}

void IntraZoneTable::reportLost(const std::vector<Key>& cells) const {
    if (!observer_) return;
    for (const auto& [column, neighbour] : cells)
        observer_->onRouteChanged(column, neighbour, false);
}

void IntraZoneTable::clear() {
    std::vector<Key> lost;
    if (observer_) {
        for (const auto& kv : meta_)
            lost.push_back(kv.first);
    }
    pheromone_.clear();
    meta_.clear();
    rows_.clear();
    minHops_.clear();
    byHops_.clear();
    reportLost(lost);
}

std::vector<NodeAddress> IntraZoneTable::neighbours() const {
    std::vector<NodeAddress> out;
    out.reserve(rows_.size());
    for (const auto& kv : rows_)
        out.push_back(kv.first);
    return out;
}

std::vector<NodeAddress> IntraZoneTable::zone() const {
    return pheromone_.destinations();
}

std::optional<int> IntraZoneTable::minHops(NodeAddress column) const {
    const auto it = minHops_.find(column);
    if (it == minHops_.end()) return std::nullopt;
    return it->second;
}

std::vector<NodeAddress> IntraZoneTable::peripheral(int radius) const {
    std::vector<NodeAddress> out;
    for (auto it = byHops_.lower_bound({radius, std::numeric_limits<NodeAddress>::min()});
         it != byHops_.end() && it->first == radius; ++it) {
        out.push_back(it->second);
    }
    return out;
}

void IntraZoneTable::refreshMinHops(NodeAddress column) {
    std::optional<int> best;
    for (auto it = meta_.lower_bound({column, std::numeric_limits<NodeAddress>::min()});
         it != meta_.end() && it->first.first == column; ++it) {
        if (!best || it->second.hops < *best) best = it->second.hops;
    }
    const auto held = minHops_.find(column);
    if (held != minHops_.end()) {
        if (best == held->second) return;
        byHops_.erase({held->second, column});
        if (!best) {
            minHops_.erase(held);
            return;
        }
        held->second = *best;
    } else {
        if (!best) return;
        minHops_.emplace(column, *best);
    }
    byHops_.emplace(*best, column);
}

}  // namespace hopnet::core
