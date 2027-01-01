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

#include <errno.h>
#include <string.h>

#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
//#include <stdatomic.h> //some compile not support
#include <unistd.h>

#include "cdc_log.h"
#include "aw_ion.h"
#include "CdcIonUtil.h"

#define UNUSA_PARAM(param) (void)param

enum ion_version { ION_VERSION_UNKNOWN, ION_VERSION_MODERN, ION_VERSION_LEGACY };

//static atomic_int g_ion_version = ATOMIC_VAR_INIT(ION_VERSION_UNKNOWN);

int CdcIonIsLegacy(int fd) {
    int version = ION_VERSION_UNKNOWN;
    //int version = atomic_load_explicit(&g_ion_version, memory_order_acquire);
    //if (version == ION_VERSION_UNKNOWN) {
        /**
          * Check for FREE IOCTL here; it is available only in the old
          * kernels, not the new ones.
          */
        //TODO: use another way or silient the error log in this call.
        int err = CdcIonFree(fd, (aw_ion_user_handle_t)NULL);
        version = (err == -ENOTTY) ? ION_VERSION_MODERN : ION_VERSION_LEGACY;
    //    atomic_store_explicit(&g_ion_version, version, memory_order_release);
    //}

    return version == ION_VERSION_LEGACY;
}

int CdcIonMap(int fd, uintptr_t handle)
{
    int ret;
    aw_ion_fd_data_t fd_data;
    fd_data.handle = (aw_ion_user_handle_t)handle;
    ret = ioctl(fd, AW_MEM_ION_IOC_MAP, &fd_data);
    if(ret)
    {
        loge("CdcIonGetFd map other dev's handle err, ret %d, dmabuf fd 0x%08x\n",
                                                                ret, fd_data.aw_fd);
        return -1;
    }
    return fd_data.aw_fd;
}

int CdcIonImport(int fd, int share_fd, aw_ion_user_handle_t *ion_handle)
{
    int ret;
    aw_ion_fd_data_t fd_data;

    memset(&fd_data, 0, sizeof(aw_ion_fd_data_t));
    fd_data.aw_fd = share_fd;
    ret = ioctl(fd, AW_MEM_ION_IOC_IMPORT, &fd_data);
    if(ret)
    {
        loge("CdcIonImport get ion_handle err, ret %d\n",ret);
        return -1;
    }

    *ion_handle = fd_data.handle;
    return 0;
}

int CdcIonShare(int fd, aw_ion_user_handle_t handle, int* share_fd)
{
    int ret;
    aw_ion_fd_data_t data = {
        .handle = handle,
    };

    if (!CdcIonIsLegacy(fd))
    {
        loge("ion kernel driver not support, you should use ohter func");
        return -1;
    }
    if (share_fd == NULL)
    {
        loge("fd pointer is null");
        return -1;
    }

    ret = ioctl(fd, AW_MEM_ION_IOC_SHARE, &data);
    if (ret < 0)
    {
        loge("share fail, ret:%d fd:%d", ret, data.aw_fd);
        return -1;
    }

    *share_fd = data.aw_fd;
    return ret;
}

int CdcIonAlloc(int fd, size_t len, size_t align, unsigned int heap_mask, unsigned int flags,
                 buffer_node* node)
{
    int ret = 0;
    aw_ion_user_handle_t *handle = &node->usr_handle;

    if ((handle == NULL) || (!CdcIonIsLegacy(fd)))
    {
        loge("ion kernel driver not support, you should use ohter func");
        return -1;
    }
    aw_ion_allocation_data_t data = {
        .aw_len = len, .aw_align = align, .aw_heap_id_mask = heap_mask, .flags = flags,
    };

    ret = ioctl(fd, AW_MEM_ION_IOC_ALLOC, &data);
    if (ret < 0)
    {
        loge("CdcIonAlloc err, ret %d\n",ret);
        return -1;
    }

    *handle = data.handle;

    return ret;
}

int CdcIonAllocFd(int fd, size_t len, size_t align, unsigned int heap_mask, unsigned int flags,
                 buffer_node* node) {
    int ret = 0;
    int* handle_fd = &node->dma_buf_fd;

    if (!handle_fd)
    {
        loge("fd pointer is null");
        return -1;
    }

    if (!CdcIonIsLegacy(fd)) {
        struct aw_ion_new_alloc_data data = {
            .len = len,
            .heap_id_mask = heap_mask,
            .flags = flags,
        };
        ret = ioctl(fd, AW_ION_IOC_NEW_ALLOC, &data);
        if (ret < 0)
        {
            loge("new alloc fail");
            return -1;
        }
        *handle_fd = data.fd;
    } else {
        ret = CdcIonAlloc(fd, len, align, heap_mask, flags, node);
        if (ret < 0)
        {
            loge("alloc fail");
            return -1;
        }
        ret = CdcIonShare(fd, node->usr_handle, handle_fd);
        if (ret < 0)
        {
            loge("alloc fail");
            return -1;
        }
        ret = CdcIonFree(fd, node->usr_handle);
    }
    return ret;
}

void CdcIonFreeFd(buffer_node *node, VeOpsS *ve_ops, void *ve_self, unsigned b_close_fd)
{
    struct user_iommu_param nIommuBuffer;
#if KERNEL_VERSION_OLD
    if(CdcIonGetMemType() == MEMORY_IOMMU )
    {
        logv("ion_pfree: fd:%d, iommu_addr:%x\n", node->dma_buf_fd, node->phy);
        nIommuBuffer.fd = node->dma_buf_fd;
        nIommuBuffer.iommu_addr = node->phy;
        if(CdcVeFreeIommuAddr(ve_ops, ve_self, &nIommuBuffer) < 0)
            loge("VeFreeIommuAddr error\n");
    }
#else
    nIommuBuffer.fd = node->dma_buf_fd;
    nIommuBuffer.iommu_addr = node->phy;
    logv("ion pfree: fd:%d, iommu_addr:%lx\n", node->dma_buf_fd, node->phy);

    if(CdcVeFreeIommuAddr(ve_ops, ve_self, &nIommuBuffer) < 0)
        loge("VeFreeIommuAddr error\n");
#endif

    CdcIonMunmap(node->size, node);
	if (b_close_fd && node->dma_buf_fd >= 0)
		close(node->dma_buf_fd);
}

int CdcDmaheapAllocFd(int fd,size_t len)
{
    int ret = 0;
    aw_dma_heap_allocation_data_t heap_data = {
        .len = len,
        .fd_flags = O_RDWR | O_CLOEXEC,
        };

    ret = ioctl(fd, AW_DMA_HEAP_IOCTL_ALLOC, &heap_data);
    if (ret < 0)
    {
        loge("CdcDmaheapAllocFd err, ret %d\n",ret);
        loge("CdcDmaheapAllocFd err errno=%d reason=%s",errno,strerror(errno));
        return -1;
    }
    logv("ret:%d heap_data.fd:%d",ret,heap_data.fd);
    return heap_data.fd;
}

int CdcIonSyncFd(int fd, int handle_fd)
{
    int ret = 0;
    aw_ion_fd_data_t data = {
        .aw_fd = handle_fd,
    };

    if (!CdcIonIsLegacy(fd))
    {
        loge("ion kernel driver not support, you should use ohter func");
        return -1;
    }

    ret = ioctl(fd, AW_MEM_ION_IOC_SYNC, &data);
    if(ret < 0)
    {
        loge("CdcIonAlloc err, ret %d\n",ret);
        return -1;
    }
    return 0;
}

int CdcIonQueryHeapCnt(int fd, int* cnt) {
    int ret;
    struct aw_ion_heap_query query;

    if (!cnt)
    {
        loge("cnt pointer is null");
        return -1;
    }
    memset(&query, 0, sizeof(query));

    ret = ioctl(fd, AW_ION_IOC_HEAP_QUERY, &query);
    if (ret < 0)
    {
        loge("query fail\n");
        return -1;
    }
    *cnt = query.cnt;
    return ret;
}

int CdcIonQueryGetHeaps(int fd, int cnt, void* buffers) {
    int ret;
    struct aw_ion_heap_query query = {
        .cnt = cnt, .heaps = (uintptr_t)buffers,
    };

    ret = ioctl(fd, AW_ION_IOC_HEAP_QUERY, &query);
    if (ret < 0)
    {
        loge("get heaps fail\n");
        return -1;
    }
    return ret;
}


int CdcIonFree(int fd, aw_ion_user_handle_t ion_handle)
{
    int ret;
    aw_ion_handle_data_t sIonHandleData;

    memset(&sIonHandleData, 0, sizeof(aw_ion_handle_data_t));
    sIonHandleData.handle = ion_handle;
    ret = ioctl(fd, AW_MEM_ION_IOC_FREE, &sIonHandleData);
    if(ret < 0)
    {
        if(errno != ENOTTY)
            loge("free ion_handle err, ret %d errno:%d",ret, errno);
        return -errno;
    }
    return 0;
}

ionfd_t CdcIonOpen(void)
{
    //const char file_name[64] = "/dev/dma_heap/system";
    const char file_name[64] = "/dev/dma_heap/system-uncached";
#if DMA_HEAP_ALLOC
    int fd = -1;
    if(CdcIonGetMemType() == MEMORY_IOMMU)
    {
        logd("open ion, file_name = %s", file_name);
        fd = open(file_name, O_RDONLY | O_CLOEXEC);
    }
    else
    {
        logd("open /dev/dma_heap/reserved");
        fd = open("/dev/dma_heap/reserved", O_RDONLY | O_CLOEXEC);
    }
    logv("fd:%d",fd);
    if (fd < 0)
        loge("open /dev/dma_heap failed: %s\n",strerror(errno));
#else
    int fd = open("/dev/ion", O_RDWR);
    if (fd < 0)
        loge("open /dev/ion failed: %s\n",strerror(errno));
#endif
    return fd;
}

int CdcIonClose(int fd)
{
    int ret = close(fd);
    if (ret < 0)
    {
        loge("CdcIonClose failed with code %d: %s\n", ret, strerror(errno));
        return -errno;
    }
    return ret;
}

int CdcIonMmap(buffer_node *node, size_t len, unsigned char **pVirAddr)
{
    /* mmap to user */
    *pVirAddr = mmap(NULL, len, PROT_READ|PROT_WRITE, MAP_SHARED, node->dma_buf_fd, 0);
    if(MAP_FAILED == pVirAddr)
    {
        loge("CdcIonMmap failed: %s\n", strerror(errno));
        return -errno;
    }

    return 0;
}

int CdcIonMunmap(size_t len, buffer_node *node)
{
    int ret;
    ret = munmap((void*)node->vir, len);
    if(ret)
    {
		loge("CdcIonMunmap failed: %s\n", strerror(errno));
        return -errno;
    }

    return 0;
}

unsigned long CdcIonGetTEEAddr(int fd, uintptr_t handle)
{
    int ret = 0;
    aw_sunxi_phys_data_t tee_data;
    aw_ion_custom_data_t custom_data;

    if (!CdcIonIsLegacy(fd))
    {
        loge("ion kernel driver not support, you should use ohter func");
        return -1;
    }

    memset(&tee_data, 0, sizeof(aw_sunxi_phys_data_t));
    tee_data.handle = (aw_ion_user_handle_t)handle;
    custom_data.aw_cmd = ION_IOC_SUNXI_TEE_ADDR;
    custom_data.aw_arg = (unsigned long)&tee_data;
    ret = ioctl(fd, AW_MEM_ION_IOC_CUSTOM, &custom_data);
    if(ret)
    {
        loge("ION_IOC_CUSTOM get TEE addr err, ret %d\n", ret);
        return 0;
    }
    return tee_data.phys_addr;
}

int CdcIonGetMemType(void)
{
    MEMORY_TYPE eMemoryType = MEMORY_NORMAL;

#ifdef CONF_USE_IOMMU
    eMemoryType = MEMORY_IOMMU;
#else
    struct stat iommu_sysfs;
    if (stat("/sys/class/iommu", &iommu_sysfs) == 0 && S_ISDIR(iommu_sysfs.st_mode))
    {
        eMemoryType = MEMORY_IOMMU;
    }
#endif
    //eMemoryType = MEMORY_NORMAL;
    logv("eMemoryType = %d", eMemoryType);
    return eMemoryType;
}

unsigned long CdcIonGetPhyAddr(int fd, uintptr_t handle)
{

    unsigned long phy = 0;
    int ret = 0;
    aw_ion_custom_data_t custom_data;
    aw_sunxi_phys_data_t phys_data;

    if (!CdcIonIsLegacy(fd))
    {
        loge("ion kernel driver not support, you should use ohter func");
        return 0;
    }

    if(CdcIonGetMemType() != MEMORY_IOMMU)
    {

        memset(&phys_data, 0, sizeof(aw_sunxi_phys_data_t));
        custom_data.aw_cmd = ION_IOC_SUNXI_PHYS_ADDR;
        phys_data.handle = (aw_ion_user_handle_t)handle;
        custom_data.aw_arg = (unsigned long)&phys_data;
        ret = ioctl(fd, AW_MEM_ION_IOC_CUSTOM, &custom_data);
        if(ret < 0)
        {
            loge("CdcIonGetPhyAdr AW_MEM_ION_IOC_CUSTOM error\n");
            phy = 0;
        }
        phy = phys_data.phys_addr;
    }
    else
    {
        loge("mem type is iommu, we not support");
    }

    return phy;
}

int get_phy_addr(ion_alloc_context *p_alloc_ctx, int nBufFd, buffer_node *node)
{
    struct user_iommu_param nIommuBuffer;
    unsigned long *pAddr = &node->phy;
#if KERNEL_VERSION_OLD
    unsigned long phy = 0;
    int ret = 0;
    aw_ion_user_handle_t ion_handle;

    if(CdcIonGetMemType() == MEMORY_IOMMU)
    {
        nIommuBuffer.fd = nBufFd;
        CdcVeGetIommuAddr(p_alloc_ctx->ve_ops, p_alloc_ctx->ve_self, &nIommuBuffer);

        if(nIommuBuffer.iommu_addr & 0xff)
        {
            loge("get iommu addr maybe wrong:%x", nIommuBuffer.iommu_addr);
            return -1;
        }
        logv("ion_alloc_palloc: fd:%d, iommu_addr:%x", nIommuBuffer.fd,
            nIommuBuffer.iommu_addr);

        *pAddr = (unsigned long)nIommuBuffer.iommu_addr;
    }
    else
    {
        ret = CdcIonImport(p_alloc_ctx->fd, nBufFd, &ion_handle);
        if(ret < 0)
        {
            loge("import fail");
            return -1;
        }

        phy = CdcIonGetPhyAddr(p_alloc_ctx->fd, ion_handle);
        if(ret <= 0)
        {
            loge("get phy fail");
            return -1;
        }

        *pAddr = phy;
    }

#else
    UNUSA_PARAM(p_alloc_ctx->fd);

    nIommuBuffer.fd = nBufFd;
    CdcVeGetIommuAddr(p_alloc_ctx->ve_ops, p_alloc_ctx->ve_self, &nIommuBuffer);
    if(nIommuBuffer.iommu_addr & 0xff)
    {
        loge("get iommu addr maybe wrong:%x", nIommuBuffer.iommu_addr);
        return -1;
    }

    *pAddr = (unsigned long)nIommuBuffer.iommu_addr;
#endif
    return 0;
}

//note: please check whether kernel support, i can't find kernel support now
//maybe in a branch which i don't konw, func in here just for compatible
int CdcIonGetTotalSize(int fd)
{
    int ret = 0;

    sunxi_pool_info_t binfo = {
        .total   = 0,    // mb
        .free_kb  = 0, //the same to free_mb
        .free_mb = 0,
    };

    aw_ion_custom_data_t cdata;

    if (!CdcIonIsLegacy(fd))
    {
        loge("ion kernel driver not support, you should use ohter func");
        return -1;
    }

    cdata.aw_cmd = ION_IOC_SUNXI_POOL_INFO;
    cdata.aw_arg = (unsigned long)&binfo;
    ret = ioctl(fd, AW_MEM_ION_IOC_CUSTOM, &cdata);
    if (ret < 0){
        logw("Failed to ioctl ion device, errno:%s\n", strerror(errno));
        return -1;
    }

    logd(" ion dev get free pool [%d MB], total [%d MB]\n", binfo.free_mb, binfo.total / 1024);
    ret = binfo.total;

    return ret;
}

void CdcIonFlushCache(int fd, int flushAll, void* startAddr, int size)
{
    aw_cache_range_t range;
    int ret;

#ifdef CONF_KERNEL_VERSION_3_4
    aw_ion_custom_data_t custom_data;
    if(flushAll)
    {
        ret = ioctl(fd, ION_IOC_SUNXI_FLUSH_ALL, 0);
    }
    else
    {
        range.start = (unsigned long)startAddr;
        range.end = (unsigned long)startAddr + size;

        custom_data.aw_cmd = ION_IOC_SUNXI_FLUSH_RANGE;
        custom_data.aw_arg = (unsigned long)&range;
        ret = ioctl(fd, AW_MEM_ION_IOC_CUSTOM, &custom_data);
    }
    if (ret)
    {
        loge("ION_IOC_CUSTOM failed \n");
    }
#elif (defined CONF_KERNEL_VERSION_3_10) || (defined CONF_KERNEL_VERSION_4_9)
    if(flushAll)
    {
        ret = ioctl(fd, ION_IOC_SUNXI_FLUSH_ALL, 0);
    }
    else
    {
        range.start = (unsigned long)startAddr;
        range.end = (unsigned long)startAddr + size;
        logv("start:%p, end:%llx, size:%lx(%ld)\n", startAddr, range.end, (long)size, (long)size);
        ret = ioctl(fd, ION_IOC_SUNXI_FLUSH_RANGE, &range);
    }
    if (ret)
    {
        loge("ION_IOC_SUNXI_FLUSH_RANGE failed errno: %d, ret: %d", errno, ret);
    }
#else
    UNUSA_PARAM(range);
    UNUSA_PARAM(fd);
    UNUSA_PARAM(ret);
    UNUSA_PARAM(flushAll);
    UNUSA_PARAM(startAddr);
    UNUSA_PARAM(size);
    loge("this kernel version we no support");

#endif

    return;
}

unsigned int CdcIonGetHeapMask(void)
{
    unsigned int heap_mask;

    if(CdcIonGetMemType() == MEMORY_IOMMU)
    {
        heap_mask = AW_SYSTEM_HEAP_MASK | AW_CARVEROUT_HEAP_MASK;
    }
    else
    {
        // logd("ji*****dma heap");
#if CONF_USE_ION_SIZE_POOL_HEAP
        heap_mask = AW_ION_HEAP_CUSTOM_START | AW_CARVEROUT_HEAP_MASK;
#else
        heap_mask = AW_DMA_HEAP_MASK | AW_CARVEROUT_HEAP_MASK;
#endif
    }

    return heap_mask;
}

unsigned int CdcIonGetCacheFlags(unsigned char bIsCache)
{
    unsigned int flags = 0;

    if(bIsCache != 0)
        flags = AW_ION_CACHED_FLAG | AW_ION_CACHED_NEEDS_SYNC_FLAG;

    return flags;
}

unsigned int CdcIonGetFd(void *buf)
{
    UNUSA_PARAM(buf);
    return -1;
}
