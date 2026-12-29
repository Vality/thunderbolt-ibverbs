# MERGE-NOTES — internal/merged branch

Internal merged fork built for the Vality cluster. Base = `neuhaus/donnerkeule`
`main` (the "primary base"), with selected upstream PRs, `pleite` hardening
commits, and the local cluster naming patch applied on top. Do **not** open a
pull request to upstream from this branch (local naming patch is not for
upstream submission yet).

## Base chain

```
neuhaus/donnerkeule main          0d38536  (123 commits over d9c099b; v0.4.0 = 57a610d)
  + merge hellas-ai/thunderbolt-ibverbs main 96e0725 (via origin/main)
      #89 65e2d5e, 191c034, c788a1f  (send cancel-scan skip)
      #91 9ae42f0, 96e0725           (CI: pull request checks)
  + cherry-pick c7a00e7  (PR #88, mminggmmingg)
  + port of PR #76       745c9f5 + 3fb4406 (afrog33k / Ronald Adonyo)
  + cherry-pick 7dae511  (pleite: reliability dedup/ACK window R1)
  + cherry-pick 4e8d5fa  (pleite: retry backoff + jitter)
  + port e2e1436 + b238016 (pleite: CSPRNG MR keys)
  + local cluster patch  (192.168.0.67: tbv_link_identity, kvcalloc)
```

Remote for donor: `neuhaus` → https://github.com/neuhaus/donnerkeule.git
(`origin` is the Vality fork of `hellas-ai/thunderbolt-ibverbs`).

## What was merged, in order

| # | Commit here | Source | Source commit / author | Notes |
|---|---|---|---|---|
| 1 | `ec442f6` | merge `origin/main` (hellas-ai `96e0725`) | `96e0725` CI + `65e2d5e`/`191c034`/`c788a1f` (#89) | Conflict in `kernel/ibdev.c`: took ours (donnerkeule). Donnerkeule already skips the cancel walk for successful never-retransmitted sends (`c3c7ba4` + `6cee59a` lineage), so #89's `tbv_send_ctx_tx_idle()` is functionally subsumed; the upstream hunk also carried Apple-SQ code that donnerkeule removed in `614484b`. |
| 2 | `292a709` | PR #88 (cherry-pick `-x` `c7a00e7`, mminggmmingg) | `path: reserve credits for the whole raw stream before starting it` | Applied cleanly to donnerkeule's `path.c` credit scheduler. |
| 3 | `265ad83` | PR #76 (port of `745c9f5` + `3fb4406`, Ronald Adonyo) | `mmap: publish the completion queue...` + `...kernel pointer leak` | Manual port: CQ struct moved/updated in `kernel/verbs_internal.h` (`shm`, `shm_ring`, `tail`, `ovf_seen`, `mmap_buf/len/entry`, `tbv_cq_mmap_entry`), `struct tbv_ucontext` moved to `verbs_internal.h`, new `tbv_cqe_from_wc`/`tbv_mmap`/`tbv_mmap_free`/`tbv_cq_pending` and reworked `create_cq`/`destroy_cq`/`cq_push`/`poll_cq`/`req_notify_cq` in `kernel/verbs_cq.c`, `.mmap`/`.mmap_free` added to `tbv_ibdev_ops` in `kernel/ibdev.c`. Userspace `create_cq` keeps donnerkeule's `if (!cq->base_cq.cqe) cq->base_cq.cqe = num_cqe;` fallback (6d48c2e) below the new mmap block. Both `tbv_cq_shm.h` copies identical. |
| 4 | `6a588cd` | pleite `7dae511` (cherry-pick `-x`, copilot-swe-agent[bot]) | `fix(proto/reliability): bound dedup/ACK window to TBV_REL_ORDER_MAX (R1)` | Clean; `proto/reliability.c` was untouched by donnerkeule. |
| 5 | `c1ea431` | pleite `4e8d5fa` (cherry-pick `-x`) | `Add retry backoff+jitter schedule and test` | Clean auto-merge (`kernel/ibdev.c` hunk only renames the `retries` argument and passes `send->retries` to `tbv_send_retry_jiffies`). |
| 6 | `3bbad4e` | pleite `e2e1436` + `b238016` (ported) | `Randomize MR rkey/lkey with CSPRNG (S1)` / `Harden MR key scope...` | Ported to `kernel/verbs_mr.c`: `tbv_mr_insert_random_key()` (`get_random_u32`, key 0 skipped, `-EBUSY` retried, 16 attempts), separate `lkey`/`rkey` inserted into `verbs_mrs_xa`, both erased in `tbv_dereg_mr`. Replaces the incrementing `tbv_mr_key` counter. |
| 7 | `2efeb8e` | local cluster patch (node 192.168.0.67, `kernel/ibdev.c`) | `tbv_link_identity` | Ported on top of donnerkeule naming: `tbv_ibdev_rail_name_index()` returns `(jhash2(unordered {local_uuid, remote_uuid}) % 2000) * 8 + (rail_id & 7)` when UUIDs exist; keeps donnerkeule's loopback branch (`!rail->peer->xd` → `peer_id - 1` for non-hw ring) and domain/native_lane fallback. `#include <linux/jhash.h>` added. |
| 8 | `fb2fec9` | local cluster patch (node 192.168.0.67, `kernel/path.c`) | kvcalloc/kvfree | Second hunk of the same local working tree, applied to the two pools that still exist on donnerkeule (data frames, control packets). |

## Not merged (evaluated)

- **PR #90** (`48e4a2b`, mminggmmingg, `ibdev: wait for queued frames before retrying an RNR-NAKed send`):
  superseded. `kernel/ibdev.c` on donnerkeule already has this exact block
  (introduced by `6cee59a`, "An RNR can arrive while the attempt it answers is
  still being sent; retry once its frames drained"), so the cherry-pick added a
  second, unreachable copy next to the existing retry block. Dropped.
- **PR #77** (`536c4a6`, afrog33k, UC reliability series) and **#75**
  (`2b65af3`, Apple NHI interrupt throttle): Apple-only base, written against
  the pre-donnerkeule monolithic kernel layout (donnerkeule removed Apple
  transport in `614484b` and split verbs files), and ships generated
  `*.patch`/`*.orig` files at the repo root. Skipped.
- **PR #52** (georgewhewell, draft): skipped.
- **pleite broad sweep** (deferred, conflicts with donnerkeule rewrite):
  `ibdev_*.c` split (donnerkeule has its own split), `tbv_compat.c` (Apple
  ring-throttle compat, irrelevant after Apple removal), peer auth sessions,
  debugfs/configfs root gate (donnerkeule already has `production_mode` while
  pleite's patch re-adds `tbnet_identity` debug fields that no longer exist),
  resource/peer limits, QP teardown/hot-unplug rework, docs/roadmap tree.
  See `CREDITS.md` for pointers. These remain available on
  `pleite/thunderbolt-ibverbs` (`main`), base `8f70523`.
- **brntech/usb4-rdma** (`54a97a9`, GPL-2.0): separate driver requiring Linux
  7.4-rc2 batched ring API; not kernel-compatible with the 7.2/7.3 target.
  Checked its AMD host-reset patch and batched-ring idea — not liftable here.
- **abliter8-ai/thunderbolt-ibverbs** (`24f740d`): Lenovo Purwa hardware patch,
  skipped.

## Known unresolved issues / risks

- **Upstream #92**: DMA-BUF rails stop around ~8100 s uptime with credit
  release `-107` on donnerkeule `bc3fee1` / 0.4.0. Not fixed here; relevant
  when running long soak tests. Repro/notes: hellas-ai issue #92.
- PR #76 mmap CQ has not been tested on hardware in this merge; build-only
  verification so far (see "Verification" below). Fallback path is unchanged
  when the kernel doesn't offer the mapping.
- Local naming patch changes `usb4_rdmaN` numbering for hardware rails (hash
  based instead of domain/lane based); tooling/scripts that pin to a specific
  number may need updating.
- `tbv_link_identity` assumes `rail->peer->xd->local_uuid` / `remote_uuid` are
  valid pointers; falls back to old naming otherwise.

## Verification done in this branch

- `make -C kernel KDIR=/lib/modules/7.3.9-arch1-1/build KVER=7.3.9-arch1-1`
  (module build, gcc 16.2.1) — passes, `thunderbolt_ibverbs.ko` links.
- `userspace/usb4_rdma`: `cmake` cannot be run standalone (needs an
  rdma-core source tree for `rdma_provider()`); `gcc -fsyntax-only` fails
  because provider-private `infiniband/driver.h` is not installed on this box.
  Not compiled here.
- No module load, no hardware or network touched.
- `git diff --check` on every commit added by this merge (kernel/, proto/,
  userspace/, docs) passes; pre-existing trailing whitespace in donor data
  files (bench CSVs, SVGs, kernel patches) is unchanged.
