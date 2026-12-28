# Install HOPNET

HOPNET ships two parts: the simulator-agnostic C++ core (`core/`, the vcpkg
port and CMake package `hopnet-core`) and the ns-3 contrib module `hopnet`
(`ns3/`, which compiles `core/` on swarm-core's `SwarmRoutingBase`). The vcpkg
section below installs the core; the ns-3 section builds the module. Class
documentation: [`/HOPNET/api/`](https://swarm-routing.github.io/HOPNET/api/)
on the site, built from [`docs/api/Doxyfile`](api/Doxyfile).

## Supported platforms

| Part | Platform | Compiler, C++ standard | CMake | Simulator |
|------|----------|------------------------|-------|-----------|
| `core/` | Linux x64 (Ubuntu 24.04, as CI) | GCC 13 / Clang 18, C++23 | 3.28 | none |
| ns-3 module | Linux x64, in the `ns3-dev` container image | as the ns-3 release (GCC 13.3) | as the ns-3 release (3.28) | ns-3.49 (`ns3-dev:latest-*`, the release CI builds on) |

## Linux through vcpkg (manifest mode)

The C++ core is published as the port `hopnet-core` (version 0.3.0 and 0.2.1
today) in the org's registry,
[swarm-routing/vcpkg-registry](https://github.com/swarm-routing/vcpkg-registry);
every release opens its port PR (`vcpkg-ports` of the release workflow). The
port brings its dependency `swarm-core`. v0.1.0 shipped without a port.
Install Ninja (`sudo apt install ninja-build` on Ubuntu) and vcpkg once:

```bash
git clone https://github.com/microsoft/vcpkg.git "$HOME/vcpkg"
"$HOME/vcpkg/bootstrap-vcpkg.sh" -disableMetrics
export VCPKG_ROOT="$HOME/vcpkg"
```

Then, in your project, declare the dependency. `vcpkg.json`:

```json
{
  "name": "my-simulation",
  "version": "0.1.0",
  "dependencies": ["hopnet-core"]
}
```

`vcpkg-configuration.json` takes the port from the org's registry and
vcpkg's helper ports from the builtin one; each `baseline` is a commit of
that registry (`git -C "$VCPKG_ROOT" rev-parse HEAD` for the builtin one,
the registry's `main` for ours). The commits below are the ones this guide
was run with:

```json
{
  "default-registry": {
    "kind": "builtin",
    "baseline": "9eec002df1cd109f8f104cd966a763daf9751489"
  },
  "registries": [
    {
      "kind": "git",
      "repository": "https://github.com/swarm-routing/vcpkg-registry",
      "baseline": "0522b94df94d57bdb8d05537d1a4486f995d6eb4",
      "packages": ["swarm-core", "hopnet-core"]
    }
  ]
}
```

`CMakeLists.txt` (the core builds at C++23, as the ns-3 release it follows):

```cmake
cmake_minimum_required(VERSION 3.28)
project(my-simulation CXX)
set(CMAKE_CXX_STANDARD 23)
find_package(hopnet-core CONFIG REQUIRED)
add_executable(my-simulation main.cc)
target_link_libraries(my-simulation PRIVATE hopnet::core)
```

Configure with the vcpkg toolchain, which installs the manifest's ports
first:

```bash
cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake"
cmake --build build -j
```

A minimal `main.cc` that uses the library (the headers are under
`include/hopnet-core/`; swarm-core's come with the package):

```cpp
#include "hopnet-config.h"

#include <cstdio>

int main() {
    hopnet::core::Config cfg;
    std::printf("zone radius %d hops, internal ant period %.1f s\n", cfg.zoneRadius, cfg.internalAntPeriod);
}
```

It prints `zone radius 2 hops, internal ant period 2.0 s`.

The core alone, from a checkout of this repository, builds and tests with
`make core-test VCPKG_ROOT="$VCPKG_ROOT"`; `-DHOPNET_CORE_INSTALL=ON` adds the
install rules and the CMake package `hopnet-core` (target `hopnet::core`).

## ns-3

HOPNET supports the ns-3 release the `ns3-dev` image carries and CI builds on:
`ns3-versions` is `["latest"]` in `.github/workflows/ns3.yml` (debug and
sanitized profiles), which is ns-3.49 today. The module is built inside that
image; you do not install ns-3 yourself.

### ns-3.49

- **Required tools**: Docker (any recent; about 4 GB free for the debug image,
  6 GB more for the sanitized one), Git. Everything else (GCC 13.3, CMake,
  Python 3, ns-3 itself) is in the image.
- **Optional tools**: the sanitized image (`ns3-dev:latest-sanitized`), as
  CI's second leg; `routing-bench` from swarm-routing/ns3-tools for the
  comparison harness arm (`ns3/helper/hopnet-bench-arms.cc`).
- **Install**: the module needs the swarm-core ns-3 module
  ([swarm-routing/swarm-adapter-ns3](https://github.com/swarm-routing/swarm-adapter-ns3))
  at the tag `.github/workflows/ns3.yml` names in `dependencies:`. These are
  the commands CI's `ci` job of `ns3.yml` (the org's `reusable-ns3-ci.yml`)
  runs for the module, and `make test` in this repository:

```bash
git clone --branch <tag> --depth 1 https://github.com/swarm-routing/HOPNET.git
git clone --branch "$(sed -n 's#.*swarm-core=swarm-routing/swarm-adapter-ns3@\(v[^[:space:]]*\).*#\1#p' HOPNET/.github/workflows/ns3.yml | head -1)" \
    https://github.com/swarm-routing/swarm-adapter-ns3.git
docker run --rm -v "$PWD/HOPNET:/src/hopnet:ro" -v "$PWD/swarm-adapter-ns3:/src/swarm-adapter-ns3:ro" \
    ghcr.io/swarm-routing/ns3-dev:latest-debug \
    ns3-build-contrib --strict-warnings --quality-modules hopnet --test swarm-core=/src/swarm-adapter-ns3 hopnet=/src/hopnet/ns3
```

  `<tag>` is a release tag of this repository (`v0.3.0` is the newest);
  `ns3-build-contrib` builds both modules in the image and runs
  `test.py -s hopnet`. CI then runs the delivery smoke
  `routing-compare --scenario=paper --nNodes=20 --time=30 --runs=1 --protocols=hopnet`
  and the determinism program `hopnet-example --seed={seed}`.
  Not run in the session that wrote this page (no Docker daemon there): the
  commands are CI's.
- **Known bugs on this release**: the table below lists NS3-001 to NS3-005;
  all of them concern ns-3's AODV, DSDV or 802.11b code, not HOPNET's. This
  repository applies no workaround for any of them.

## OMNeT++

Not supported yet: swarm-adapter-omnet adds it. This section gets one
subsection per OMNeT++ release once a release of this repository supports it.

## Known simulator bugs

<!-- org-sync:begin known-bugs -->
<!-- Generated from swarm-routing/sim-tools docs/ns3-bugs.md by swarm-routing/.github
     cmd/ns3-bugs (swarm-routing/.github#884); never edit by hand: a change goes to the register. -->
Upstream ns-3 defects our repositories meet, from the org's [ns-3 bug register](https://github.com/swarm-routing/sim-tools/blob/main/docs/ns3-bugs.md).
Each ID links its RCAPA (the reproduction, the root cause, the upstream report).

| ID | What breaks | ns-3 versions | Status | Our fix or workaround |
|----|-------------|---------------|--------|-----------------------|
| [NS3-001](https://github.com/swarm-routing/sim-tools/blob/main/docs/ns3-rcapa/ns3-rcapa-aodv-icmp-livelock.md) | AODV livelocks in a zero-time ICMP "net unreachable" storm | 3.49 and ns-3-dev `master` `8ec9b4a1` (run); not 3.48 | open upstream; reported, fix proposed (not ours); worked around | AODV-family arms on `ns3-dev:3.48` (AntHocNet CI) until the harness guard reaches them: `routing-bench` wraps the `aodv` arm in a guard ([swarm-routing/sim-tools#322](https://github.com/swarm-routing/sim-tools/pull/322)) applying [nsnam/ns-3-dev!3101](https://gitlab.com/nsnam/ns-3-dev/-/merge_requests/3101)'s rules (maintainer decision 2026-11-23, swarm-routing/sim-tools#238); strict XFAIL `3.49 sparse-aodv` in swarm-routing/sim-containers `test/known-failures.txt`; the patch `ns3/patches/NS3-001/` ([nsnam/ns-3-dev!3101](https://gitlab.com/nsnam/ns-3-dev/-/merge_requests/3101) at `d3fbcacb`; `apply.sh` applies it only to a source with the bug, [swarm-routing/sim-tools#378](https://github.com/swarm-routing/sim-tools/issues/378)), which the vcpkg `ns3` port applies by the same rule (maintainer decision 2026-11-25, [swarm-routing/vcpkg-registry#81](https://github.com/swarm-routing/vcpkg-registry/pull/81); its own copy until it takes the released asset, [swarm-routing/sim-tools#380](https://github.com/swarm-routing/sim-tools/issues/380)) |
| [NS3-002](https://github.com/swarm-routing/sim-tools/blob/main/docs/ns3-rcapa/ns3-rcapa-socket-map-heap-order.md) | AODV and DSDV order per-interface sockets by heap address | 3.42, 3.48, 3.49 and ns-3-dev `master` `8ec9b4a1`, `a150de8f` (run); 3.42, 3.48, 3.49 (read) | open upstream; reported; worked around | `--isolateArms` (default since v1.1.0); AntHocNet: its own maps ordered, stock `aodv` in its own process, the order gate on `anthocnet` rows only |
| [NS3-003](https://github.com/swarm-routing/sim-tools/blob/main/docs/ns3-rcapa/ns3-rcapa-dsdv-null-route.md) | DSDV sends on a route with a null output device (assert, or a silent SIGSEGV when optimized) | 3.36–3.48 and ns-3-dev 2026-08 (run); 3.49 (read) | open upstream; reported, fix proposed; worked around | AntHocNet's `isl-grid` refuses `dsdv` on multi-interface topologies, checked by its satellite arm smoke |
| [NS3-004](https://github.com/swarm-routing/sim-tools/blob/main/docs/ns3-rcapa/ns3-rcapa-aodv-hello-restart.md) | AODV never restarts its hello timer when an interface comes back up (a restarted node sends no HELLO for the rest of the run) | 3.49 and ns-3-dev `master` `8a06b457` (run); 3.49, `master` (read) | open upstream; draft ready | none: `--failures` is opt-in; `ns3/routing-bench/README.md` "Scripted failures" names the limit ([swarm-routing/sim-tools#361](https://github.com/swarm-routing/sim-tools/pull/361), open) |
| [NS3-005](https://github.com/swarm-routing/sim-tools/blob/main/docs/ns3-rcapa/ns3-rcapa-aodv-lifetime-overflow.md) | AODV route lifetime overflows int64 when an interface comes up after t=0 (`GetMaximumSimulationTime() + Now()`: UBSan aborts; undefined behaviour otherwise) | 3.49 and ns-3-dev `master` `d07400ba` (run); 3.7–3.49, `master` (read) | open upstream; reported; patch kept here and in the patched images | the patch `ns3/patches/NS3-005/` (`apply.sh` applies it only to a source with the bug), applied in swarm-routing/sim-containers `ns3-dev:3.49-{debug,sanitized}-patched-5c58dfa` (publish run 45712453689, the patch at sim-tools `1b36c739`); `--failures` AODV restarts ([swarm-routing/sim-tools#361](https://github.com/swarm-routing/sim-tools/pull/361)) abort on sanitized stock builds: the suite leaves them out where the source has the bug and runs them on the patched sanitized image (`ns3.yml` `failures-patched`) |
| [NS3-006](https://github.com/swarm-routing/sim-tools/blob/main/docs/ns3-rcapa/ns3-rcapa-wifi-energy-early-off.md) | WifiRadioEnergyModel switches itself OFF before its BasicEnergySource depletes (the battery stops draining; the PHY never turns off) | 3.49 (run, read) | upstream not checked; worked around | `routing-bench --energySource` drains its `BasicEnergySource` with its own device energy model, never `WifiRadioEnergyModel` ([swarm-routing/sim-tools#482](https://github.com/swarm-routing/sim-tools/pull/482)) |
| [NS3-007](https://github.com/swarm-routing/sim-tools/blob/main/docs/ns3-rcapa/ns3-rcapa-wifi-off-mid-tx.md) | `WifiPhy::SetOffMode` during a no-ack (broadcast) transmission: the frame exchange's end-of-TX lambda dereferences a null MPDU | 3.49 (run, read) | upstream not checked; worked around | `routing-bench --energySource` turns a depleted radio off only outside a transmission ([swarm-routing/sim-tools#482](https://github.com/swarm-routing/sim-tools/pull/482)) |
| [NS3-008](https://github.com/swarm-routing/sim-tools/blob/main/docs/ns3-rcapa/ns3-rcapa-aodv-icmp-flood.md) | No-route ICMP errors flood route discoveries under AODV: a relay's no-route drop of another host's data gets an RFC 1812 net unreachable on top of AODV's RERR, each needing a route back to the source (26 pp PDR, 3.4× NRL on a near-static cell) | 3.49 (run, read); not 3.48 (run); ns-3-dev `master` not checked | upstream not checked; draft in progress; worked around | `routing-bench`'s `aodv` arm vetoes every no-route ICMP error (`IcmpNoRouteMode::VetoAll`, named on `##CONFIG##` as `routing-bench::aodv::IcmpNoRoute=veto-all`; ns-3.48 and earlier unchanged); RFC 3561 6.11 (AODV reports by RERR); maintainer decision 2026-12-10 on [swarm-routing/sim-tools#510](https://github.com/swarm-routing/sim-tools/issues/510) |
| [NS3-009](https://github.com/swarm-routing/sim-tools/blob/main/docs/ns3-rcapa/ns3-rcapa-aodv-queued-source.md) | AODV and DSDV rewrite a queued packet's source address when its route is found: on a node with several interfaces UDP loses the packet and TCP never connects when checksums are on, and FlowMonitor never counts the delivery | 3.42, 3.48, 3.49 and `master` `da109f02` (run); 3.19, 3.36, 3.42, 3.48, 3.49 and `master` `da109f02` (read); not 3.10 (read) | open upstream; worked around | `isl-grid` and `leo-walker` report the skipped deliveries to FlowMonitor (`CountRewrittenSources`); `routing-compare`'s nodes have one interface |
| [NS3-010](https://github.com/swarm-routing/sim-tools/blob/main/docs/ns3-rcapa/ns3-rcapa-aodv-reply-seqno.md) | AODV's destination raises its sequence number only for a request exactly one ahead: suspected refused replies, which cannot occur in stock `aodv` | 3.49 and `master` `da109f02` (run); 3.42, 3.48, 3.49 and the same `master` (read) | **not a bug**: no request is ever ahead (0 of 26,495 on 3.49, 0 of 26,524 on `master`); RFC 3561 6.1 and 6.6.1 contradict each other, ns-3 follows 6.6.1 | none needed |
| [NS3-011](https://github.com/swarm-routing/sim-tools/blob/main/docs/ns3-rcapa/ns3-rcapa-aodv-stale-route.md) | AODV does not raise a lost destination's sequence number when a route breaks (RFC 3561 6.11, step 1), so a node can accept a stale route and a loop can close | 3.49 and `master` `da109f02` (run); 3.20, 3.30, 3.42, 3.48, 3.49 and the same `master` (read) | open upstream | none; step 1 gives the `aodv` arm about 4 points more PDR at less than half the routing load (20 seeds, two cells) |
| [NS3-012](https://github.com/swarm-routing/sim-tools/blob/main/docs/ns3-rcapa/ns3-rcapa-aodv-bound-queue.md) | AODV stops sending the packets queued for a destination at the first one bound to another interface than the route's; those behind it wait for the next route discovery or are lost | 3.49 and `master` `da109f02` (run); since 3.8 (`git tag --contains`) | open upstream | none needed: `routing-compare`'s nodes have one interface |

Fixed upstream, but present in an older ns-3 release you may still pin:

| What breaks | ns-3 versions | Fixed in | Our fix or workaround |
|-------------|---------------|----------|-----------------------|
| 802.11b HR/DSSS (5.5, 11 Mb/s) frames dropped as an unsupported modulation: `GetModulationClassForStandard(WIFI_STANDARD_80211b)` returns `WIFI_MOD_CLASS_DSSS`, and since 3.41 `WifiPhy::StartReceivePreamble` refuses any class above it | 3.42 (run); 3.41, 3.42 (read); not 3.40 or earlier (no gate, read) | 3.43 (`da9fcebe`) | strict XFAIL `3.41`/`3.42` `dsdv-manet`, `dense-{aodv,olsr,dsdv}` (`no-packets-delivered`) in swarm-routing/sim-containers `test/known-failures.txt` ([swarm-routing/sim-containers#250](https://github.com/swarm-routing/sim-containers/pull/250)); [swarm-routing/AntHocNet#923](https://github.com/swarm-routing/AntHocNet/issues/923) to check for 802.11b above 2 Mb/s on 3.42 |
| Four wifi unit suites (`wifi-txop`, `wifi-mlo`, `wifi-gcr`, `wifi-emlsr-basic-exchanges`) fail when `test-runner` is built without the `test` module: the tests match frames by packet UID, which needs packet metadata on, and 3.48 turns it on only through `src/test`'s `ns3tcp` suites (a test bug; `wifi-txop` then reads past its frame list) | 3.48 (run) | 3.49 (the tests use the MPDU's own UID) | strict XFAIL `3.48 unit:<suite>` in swarm-routing/sim-containers `test/known-failures.txt` |
<!-- org-sync:end known-bugs -->

## Troubleshooting

- **`vcpkg install failed` with `path 'versions/baseline.json' exists on disk, but not in '<commit>'`**:
  your vcpkg checkout does not hold the builtin `baseline` commit (a shallow
  clone, say). Fetch it: `git -C "$VCPKG_ROOT" fetch --depth 1 origin <commit>`,
  or clone vcpkg in full.
- **`HOPNET_CORE_INSTALL needs swarm-core from its package, not SWARM_CORE_DIR`**:
  the installed package links an installed swarm-core, so configure the
  install without `-DSWARM_CORE_DIR` (that option is for development against
  an unreleased swarm-core).
- **The ns-3 build cannot find `swarm-core`**: the `swarm-adapter-ns3`
  checkout is not at the tag `ns3.yml` names; clone it with the `sed` line above.
