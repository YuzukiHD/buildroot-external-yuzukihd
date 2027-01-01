/*
* Copyright (c) 2019-2025 Allwinner Technology Co., Ltd. ALL rights reserved.
*
* Allwinner is a trademark of Allwinner Technology Co.,Ltd., registered in
* the the people's Republic of China and other countries.
* All Allwinner Technology Co.,Ltd. trademarks are used with permission.
*
* DISCLAIMER
* THIRD PARTY LICENCES MAY BE REQUIRED TO IMPLEMENT THE SOLUTION/PRODUCT.
* IF YOU NEED TO INTEGRATE THIRD PARTY’S TECHNOLOGY (SONY, DTS, DOLBY, AVS OR MPEGLA, ETC.)
* IN ALLWINNERS’SDK OR PRODUCTS, YOU SHALL BE SOLELY RESPONSIBLE TO OBTAIN
* ALL APPROPRIATELY REQUIRED THIRD PARTY LICENCES.
* ALLWINNER SHALL HAVE NO WARRANTY, INDEMNITY OR OTHER OBLIGATIONS WITH RESPECT TO MATTERS
* COVERED UNDER ANY REQUIRED THIRD PARTY LICENSE.
* YOU ARE SOLELY RESPONSIBLE FOR YOUR USAGE OF THIRD PARTY’S TECHNOLOGY.
*
*
* THIS SOFTWARE IS PROVIDED BY ALLWINNER"AS IS" AND TO THE MAXIMUM EXTENT
* PERMITTED BY LAW, ALLWINNER EXPRESSLY DISCLAIMS ALL WARRANTIES OF ANY KIND,
* WHETHER EXPRESS, IMPLIED OR STATUTORY, INCLUDING WITHOUT LIMITATION REGARDING
* THE TITLE, NON-INFRINGEMENT, ACCURACY, CONDITION, COMPLETENESS, PERFORMANCE
* OR MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE.
* IN NO EVENT SHALL ALLWINNER BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
* SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
* NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
* LOSS OF USE, DATA, OR PROFITS, OR BUSINESS INTERRUPTION)
* HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
* STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
* ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
* OF THE POSSIBILITY OF SUCH DAMAGE.
*/
/*
 * =====================================================================================
 *
 *       Filename:  CdcIonUtil.h
 *
 *    Description:
 *
 *        Version:  1.0
 *        Created:  2020年06月09日 16时31分13秒
 *       Revision:  none
 *       Compiler:  gcc
 *
 *         Author:  YOUR NAME (),
 *        Company:
 *
 * =====================================================================================
 */
#ifndef  CDC_CORE_ION_H
#define  CDC_CORE_ION_H

#ifdef __cplusplus
extern "C" {
#endif

#ifdef CONFIG_AW_VIDEO_KERNEL_ENC
#include <linux/types.h>
#else
#include <stddef.h>
#include <stdint.h>
#include "CdcMemList.h"
#endif

#include "UserKernelAdapter.h"
#include "aw_ion.h"
#include <linux/types.h>
#include <linux/ioctl.h>
#include <linux/dma-buf.h>
#include "veInterface.h"

#if ((defined CONF_KERNEL_VERSION_5_10) || \
     (defined CONF_KERNEL_VERSION_5_15))
#define DMA_HEAP_ALLOC 1
#endif

#define DMA_BUF_BASE           'b'
#define DMA_BUF_IOCTL_SYNC     _IOW(DMA_BUF_BASE, 0, struct dma_buf_sync)
#define DMA_BUF_SYNC_READ      (1 << 0)
#define DMA_BUF_SYNC_WRITE     (2 << 0)
#define DMA_BUF_SYNC_RW        (DMA_BUF_SYNC_READ | DMA_BUF_SYNC_WRITE)
#define DMA_BUF_SYNC_START     (0 << 2)
#define DMA_BUF_SYNC_END       (1 << 2)

#define ION_HEAP_SYSTEM_MASK		(1 << 0)
#define ION_HEAP_TYPE_DMA_MASK		(1 << 1)
#define ION_HEAP_CUSTOM_START_MASK  (1 << 9)

typedef struct BUFFER_NODE
{
    struct aw_mem_list_head i_list;
    unsigned long phy;        //phisical address
    unsigned char *vir;        //virtual address
    unsigned int size;        //buffer size
    unsigned int tee;      //
    unsigned char *user_virt;//
    int dma_buf_fd;
#ifdef CONFIG_AW_VIDEO_KERNEL_ENC
	struct ion_handle *handle;
	struct dma_buf *buf;
	struct dma_buf_attachment *attach;
	struct sg_table *sgt;
	struct ion_heap *heap;
	struct device *dev;
#endif
    aw_ion_user_handle_t usr_handle;
} buffer_node;

typedef struct ION_ALLOC_CONTEXT
{
    ionfd_t                    fd;         // driver handle
    struct aw_mem_list_head    list;       // buffer list
    int                        ref_cnt;    // reference count
    unsigned int               phyOffset;
    VeOpsS*                    ve_ops;
    void*                      ve_self;
    int                        inter_ve;

#ifdef CONFIG_AW_VIDEO_KERNEL_ENC
	struct device *dev;
#endif

} ion_alloc_context;

//No.1 add before linux-5.4
unsigned long CdcIonGetPhyAddr(int fd, uintptr_t handle);
//No.2 add before linux-5.4
int CdcIonMap(int fd, uintptr_t handle);
//No.3 add before linux-5.4
int CdcIonImport(int fd, int share_fd, aw_ion_user_handle_t *ion_handle);
//No.4 add before linux-5.4
int CdcIonFree(int fd, aw_ion_user_handle_t ion_handle);
//No.5 add before linux-5.4
ionfd_t CdcIonOpen(void);
//No.6 add before linux-5.4
int CdcIonClose(int fd);
//No.7 add before linux-5.4
int CdcIonMmap(buffer_node *node, size_t len, unsigned char **pVirAddr);
//No.8 add before linux-5.4
int CdcIonMunmap(size_t len, buffer_node *node);
//No.9 add before linux-5.4
int CdcIonGetMemType(void);
//No.10 add before linux-5.4
unsigned long CdcIonGetTEEAddr(int fd, uintptr_t handle);
//No.11 add before linux-5.4
int CdcIonGetTotalSize(int fd);
//No.12 add before linux-5.4
void CdcIonFlushCache(int fd, int flushAll, void* startAddr, int size);
//No.13 add before linux-5.4
int CdcIonAlloc(int fd, size_t len, size_t align, unsigned int heap_mask, unsigned int flags,
                 buffer_node* node);
//No.14 add before linux-5.4
int CdcIonShare(int fd, aw_ion_user_handle_t handle, int* share_fd);


//No.15 add in linux-5.4
int CdcIonAllocFd(int fd, size_t len, size_t align, unsigned int heap_mask,
                   unsigned int flags, buffer_node* node);
void CdcIonFreeFd(buffer_node *node, VeOpsS *ve_ops, void *ve_self, unsigned b_close_fd);
//No.16 add in linux-5.4
int CdcIonSyncFd(int fd, int handle_fd);
//No.17 add in linux-5.4
int CdcIonQueryHeapCnt(int fd, int* cnt);
//No.18 add in linux-5.4
int CdcIonQueryGetHeaps(int fd, int cnt, void* buffers);
//No.19 add in linux-5.10
int CdcDmaheapAllocFd(int fd,size_t len);
unsigned int CdcIonGetHeapMask(void);
unsigned int CdcIonGetCacheFlags(unsigned char bIsCache);
int get_phy_addr(ion_alloc_context *p_alloc_ctx, int nBufFd, buffer_node *node);
unsigned int CdcIonGetFd(void *buf);
#ifdef __cplusplus
}
#endif


#endif
