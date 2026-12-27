# held-packets-ab: `ResumeOnZoneRoute` and `PurgeHeldOnExpiry`, each alone and together, against off

The A/B pre-registered in [`held-packets-ab.yaml`](../../../tools/bench/campaigns/held-packets-ab.yaml)
(#304, #305, #360), run on 2026-12-25. One source commit (baaa4bb), two families, 20 paired seeds each
(1 to 20).

| Arm − `base` | Cell | dPDR | d(99th-percentile delay) | dNRL | Verdict |
|---|---|---|---|---|---|
| `resume` (`ResumeOnZoneRoute`) | `grid-rwp` | +0.42 pp [−0.38, +1.23] | +7.85 ms [−51.50, +73.40] | −0.52 [−1.10, +0.05] | PAIRED-NOISE |
| `resume` (`ResumeOnZoneRoute`) | `static-mesh` | +0.48 pp [+0.16, +0.79] | +41.95 ms [−143.50, +220.60] | −0.21 [−0.38, −0.04] | PAIRED-IMPROVED |
| `expiry` (`PurgeHeldOnExpiry`) | `grid-rwp` | −0.07 pp [−0.63, +0.49] | −38.00 ms [−96.85, +3.25] | +0.03 [−0.42, +0.48] | PAIRED-NOISE |
| `expiry` (`PurgeHeldOnExpiry`) | `static-mesh` | −0.07 pp [−0.18, +0.03] | +11.35 ms [−1.20, +34.20] | +0.05 [−0.04, +0.13] | PAIRED-NOISE |
| `both` | `grid-rwp` | +0.30 pp [−0.64, +1.24] | +9.65 ms [−44.60, +74.55] | −0.31 [−0.91, +0.29] | PAIRED-NOISE |
| `both` | `static-mesh` | +0.33 pp [+0.02, +0.64] | +70.30 ms [−79.70, +221.30] | −0.15 [−0.32, +0.02] | PAIRED-IMPROVED |

The rule fixed in the plan holds for all three arms: in both cells dPDR's 95 % CI does not lie below
zero and dNRL's does not lie above it. Each switch passes alone and together with the other, so the
rule recommends both to the maintainer as defaults.

A pass means no harm on delivery or load was found, not a gain. For `expiry` no statistically
significant difference was detected, as the plan expected. The small `static-mesh` gain of `resume`
is an observation: the plan fixed no correction for several comparisons. The delay column decides
nothing, as the plan says.

Both switches were off by default when this ran and are on since (maintainer decision 2026-12-25,
#304, #305, #379). [W07] describes neither: `docs/fidelity.md`, "Held data when the destination
enters the zone" and "Local-repair buffer".

- `<cell>-held-packets-ab.txt`: arm `base`; `<cell>-held-packets-ab-<arm>.txt`: that arm. As `ns3-campaign collect` wrote them; each cell's `##PROV##` names its commit, image and dependencies.
- `verdicts.txt`: `ns3-campaign verdicts`, its standard output.
- `runs.tsv`: job → GitHub Actions run ID.

Recompute: `ns3-campaign verdicts tools/bench/campaigns/held-packets-ab.yaml --dir results/cells/held-packets-ab`.
