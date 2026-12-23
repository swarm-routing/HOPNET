# flood-jitter-ab: `FloodJitter` 0.01 s against off

The A/B pre-registered in [`flood-jitter-ab.yaml`](../../../tools/bench/campaigns/flood-jitter-ab.yaml)
(#306, #310, #344), run on 2026-12-23. One source commit (e883180), two families, 20 paired seeds each.

| Cell | dPDR, `jitter` − `base` | dNRL | Verdict |
|---|---|---|---|
| `grid-rwp` | −9.52 pp [−11.01, −8.04] | +34.72 [+33.18, +36.26] | PAIRED-WORSE |
| `static-mesh` | +1.08 pp [−1.81, +3.97] | +25.68 [+24.68, +26.67] | PAIRED-WORSE |

`FloodJitter` stays off by default.

- `<cell>-flood-jitter-ab.txt`: arm `base`; `<cell>-flood-jitter-ab-jitter.txt`: arm `jitter`. As `ns3-campaign collect` wrote them; each cell's `##PROV##` names its commit, image and dependencies.
- `verdicts.txt`: `ns3-campaign verdicts`, its standard output.
- `runs.tsv`: job → GitHub Actions run ID.

Recompute: `ns3-campaign verdicts tools/bench/campaigns/flood-jitter-ab.yaml --dir results/cells/flood-jitter-ab`.
