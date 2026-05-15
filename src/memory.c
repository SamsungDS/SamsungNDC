#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <immintrin.h>
#include "ndc_internal.h"
#include "alloc_list.h"

static Map_entry *entry_list = NULL;
static pthread_mutex_t entry_list_mutex = PTHREAD_MUTEX_INITIALIZER;

static int register_alloc_info(void *hptr, size_t size)
{
    pthread_mutex_lock(&entry_list_mutex);
    if (insertSorted(&entry_list, hptr, size)) {
        pthread_mutex_unlock(&entry_list_mutex);
        ndcError("Failed to insert new entry into the list.\n");
        return -1;
    }

#ifdef NDC_API_DEBUG
    printList(&entry_list);
#endif

    pthread_mutex_unlock(&entry_list_mutex);
    return 0;
}

static int unregister_alloc_info(void *hptr, size_t *size)
{
    pthread_mutex_lock(&entry_list_mutex);
    Map_entry *target = findEntryByAddr(&entry_list, hptr);
    if (!target) {
        pthread_mutex_unlock(&entry_list_mutex);
        ndcError("Failed to find the entry in the list.\n");
        return -1;
    }

    *size = target->size;
    ndcDebug("Free %p %lu\n", target->addr, target->size);
    if (deleteEntryByAddr(&entry_list, hptr)) {
        pthread_mutex_unlock(&entry_list_mutex);
        ndcError("Failed to delete the entry from the list.\n");
        return -1;
    }

#ifdef NDC_API_DEBUG
    printList(&entry_list);
#endif

    pthread_mutex_unlock(&entry_list_mutex);
    return 0;
}

NDCresult ndcMemGetInfo(uint64_t *total, uint64_t *free)
{
    ndcDebug("[%s:%d]\n", __func__, __LINE__);

    int current_region = get_current_region();

    if (current_region == -1) {
        ndcError("Create or Set the Context first before %s()\n", __func__);
        return NDC_ERROR_NOT_INITIALIZED;
    }

    int fd = open(DEVICE_FILE, O_RDWR);
    if (fd < 0) {
        ndcError("Failed to open %s: %s\n", DEVICE_FILE, strerror(errno));
        if (errno == ENOENT) {
            ndcError("Can't find %s\n", DEVICE_FILE);
            return NDC_ERROR_ITEM_NOT_FOUND;
        } else {
            return NDC_ERROR_UNKNOWN;
        }
    }

    if (ioctl(fd, IOCTL_SELECT_REGION, &current_region) < 0) {
        ndcError("Failed ioctl SELECT_REGION: %s\n", strerror(errno));
        close(fd);
        return NDC_ERROR_INVALID_VALUE;
    }

    struct ndc_mem_info mem_info;
    if (ioctl(fd, IOCTL_GET_MEM_INFO, &mem_info) < 0) {
        ndcError("Failed ioctl GET_MEM_INFO: %s\n", strerror(errno));
        close(fd);
        return NDC_ERROR_INVALID_VALUE;
    }

    ndcDebug("[%s:%d] Region %d: Total memory: %lu bytes, "
        "Free memory: %lu bytes, Allocated memory: %lu bytes\n",
        __func__, __LINE__, current_region, mem_info.total, mem_info.free,
        mem_info.total - mem_info.free);

    *total = mem_info.total;
    *free = mem_info.free;

    close(fd);

    return NDC_SUCCESS;
}

NDCresult ndcMemAlloc(void **hptr, size_t size)
{
    ndcDebug("[%s:%d]\n", __func__, __LINE__);

    int current_region = get_current_region();

    if (current_region == -1) {
        ndcError("Create or Set the Context first before %s()\n", __func__);
        return NDC_ERROR_NOT_INITIALIZED;
    }

    int fd = open(DEVICE_FILE, O_RDWR);
    if (fd < 0) {
        ndcError("Failed to open %s: %s\n", DEVICE_FILE, strerror(errno));
        if (errno == ENOENT) {
            ndcError("Can't find %s\n", DEVICE_FILE);
            return NDC_ERROR_ITEM_NOT_FOUND;
        } else {
            return NDC_ERROR_UNKNOWN;
        }
    }

    if (ioctl(fd, IOCTL_SELECT_REGION, &current_region) < 0) {
        ndcError("Failed ioctl SELECT_REGION: %s\n", strerror(errno));
        close(fd);
        return NDC_ERROR_INVALID_VALUE;
    }

    *hptr = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (hptr == MAP_FAILED) {
        ndcError("Failed mmap: %s\n", strerror(errno));
        close(fd);
        return NDC_ERROR_OUT_OF_MEMORY;
    }

    if (register_alloc_info(*hptr, size)) {
        ndcError("Failed to allocate Map entry: %s\n", strerror(errno));
        if (munmap(*hptr, size) == -1) {
            ndcError("Failed unmap %p\n", *hptr);
            *hptr = NULL;
            close(fd);
            return NDC_ERROR_UNKNOWN;
        }
        *hptr = NULL;
        close(fd);
        return NDC_ERROR_OUT_OF_MEMORY;
    }

    close(fd);

    return NDC_SUCCESS;
}

NDCresult ndcMemFree(void *hptr)
{
    size_t size;

    ndcDebug("[%s:%d]\n", __func__, __LINE__);

    int current_region = get_current_region();

    if (current_region == -1) {
        ndcError("Create or Set the Context first before %s()\n", __func__);
        return NDC_ERROR_NOT_INITIALIZED;
    }

    int fd = open(DEVICE_FILE, O_RDWR);
    if (fd < 0) {
        ndcError("Failed to open %s: %s\n", DEVICE_FILE, strerror(errno));
        if (errno == ENOENT) {
            ndcError("Can't find %s\n", DEVICE_FILE);
            return NDC_ERROR_ITEM_NOT_FOUND;
        } else {
            return NDC_ERROR_UNKNOWN;
        }
    }

    if (ioctl(fd, IOCTL_SELECT_REGION, &current_region) < 0) {
        ndcError("Failed ioctl SELECT_REGION: %s\n", strerror(errno));
        close(fd);
        return NDC_ERROR_INVALID_VALUE;
    }

    if (unregister_alloc_info(hptr, &size)) {
        ndcError("Failed to unregister alloc info\n");
        close(fd);
        return NDC_ERROR_INVALID_VALUE;
    }

    if (munmap(hptr, size) == -1) {
        ndcError("Failed unmap %p\n", hptr);
        close(fd);
        return NDC_ERROR_UNKNOWN;
    }

    close(fd);

    return NDC_SUCCESS;
}

NDCresult ndcMemGetDevicePointer(void **dptr, void *hptr)
{
    ndcDebug("[%s:%d]\n", __func__, __LINE__);

    int current_region = get_current_region();

    if (current_region == -1) {
        ndcError("Create or Set the Context first before %s()\n", __func__);
        return NDC_ERROR_NOT_INITIALIZED;
    }

    int fd = open(DEVICE_FILE, O_RDWR);
    if (fd < 0) {
        ndcError("Failed to open %s: %s\n", DEVICE_FILE, strerror(errno));
        if (errno == ENOENT) {
            ndcError("Can't find %s\n", DEVICE_FILE);
            return NDC_ERROR_ITEM_NOT_FOUND;
        } else {
            return NDC_ERROR_UNKNOWN;
        }
    }

    if (ioctl(fd, IOCTL_SELECT_REGION, &current_region) < 0) {
        ndcError("Failed ioctl SELECT_REGION: %s\n", strerror(errno));
        close(fd);
        return NDC_ERROR_INVALID_VALUE;
    }

    struct ndc_user_query trans_query;
    trans_query.user_vaddr = (uint64_t) hptr;

    if (ioctl(fd, IOCTL_GET_DEVICE_PTR, &trans_query) < 0) {
        ndcError("Failed ioctl GET_DEVICE_PTR: %s\n", strerror(errno));
        close(fd);
        return NDC_ERROR_INVALID_VALUE;
    }

    ndcDebug("[%s:%d] Region %d: HostVA: %lu, DevicePA: %lu 0x%x\n",
        __func__, __LINE__, current_region, trans_query.user_vaddr,
        trans_query.device_offset, trans_query.device_offset);
    *dptr = (void*) trans_query.device_offset;

    close(fd);

    return NDC_SUCCESS;
}

#define CACHE_LINE      ((uintptr_t)64)
void ndcMemFlushCpuCache(const void *hptr, size_t size)
{
    if (!hptr || !size) {
        ndcError("Bad parameters: %s\n", __func__);
        return;
    }

    uintptr_t uptr;;

    /*
     * Loop through cache-line-size (typically 64B) aligned chunks
     * covering the given range.
     */
    for (uptr = (uintptr_t)hptr & ~(CACHE_LINE - 1);
                    uptr < (uintptr_t)hptr + size; uptr += CACHE_LINE)
        _mm_clflush((char *)uptr);

    _mm_sfence();
}
