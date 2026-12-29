# Credits and attribution

This repository is the internal merged fork of **thunderbolt-ibverbs**
maintained by Vality (`https://github.com/Vality/thunderbolt-ibverbs`), branch
`internal/merged`. It is a derivative work of the upstream project and of
several forks; every merged commit keeps its original author and commit
message, and this file records where each piece of work came from.

The whole tree is distributed under **GPL-2.0** (see `LICENSE`). Individual
files carry their own SPDX identifiers that were preserved verbatim:

| SPDX | Scope |
|---|---|
| `GPL-2.0` (incl. `GPL-2.0-only`) | kernel module, proto/, most tools |
| `GPL-2.0 OR BSD-3-Clause` | `userspace/usb4_rdma/*`, `proto/tbv_cq_shm.h` — dual licensed, GPL-2.0-compatible |
| `MIT` | `userspace/bench/*` benchmark tools — GPL-2.0-compatible |

All licenses in the tree are GPL-2.0-compatible; no GPL-3.0 or source-restricted
code was merged.

## Upstream projects and forks

### hellas-ai/thunderbolt-ibverbs — canonical upstream
- URL: https://github.com/hellas-ai/thunderbolt-ibverbs
- License: GPL-2.0 (repo `LICENSE`, file headers `SPDX-License-Identifier: GPL-2.0`)
- Base commit used for the fork: `96e0725` (`Run pull request checks in GitHub Actions (#91)`), 2026-11-23.
- This is the original project (research RDMA-over-USB4/Thunderbolt driver);
  all other repositories below are forks or PR branches of it.
- Main historical authors (git shortlog of the base): georgewhewell, Sven Neuhaus,
  lfthht, Zander van der Meer, Richard Kuo, David Canar, julius brockelmann.
- Note: `abliter8-ai/thunderbolt-ibverbs` is a fork of hellas-ai (not a
  separate upstream). Its `main` is hellas-ai plus a Lenovo Purwa hardware
  patch (`24f740d`), which was **not** merged (hardware-specific).

### neuhaus/donnerkeule — primary merge base
- URL: https://github.com/neuhaus/donnerkeule (fork of hellas-ai/thunderbolt-ibverbs)
- License: GPL-2.0 (same tree, `LICENSE`)
- Branch/commit: `main` at `0d38536` (`Add USB4 H2H and thunderbolt-ringfix tooling, refresh charts`), 2026-11-22; 123 commits over merge-base `d9c099b`.
- Author: Sven Neuhaus (plus the upstream authors above).
- What it contributes: multi-rail bonding/striping (e.g. `f6a875c`, `31873d1`),
  `dmabuf_verbs` / `verbs_dmabuf.c` DMA-BUF transport, native framed mode,
  PSN hash reorder (`683e178`), MR page index (`d8f191a`), `native_domain_mask`
  (`abd5953`), split verbs files (`verbs_cq.c`, `verbs_mr.c`,
  `verbs_control.c`, `verbs_dmabuf.c`, `verbs_internal.h`), Apple transport
  removal (`614484b`), loopback ring (`fa5f397`), `tools/thunderbolt-ringfix`
  and `tools/usb4-h2h`, v0.4.0 release (`57a610d`).

### pleite/thunderbolt-ibverbs — hardening and reliability commits
- URL: https://github.com/pleite/thunderbolt-ibverbs (fork of hellas-ai/thunderbolt-ibverbs)
- License: GPL-2.0
- Branch/commit: `main` at `42e7010`, 204 commits over merge-base `8f70523`.
- Authors: pleite, copilot-swe-agent[bot], and the upstream authors.
- Merged inline (cherry-picked with `-x`, authorship preserved):
  - `7dae511` — `fix(proto/reliability): bound dedup/ACK window to TBV_REL_ORDER_MAX (R1)` (copilot-swe-agent[bot]) → `6a588cd`
  - `4e8d5fa` — `Add retry backoff+jitter schedule and test` (copilot-swe-agent[bot]) → `c1ea431`
  - `e2e1436` + `b238016` — `Randomize MR rkey/lkey with CSPRNG (S1)` / `Harden MR key scope and document security model` (copilot-swe-agent[bot]) → ported to `kernel/verbs_mr.c` in `3bbad4e`
- Evaluated but deferred (see `MERGE-NOTES.md`): ibdev_*.c split, `tbv_compat.c`,
  peer auth sessions, debugfs/configfs root gate, resource limits, QP teardown
  and hot-unplug rework, docs/roadmap tree.

### PR branches on hellas-ai (merged from contributor forks)
- **#88** mminggmmingg — `mminggmmingg/thunderbolt-ibverbs`:
  - Author: mminggmmingg <ear09park2772@gmail.com>
  - Commit `c7a00e7` — `path: reserve credits for the whole raw stream before starting it`
  - License: GPL-2.0 (same tree) → cherry-picked as `292a709`.
  - Fixes the raw-stream credit deadlock seen with vLLM TP=2 / RCCL writes.
- **#90** mminggmmingg — `ibdev: wait for queued frames before retrying an RNR-NAKed send`, commit `48e4a2b`.
  - License: GPL-2.0. **Not merged**: identical behaviour is already present in
    donnerkeule (`6cee59a`, `kernel: let an RNR-waiting native send finish its
    attempt before retrying`); the cherry-pick produced a dead duplicate block.
- **#76** afrog33k (Ronald Adonyo <ronald@salespatter.io>) — `afrog33k/tbv-fleet-pr` `feat/mmap-cq`:
  - Commits `745c9f5` (`mmap: publish the completion queue to userspace`) and
    `3fb4406` (`mmap: keep the kernel's ib_wc ring out of the user mapping (kernel pointer leak)`).
  - License: GPL-2.0; adds `proto/tbv_cq_shm.h` and
    `userspace/usb4_rdma/tbv_cq_shm.h` (dual `GPL-2.0 OR BSD-3-Clause`).
  - Ported onto the split `kernel/verbs_cq.c` layout as `265ad83`.
- **#77** afrog33k (`536c4a6`, stacked on #75 `2b65af3`) — **not merged**:
  Apple-only base (#75) and an older kernel layout, and it ships generated
  `.patch`/`.orig` files. Evaluated and skipped.
- **#89** (in upstream main via merge `ec442f6`) — mminggmmingg (`65e2d5e`,
  `191c034`) and georgewhewell (`c788a1f`) — send-cancel-scan fast path +
  #91 CI checks (`9ae42f0`, `96e0725`). License GPL-2.0.
- **#52** georgewhewell (`codex/gda-v2-rebased-port`) — **not merged**.

### Local cluster patch (Vality)
- Source: node `192.168.0.67`, `/var/tmp/thunderbolt-ibverbs`, uncommitted
  working tree on top of hellas-ai `96e0725` (`kernel/ibdev.c`, `kernel/path.c`).
- Author: Vality (local internal patch).
- `tbv_link_identity` symmetric `usb4_rdmaN` naming by unordered XDomain UUID
  pair → `2efeb8e`; `path.c` kvcalloc/kvfree → `fb2fec9`.
- Not submitted upstream.

### Evaluated and skipped
- **brntech/usb4-rdma** (`54a97a9`, GPL-2.0, 2026-12-15) — separate driver for
  Linux 7.4-rc2 batched ring API; not kernel-compatible with 7.2/7.3 and a
  different design. Not merged.
- **abliter8-ai/thunderbolt-ibverbs** (`24f740d`) — Lenovo Purwa hardware
  patch; skipped.
- OdinLink-Five (no SPDX license), strix-rdma/USB4STREAM, strix-dual-exp
  (TB5-v2 only) — skipped.

## License compliance
- `LICENSE` is the verbatim GNU GPL v2 text from upstream.
- All upstream file headers and SPDX lines are preserved; commits retain
  original authorship and commit messages (`git log` shows the original
  authors and `(cherry picked from commit ...)` trailer where applicable).
