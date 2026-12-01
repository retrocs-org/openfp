# Hill defender validation — 2026-11-28

Hill bots previously stopped receiving hill assignments as soon as their team
held the hill. The candidate keeps that assignment while ownership remains,
counts only active teammates that are neither respawning nor eliminated, and
keeps flag recovery, critical repairs and nearby base threats ahead of hill duty.
Other modes and the simulation rules are unchanged; the server records bot inputs.
Legacy replays without recorded bot commands retain their original AI policy.

The unchanged baseline was built before editing the policy. Both Release engines
were snapshotted by the tournament runner. An exploratory change that placed the
hill above flag retrieval performed poorly and was discarded. The retained change
scored 76–52 on four development terrains in three-minute games. A first check
on four separate terrains scored 73–55, with an interval that included an even
result. The policy was then frozen for the longer validation below.

| Hill terrain variant | Candidate wins | Baseline wins | Games |
|---|---:|---:|---:|
| Rust Road | 48 | 16 | 64 |
| Two Dunes | 31 | 33 | 64 |
| Obsidian Pass | 42 | 22 | 64 |
| Long Marsh | 43 | 21 | 64 |
| Total | 164 | 92 | 256 |

Validation used 128 complete side-swapped pairs, normal/hard difficulty, the
server profile, sixteen seeds and a six-minute time limit. Team size was capped
by each map's capacity (up to three per side). 208 games ended before the time
limit; the remaining 48 used the game's time-limit result. No pair was incomplete
or had a simulation mismatch. Candidate score was 64.1%, with a map/seed-cluster
bootstrap 95% interval of 58.6–69.9% (64 clusters, 4,000 fixed-seed resamples).

This supports the hill-specific correction on these terrains. Two Dunes is
nearly even, and the sample does not establish stronger play in every world,
mode, team size or against humans. The longer validation reuses terrain/seed
combinations from the first separate-terrain check; it is not an independent
third experiment. Raw counts from the two durations should not be pooled.

[Machine-readable evidence](benchmarks/ai-hill-2026-11-28.json) records engine/map
hashes, source hashes, settings and each pair's seed, winner, duration and checksum.
Evaluation maps copy bundled terrains and change only `mode=hill`; the game's
bundled map catalogue is unchanged. Keep the baseline engine before rebuilding
the candidate, create those temporary variants, then run:

```sh
python3 tools/ai_tournament.py \
  --engine /path/to/candidate/ofp_match \
  --opponent-engine /path/to/baseline/ofp_match \
  --matches 128 --minutes 6 --jobs 4 --levels normal hard \
  --profiles server --side 3 --replays 8 --timeout 120 \
  --map /tmp/hill/ctf-rust-road-hill.ofpmap \
  --map /tmp/hill/ctf-two-dunes-hill.ofpmap \
  --map /tmp/hill/ctf-obsidian-pass-hill.ofpmap \
  --map /tmp/hill/ctf-long-marsh-hill.ofpmap \
  --out /path/to/new-results
```

The `ai_objectives` regression test checks owned/enemy hill targeting and the
higher priority of flag return and critical repairs. Recorded games replay the
official inputs rather than rerunning a policy from another build.

The full replay suite initially exposed an older storm/hill recording that
recomputed its AI. A compatibility guard now keeps that legacy policy. All golden
replays verify unchanged. Eight additional six-minute scenarios (the four
validation terrains at both difficulties) produce byte-identical evaluation
output between the final guarded build and the measured candidate snapshot.
