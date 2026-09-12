// SPDX-License-Identifier: GPL-2.0
#include <linux/slab.h>
#include <linux/mm.h>
#include <linux/vmalloc.h>
#include <rdma/uverbs_ioctl.h>
#include <rdma/ib_user_verbs.h>
#include "tbv.h"
#include "verbs_internal.h"
#include "perf.h"

/*
 * Userspace-mapped completion queue (proto/tbv_cq_shm.h).
 *
 * Ported from PR #76 (afrog33k, mmap: publish the completion queue to
 * userspace) and its follow-up 3fb4406 (keep the kernel's ib_wc ring out of
 * the user mapping) onto the split verbs_cq.c layout.  When the provider does
 * not offer a large enough create_cq response, nothing is mapped and the
 * userspace side falls back to the ioctl poll path unchanged.
 */

static void tbv_cqe_from_wc(struct ib_uverbs_wc *u, const struct ib_wc *wc)
{
	u->wr_id = wc->wr_id;
	u->status = wc->status;
	u->opcode = wc->opcode;
	u->vendor_err = wc->vendor_err;
	u->byte_len = wc->byte_len;
	u->qp_num = wc->qp ? wc->qp->qp_num : 0;
	u->ex.imm_data = wc->ex.imm_data;
	u->src_qp = wc->src_qp;
	u->wc_flags = wc->wc_flags;
	u->pkey_index = wc->pkey_index;
	u->slid = wc->slid;
	u->sl = wc->sl;
	u->dlid_path_bits = wc->dlid_path_bits;
}

int tbv_create_cq(struct ib_cq *cq, const struct ib_cq_init_attr *attr,
			 struct uverbs_attr_bundle *attrs)
{
	struct tbv_cq *tcq = container_of(cq, struct tbv_cq, base);
	struct ib_udata *udata = attrs ? &attrs->driver_udata : NULL;
	size_t len;

	if (!attr || attr->cqe <= 0 || attr->cqe > TBV_IBDEV_MAX_CQE)
		return -EINVAL;

	/*
	 * ONLY the header and the uapi wire-format ring are mapped to userspace.
	 *
	 * The kernel's own ib_wc ring is kcalloc'd SEPARATELY and is deliberately
	 * NOT in the mapped buffer: struct ib_wc carries `struct ib_qp *qp`, a live
	 * kernel pointer, and anything in this buffer is readable by the process
	 * that created the CQ. The uapi ring is safe because ib_uverbs_wc carries
	 * qp_num (a u32), not a pointer.
	 */
	len = PAGE_SIZE + PAGE_ALIGN(attr->cqe * sizeof(*tcq->shm_ring));
	tcq->mmap_buf = vmalloc_user(len);
	if (!tcq->mmap_buf)
		return -ENOMEM;
	memset(tcq->mmap_buf, 0, len);
	tcq->mmap_len = len;
	tcq->entries = kcalloc(attr->cqe, sizeof(*tcq->entries), GFP_KERNEL);
	if (!tcq->entries) {
		vfree(tcq->mmap_buf);
		tcq->mmap_buf = NULL;
		return -ENOMEM;
	}
	tcq->shm = tcq->mmap_buf;
	tcq->shm_ring = (struct ib_uverbs_wc *)((char *)tcq->mmap_buf + PAGE_SIZE);

	tcq->shm->magic = TBV_CQ_SHM_MAGIC;
	tcq->shm->abi = TBV_CQ_SHM_ABI;
	tcq->shm->cqe = attr->cqe;
	tcq->shm->entry_size = sizeof(struct ib_uverbs_wc);
	tcq->shm->ring_offset = PAGE_SIZE;
	tcq->shm->map_len = len;
	spin_lock_init(&tcq->lock);
	tcq->owner = tbv_ibdev_state(cq->device);
	tcq->cqe = attr->cqe;

	if (udata && udata->outlen >= sizeof(struct tbv_uresp_create_cq)) {
		struct tbv_uresp_create_cq uresp = {};
		struct tbv_ucontext *ctx =
			rdma_udata_to_drv_context(udata, struct tbv_ucontext, base);
		struct tbv_cq_mmap_entry *me;

		if (!ctx)
			goto out_count;
		me = kzalloc(sizeof(*me), GFP_KERNEL);
		if (me) {
			me->address = tcq->mmap_buf;
			if (!rdma_user_mmap_entry_insert(&ctx->base, &me->rdma_entry, len)) {
				tcq->mmap_entry = me;
				uresp.cq_mmap_offset =
					rdma_user_mmap_get_offset(&me->rdma_entry);
				uresp.cqe = attr->cqe;
				uresp.shm_abi = TBV_CQ_SHM_ABI;
				/* Published so the provider maps the whole
				 * buffer in ONE mmap. */
				uresp.map_len = len;
				if (ib_copy_to_udata(udata, &uresp, sizeof(uresp))) {
					rdma_user_mmap_entry_remove(&me->rdma_entry);
					tcq->mmap_entry = NULL;
				}
			} else {
				kfree(me);
			}
		}
	}
out_count:
	atomic_inc(&tcq->owner->verbs_cqs);
	return 0;
}

int tbv_mmap(struct ib_ucontext *context, struct vm_area_struct *vma)
{
	struct rdma_user_mmap_entry *entry;
	struct tbv_cq_mmap_entry *me;
	unsigned long len = vma->vm_end - vma->vm_start;
	int ret;

	if (vma->vm_start & (PAGE_SIZE - 1)) {
		pr_info("tbv: mmap pgoff=%lu len=%lu REJECTED: start %#lx is not page aligned\n",
			vma->vm_pgoff, len, vma->vm_start);
		return -EINVAL;
	}
	entry = rdma_user_mmap_entry_get(context, vma);
	if (!entry) {
		pr_info("tbv: mmap pgoff=%lu len=%lu REJECTED: no mmap entry at that pgoff\n",
			vma->vm_pgoff, len);
		return -EINVAL;
	}
	me = container_of(entry, struct tbv_cq_mmap_entry, rdma_entry);
	ret = remap_vmalloc_range(vma, me->address, 0);
	pr_info("tbv: mmap pgoff=%lu len=%lu -> %d\n", vma->vm_pgoff, len, ret);
	rdma_user_mmap_entry_put(entry);
	return ret;
}

void tbv_mmap_free(struct rdma_user_mmap_entry *entry)
{
	struct tbv_cq_mmap_entry *me =
		container_of(entry, struct tbv_cq_mmap_entry, rdma_entry);

	kfree(me);
}

int tbv_destroy_cq(struct ib_cq *cq, struct ib_udata *udata)
{
	struct tbv_cq *tcq = container_of(cq, struct tbv_cq, base);

	if (tcq->owner)
		atomic_dec(&tcq->owner->verbs_cqs);
	if (tcq->mmap_entry)
		rdma_user_mmap_entry_remove(&tcq->mmap_entry->rdma_entry);
	kfree(tcq->entries);
	vfree(tcq->mmap_buf);
	return 0;
}

int tbv_cq_push(struct tbv_cq *tcq, const struct ib_wc *wc)
{
	struct ib_qp *overflow_qp = NULL;
	unsigned long flags;
	bool notify = false;
	int ret = 0;
	u64 start = tbv_perf_clock();
	struct tbv_perf_id perf = {};
	u32 produced, consumed;

	if (start && wc) {
		perf.src_qp = wc->qp ? wc->qp->qp_num : 0;
		perf.wr_id = wc->wr_id;
		perf.bytes = wc->byte_len;
		perf.opcode = wc->opcode;
		perf.tx = wc->opcode < IB_WC_RECV;
	}

	spin_lock_irqsave(&tcq->lock, flags);
	produced = READ_ONCE(tcq->shm->produced);
	consumed = READ_ONCE(tcq->shm->consumed);
	if (produced - consumed >= tcq->cqe) {
		/*
		 * Advance a sequence, never a latch. A sticky flag made the CQ
		 * permanently dead, and perftest's `do { } while (ne == 0)` poll
		 * loop spins on it forever.
		 */
		WRITE_ONCE(tcq->shm->ovf_seq, tcq->shm->ovf_seq + 1);
		if (tcq->owner)
			atomic64_inc(&tcq->owner->data_cq_overflow);
		pr_info_ratelimited("tbv: CQ overflow cqe=%u produced=%u consumed=%u\n",
				    tcq->cqe, produced, consumed);
		if (tcq->notify_armed) {
			tcq->notify_armed = false;
			notify = true;
		}
		if (wc && wc->qp)
			overflow_qp = wc->qp;
		ret = -ENOSPC;
		goto out;
	}

	/* Timestamp before publishing: even a concurrently observed CQ entry
	 * cannot precede this marker. It includes the small publication cost. */
	tbv_perf_mark(&perf, "cq_publish", wc->status != IB_WC_SUCCESS ? -EIO : 0, 0);
	tcq->entries[tcq->tail] = *wc;
	if (wc)
		tbv_cqe_from_wc(&tcq->shm_ring[tcq->tail], wc);
	smp_wmb();
	WRITE_ONCE(tcq->shm->produced, produced + 1);
	tcq->tail = (tcq->tail + 1) % tcq->cqe;
	if (tcq->notify_armed) {
		tcq->notify_armed = false;
		notify = true;
	}
out:
	spin_unlock_irqrestore(&tcq->lock, flags);
	tbv_perf_span(&perf, "cq_push", start,
		      ret ?: (wc && wc->status != IB_WC_SUCCESS ? -EIO : 0),
		      (wc ? wc->status << 1 : 0) | notify);
	if (overflow_qp)
		tbv_ibdev_cq_overflow(overflow_qp);
	start = tbv_perf_clock();
	if (notify && tcq->base.comp_handler) {
		tcq->base.comp_handler(&tcq->base, tcq->base.cq_context);
		tbv_perf_span(&perf, "cq_notify", start, ret, 0);
	}
	return ret;
}

int tbv_poll_cq(struct ib_cq *cq, int num_entries, struct ib_wc *wc)
{
	struct tbv_cq *tcq = container_of(cq, struct tbv_cq, base);
	unsigned long flags;
	int polled = 0;
	u32 produced, consumed;

	if (num_entries <= 0 || !wc)
		return 0;

	spin_lock_irqsave(&tcq->lock, flags);
	/*
	 * The kernel's own poll is a second CONSUMER of the same ring, so it
	 * reports overflow on the same terms as the provider's: once per
	 * event, and without killing the CQ. A client uses one path or the
	 * other for a given CQ, never both at once.
	 */
	if (READ_ONCE(tcq->shm->ovf_seq) != tcq->ovf_seen) {
		tcq->ovf_seen = READ_ONCE(tcq->shm->ovf_seq);
		spin_unlock_irqrestore(&tcq->lock, flags);
		return -EIO;
	}
	produced = READ_ONCE(tcq->shm->produced);
	consumed = READ_ONCE(tcq->shm->consumed);
	while (polled < num_entries && produced - consumed > 0) {
		wc[polled++] = tcq->entries[consumed % tcq->cqe];
		consumed++;
	}
	if (polled)
		WRITE_ONCE(tcq->shm->consumed, consumed);
	spin_unlock_irqrestore(&tcq->lock, flags);

	return polled;
}

int tbv_req_notify_cq(struct ib_cq *cq, enum ib_cq_notify_flags flags)
{
	struct tbv_cq *tcq = container_of(cq, struct tbv_cq, base);
	unsigned long irq_flags;
	int ret;

	spin_lock_irqsave(&tcq->lock, irq_flags);
	if (READ_ONCE(tcq->shm->ovf_seq) != tcq->ovf_seen) {
		tcq->ovf_seen = READ_ONCE(tcq->shm->ovf_seq);
		ret = -EIO;
	} else {
		tcq->notify_armed = true;
		ret = tbv_cq_pending(tcq) != 0;
	}
	spin_unlock_irqrestore(&tcq->lock, irq_flags);
	return ret;
}
