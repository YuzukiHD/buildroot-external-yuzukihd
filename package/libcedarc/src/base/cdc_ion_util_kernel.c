/*
* Copyright (c) 2008-2016 Allwinner Technology Co. Ltd.
* All rights reserved.
*
* File : cdcionUtil.c
* Description : copy form android for ion
* Author : jilinglin@allwinnertech.com
*
* History :
* Comment :
*/

#include <linux/ion.h>
#include <linux/dma-noncoherent.h>
#include "cdc_log.h"
#include "CdcIonUtil.h"
#include "EncAdapter.h"

#define MEM_SUCC 1
#define MEM_FAIL -1

unsigned long CdcIonGetPhyAddr(int fd, uintptr_t handle)
{
    return 0;
}
//No.2 add before linux-5.4
int CdcIonMap(int fd, uintptr_t handle)
{
    return 0;
}
//No.3 add before linux-5.4
int CdcIonImport(int fd, int share_fd, aw_ion_user_handle_t *ion_handle)
{
    return 0;
}
//No.4 add before linux-5.4
int CdcIonFree(int fd, aw_ion_user_handle_t ion_handle)
{
    return 0;
}
//No.5 add before linux-5.4
ionfd_t CdcIonOpen(void)
{
    return MEM_SUCC;
}
//No.6 add before linux-5.4
int CdcIonClose(int fd)
{
    return 0;
}
//No.7 add before linux-5.4
int CdcIonMmap(buffer_node *node, size_t len, unsigned char **pVirAddr)
{
	node->vir = dma_buf_vmap(node->buf);
    node->user_virt = node->vir;
	*pVirAddr = node->vir;
	if (IS_ERR_OR_NULL(node->vir)) {
		loge("ion_map_kernel failed!!\n");
        return MEM_FAIL;
	}
    return MEM_SUCC;
}
//No.8 add before linux-5.4
int CdcIonMunmap(size_t len, buffer_node *node)
{
	dma_buf_vunmap(node->buf, node->vir);
    return MEM_SUCC;
}
//No.9 add before linux-5.4
int CdcIonGetMemType(void)
{
    return 0;
}
//No.10 add before linux-5.4
unsigned long CdcIonGetTEEAddr(int fd, uintptr_t handle)
{
    return 0;
}
//No.11 add before linux-5.4
int CdcIonGetTotalSize(int fd)
{
    return 0;
}

static phys_addr_t virt_to_phys_from_pg(unsigned long addr)
{
	pgd_t *pgd;
	p4d_t *p4d;
	pud_t *pud;
	pmd_t *pmd;
	pte_t *pte;
	unsigned long address = addr;
	phys_addr_t phys_addr;

	//pr_err(" 0x%px 0x%x----\n",current->mm, addr);
	if (current->mm)
		pgd = pgd_offset(current->mm, address);
	else
		pgd = pgd_offset_k(address);
	if (!pgd_present(*pgd))
		return 0;
	p4d = p4d_offset(pgd, address);
	if (!p4d_present(*p4d))
		return 0;
	pud = pud_offset(p4d, address);
	if (!pud_present(*pud))
		return 0;
	pmd = pmd_offset(pud, address);
	if (!pmd_present(*pmd))
		return 0;
	pte = pte_offset_map(pmd, address);
	if (!pte_present(*pte))
		return 0;
	// cal physical address
	phys_addr = (pte_pfn(*pte) << PAGE_SHIFT) | (address & ~PAGE_MASK);

	//pr_err(" 0x%pad ==== \n",&phys_addr);
	return phys_addr;
}
//No.12 add before linux-5.4
void CdcIonFlushCache(int fd, int flushAll, void* startAddr, int size)
{
	phys_addr_t paddr = virt_to_phys_from_pg((unsigned long)startAddr);
	if (paddr) {
		struct device dev = { 0 };
		dma_sync_single_for_device(&dev, paddr, size,
					DMA_BIDIRECTIONAL);
	} else {
		loge("faile to look up %p in pagetable, ptr invalid", startAddr);
	}
    return;
}
//No.13 add before linux-5.4
int CdcIonAlloc(int fd, size_t len, size_t align, unsigned int heap_mask,
                   unsigned int flags, buffer_node* node)
{
	node->buf = ion_alloc(len, heap_mask, flags);
	//node->dma_buf_fd = -1;
	if (IS_ERR_OR_NULL(node->buf)) {
		loge("ion_alloc failed, size=%d 0x%p!", len, node->buf);
		return MEM_FAIL;
	}
    return MEM_SUCC;
}
//No.14 add before linux-5.4
int CdcIonShare(int fd, aw_ion_user_handle_t handle, int* share_fd)
{
    return 0;
}

//No.15 add in linux-5.4
int CdcIonAllocFd(int fd, size_t len, size_t align, unsigned int heap_mask,
                   unsigned int flags, buffer_node* node)
{
	int ret = CdcIonAlloc(fd, len, align, heap_mask, flags, node);
#if 0
	if (ret == MEM_SUCC) {
		node->dma_buf_fd = dma_buf_fd(node->buf, O_RDWR | O_CLOEXEC);
		if (node->dma_buf_fd < 0) {
			logw("dma_buf_fd err share_fd %d", node->dma_buf_fd);
			dma_buf_put(node->buf);
			return MEM_FAIL;
		}
		node->buf = dma_buf_get(node->dma_buf_fd);
		if (IS_ERR_OR_NULL(node->buf)) {
			logd("ion_alloc failed, size=%d 0x%p!", len, node->buf);
			return MEM_FAIL;
		}
		loge("dma_buf_fd err share_fd %d", node->dma_buf_fd);
	} else {
		return MEM_FAIL;
	}
#endif
    return ret;
}

int get_phy_addr(ion_alloc_context *p_alloc_ctx, int nBufFd, buffer_node *node)
{
	struct dma_buf_attachment *attachment;
	struct sg_table *sgt;
	int ret = -1;

	if (IS_ERR(node->buf)) {
		pr_err("dma_buf is null\n");
		return ret;
	}

	attachment = dma_buf_attach(node->buf, get_device(p_alloc_ctx->dev));
	if (IS_ERR(attachment)) {
		pr_err("dma_buf_attach failed\n");
		goto err_buf_attach;
	}

	sgt = dma_buf_map_attachment(attachment, DMA_FROM_DEVICE);

	if (IS_ERR_OR_NULL(sgt)) {
		pr_err("dma_buf_map_attachment failed\n");
		goto err_buf_map_attachment;
	}

	node->phy = (void *)sg_dma_address(sgt->sgl);
	node->sgt = sgt;
	node->attach = attachment;
	ret = 0;
	goto exit;

err_buf_map_attachment:
	dma_buf_unmap_attachment(attachment, sgt, DMA_FROM_DEVICE);
err_buf_attach:
	dma_buf_detach(node->buf, attachment);
exit:
	return ret;
}

static void free_phy_addr(buffer_node *node)
{
	dma_buf_unmap_attachment(node->attach, node->sgt, DMA_FROM_DEVICE);
	dma_buf_detach(node->buf, node->attach);
}

void CdcIonFreeFd(buffer_node *node, VeOpsS *ve_ops, void *ve_self, unsigned b_close_fd)
{
	logv("buf 0x%px priv 0x%px", node->buf, node->buf->priv);
	CEDARC_UNUSE(ve_ops);
	CEDARC_UNUSE(ve_self);
	CEDARC_UNUSE(b_close_fd);
	struct dma_buf *buf = node->buf;

	logv("ssize %d file 0x%px vmapping_counter %d vmap_ptr 0x%px exp_name %s name %s ",
		buf->size, buf->file, buf->vmapping_counter, buf->vmap_ptr,
		buf->exp_name, buf->name);//, buf->size, buf->size, buf->size,
		//buf->size, buf->size, buf->size, buf->size, buf->size, buf->size, buf->size,);

	free_phy_addr(node);
	if (node->vir) {
		dma_buf_vunmap(buf, node->vir);
		node->vir = NULL;
	}
	dma_buf_put(buf);

    return ;
}
//No.16 add in linux-5.4
int CdcIonSyncFd(int fd, int handle_fd)
{
    return 0;
}
//No.17 add in linux-5.4
int CdcIonQueryHeapCnt(int fd, int* cnt)
{
    return 0;
}
//No.18 add in linux-5.4
int CdcIonQueryGetHeaps(int fd, int cnt, void* buffers)
{
    return 0;
}
//No.19 add in linux-5.10
int CdcDmaheapAllocFd(int fd,size_t len)
{
    return 0;
}

unsigned int CdcIonGetHeapMask(void)
{
    unsigned int heap_mask;
#if defined(CONFIG_SUNXI_IOMMU)
	heap_mask = 1 << ION_HEAP_TYPE_SYSTEM;
#else
	heap_mask = ION_HEAP_CUSTOM_START_MASK;
#endif
    return heap_mask;
}

unsigned int CdcIonGetCacheFlags(unsigned char bIsCache)
{
	if (bIsCache)
		return ION_FLAG_CACHED;
	else
		return 0;
}

unsigned int CdcIonGetFd(void *buf)
{
	struct dma_buf *dma_buf = (struct dma_buf *)buf;
	unsigned int buf_fd = dma_buf_fd(dma_buf, O_RDWR | O_CLOEXEC);
	if (buf_fd < 0) {
		loge("dma_buf_fd err share_fd %d", buf_fd);
		//dma_buf_put(dma_buf);
		return MEM_FAIL;
	}
    return buf_fd;
}
