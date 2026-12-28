// Copyright (c) 2026 Daniel Joppi (https://github.com/swarm-routing)
// SPDX-License-Identifier: MIT OR GPL-2.0-only
//
// The ant header codec: roundtrip, fail-closed decoding and a seeded fuzz
// (org rule 3).
#include "../hopnet-ant.h"
#include "../hopnet-data.h"
#include "hopnet-check.h"

#include <algorithm>

namespace hopnet::core::test {

namespace {

Ant sampleAnt() {
    Ant a{.type = AntType::Backward,
          .source = 7,
          .destination = -3,
          .seq = 0xA1B2C3D4u,
          .hops = 2,
          .time = 0.0125,
          .path = VisitedPath(Config{}.maxPathLength),
          .target = 0x01020304,
          .travelled = 0xBEEF};
    a.path.push(1, 0.001);
    a.path.push(2, 0.004);
    a.path.push(7, 0.0125);
    return a;
}

std::vector<std::uint8_t> bytesOf(const Ant& a) {
    std::vector<std::uint8_t> out;
    encode(a, out);
    return out;
}

}  // namespace

void TestWireRoundtrip(Checker& c) {
    const Ant a = sampleAnt();
    const auto bytes = bytesOf(a);
    c.check(bytes.size() == 1 + 1 + 4 + 4 + 4 + 2 + 8 + 4 + 2 + 2 + 3 * 12, "frame length");
    c.check(bytes[0] == kWireVersion, "version byte leads");
    c.check(bytes[1] == 2, "type byte: backward is 2 ([W07] p. 25)");
    c.check(bytes[2] == 7 && bytes[3] == 0, "source little-endian");
    c.check(bytes[10] == 0xD4 && bytes[13] == 0xA1, "seq little-endian");
    c.check(bytes[24] == 0x04 && bytes[27] == 0x01 && bytes[28] == 0xEF && bytes[29] == 0xBE,
            "target and travelled little-endian (version 2)");
    const auto back = decode(bytes, Config{}.maxPathLength);
    c.check(back.has_value() && *back == a, "decode(encode(a)) == a");
    for (std::uint8_t t = 0; t <= 4; ++t) {
        Ant b = a;
        b.type = static_cast<AntType>(t);
        const auto d = decode(bytesOf(b), Config{}.maxPathLength);
        c.check(d.has_value() && d->type == b.type, "every [W07] type roundtrips");
    }
}

void TestWireFailsClosed(Checker& c) {
    const auto good = bytesOf(sampleAnt());
    for (std::size_t n = 0; n < good.size(); ++n) {
        c.check(!decode(std::span(good).first(n), 100), "a truncated frame fails");
    }
    auto bad = good;
    bad[0] = kWireVersion + 1;
    c.check(!decode(bad, 100), "another wire version fails");
    bad = good;
    bad[1] = 5;
    c.check(!decode(bad, 100), "an unknown type fails");
    bad = good;
    bad.push_back(0);
    c.check(!decode(bad, 100), "trailing bytes fail");
    c.check(!decode(good, 2), "a Path over the cap fails");
    c.check(decode(good, 3).has_value(), "a Path at the cap decodes");
}

void TestWireDecodeReuse(Checker& c) {
    // #86: decoding into an ant again takes nothing from the one before, and
    // no new storage unless its Path is longer.
    const Ant a = sampleAnt();
    Ant shorter = a;
    shorter.path = VisitedPath(100);
    shorter.path.push(9, 0.25);
    Ant out{.path = VisitedPath(100)};
    c.check(decode(bytesOf(a), out) && bytesOf(out) == bytesOf(a), "into an empty ant");
    const auto* storage = out.path.hops().data();
    c.check(decode(bytesOf(shorter), out) && out == shorter, "a shorter Path, nothing left over");
    auto cut = bytesOf(a);
    cut.pop_back();
    c.check(!decode(cut, out), "a truncated frame fails");
    c.check(decode(bytesOf(a), out) && bytesOf(out) == bytesOf(a), "after a frame that failed");
    c.check(out.path.hops().data() == storage, "in the same storage");
    Ant tight{.path = VisitedPath(2)};
    c.check(!decode(bytesOf(a), tight), "the ant's own cap holds");
}

void TestWireFuzz(Checker& c) {
    SeededRng rng(20261110);
    int decoded = 0;
    for (int i = 0; i < 4000; ++i) {
        std::vector<std::uint8_t> bytes;
        if (i % 2 == 0) {  // random bytes of random length
            const int n = rng.uniformInt(80);
            for (int k = 0; k < n; ++k)
                bytes.push_back(static_cast<std::uint8_t>(rng.next()));
        } else {  // a valid frame with one byte changed
            bytes = bytesOf(sampleAnt());
            bytes[static_cast<std::size_t>(rng.uniformInt(static_cast<int>(bytes.size())))] ^=
                static_cast<std::uint8_t>(1u + rng.uniformInt(255));
        }
        const auto ant = decode(bytes, 100);
        if (!ant) continue;
        ++decoded;
        c.check(bytesOf(*ant) == bytes, "whatever decodes re-encodes to the same bytes");
    }
    c.check(decoded > 0, "the fuzz reaches the decoded path");
}

void TestWireWriters(Checker& c) {
    // #86: every writer gives the bytes of the wire formats as they were
    // before the codecs took any writer, spelled out here.
    const std::vector<std::uint8_t> antBytes = {
        2,    2,                                         // version, type
        7,    0,    0,    0,    0xFD, 0xFF, 0xFF, 0xFF,  // source, destination
        0xD4, 0xC3, 0xB2, 0xA1, 2,    0,                 // seq, hops
        0,    0,    0,    0,    0,    0,    0xF0, 0x3F,  // time 1.0
        4,    3,    2,    1,    0xEF, 0xBE, 2,    0,     // target, travelled, Path count
        1,    0,    0,    0,    0,    0,    0,    0,    0, 0, 0xE0, 0x3F,   // 1 at 0.5
        7,    0,    0,    0,    0,    0,    0,    0,    0, 0, 0xF0, 0x3F};  // 7 at 1.0
    Ant a = sampleAnt();
    a.time = 1.0;
    a.path.clear();
    a.path.push(1, 0.5);
    a.path.push(7, 1.0);
    c.check(bytesOf(a) == antBytes, "the ant into a vector");
    swarm::core::FixedWireWriter<kAntFixedSize + 2 * VisitedPath::kHopWireSize> fixed;
    encode(a, fixed);
    c.check(fixed.ok() && std::ranges::equal(fixed.bytes(), antBytes), "into a fixed buffer");
    c.check(wireSize(a) == antBytes.size(), "wireSize is its length");
    swarm::core::FixedWireWriter<kAntFixedSize + VisitedPath::kHopWireSize> small;
    encode(a, small);
    c.check(!small.ok(), "a buffer too small says so");

    const std::vector<std::uint8_t> dataBytes = {1,    1,    0, 0, 0, 9, 0, 0, 0, 5, 0, 0, 0,
                                                 0x34, 0x12, 2, 0, 1, 0, 0, 0, 9, 0, 0, 0};
    const DataHeader h{
        .source = 1, .destination = 9, .target = 5, .travelled = 0x1234, .route = {1, 9}};
    std::vector<std::uint8_t> out;
    encode(h, out);
    c.check(out == dataBytes, "the data header into a vector");
    swarm::core::FixedWireWriter<kDataFixedSize + 2 * kDataNodeSize> fixedData;
    encode(h, fixedData);
    c.check(fixedData.ok() && std::ranges::equal(fixedData.bytes(), dataBytes),
            "into a fixed buffer");
    c.check(wireSize(h) == dataBytes.size(), "wireSize is its length");
}

}  // namespace hopnet::core::test
