// Copyright (c) 2026 Daniel Joppi (https://github.com/swarm-routing)
// SPDX-License-Identifier: MIT OR GPL-2.0-only
#include "hopnet-ant.h"

#include <array>

namespace hopnet::core {

using swarm::core::WireReader;
using swarm::core::WireWriter;

std::span<const swarm::core::KindName> kindNames() {
    static constexpr std::array<swarm::core::KindName, 5> names{{
        {static_cast<std::uint8_t>(AntType::InternalForward), "InternalForward"},
        {static_cast<std::uint8_t>(AntType::ExternalForward), "ExternalForward"},
        {static_cast<std::uint8_t>(AntType::Backward), "Backward"},
        {static_cast<std::uint8_t>(AntType::Notification), "Notification"},
        {static_cast<std::uint8_t>(AntType::Error), "Error"},
    }};
    return names;
}

void encode(const Ant& ant, std::vector<std::uint8_t>& out) {
    WireWriter w(out);
    w.reserve(wireSize(ant));
    encode(ant, w);
}

std::optional<Ant> decode(std::span<const std::uint8_t> bytes, std::size_t maxPathLength) {
    std::optional<Ant> ant(Ant{.path = VisitedPath(maxPathLength)});
    if (!decode(bytes, *ant)) ant.reset();
    return ant;
}

bool decode(std::span<const std::uint8_t> bytes, Ant& ant) {
    WireReader r(bytes);
    r.expectVersion(kWireVersion);
    const std::uint8_t type = r.u8();
    if (type > static_cast<std::uint8_t>(AntType::Error)) r.fail();
    ant.type = static_cast<AntType>(type);
    ant.source = r.i32();
    ant.destination = r.i32();
    ant.seq = r.u32();
    ant.hops = r.u16();
    ant.time = r.f64();
    ant.target = r.i32();
    ant.travelled = r.u16();
    VisitedPath::read(r, ant.path);
    return r.atEnd();
}

}  // namespace hopnet::core
