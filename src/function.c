#include "ndc_internal.h"
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <emmintrin.h>
#include <pthread.h>
#include <stdatomic.h>

/* Command Opcode*/
#define NDC_CMD_LOAD_KERNEL         0x1
#define NDC_CMD_UNLOAD_KERNEL       0x2
#define NDC_CMD_ACTIVATE_KERNEL     0x3
#define NDC_CMD_DEACTIVATE_KERNEL   0x4
#define NDC_CMD_EXECUTE_KERNEL      0x5

/* Return Code */
#define STATUS_SUCCESS                      0x0
#define STATUS_TOO_BIG_BINARY_SIZE          0x1
#define STATUS_SLOT_IS_OCCUPIED             0x2
#define STATUS_SLOT_IS_EMPTY                0x3
#define STATUS_KERNEL_IS_NOT_ACTIVATED      0x4
#define STATUS_INVALID_ARGUMENT             0x5
#define STATUS_KERNEL_IS_ALREADY_ACTIVATED  0x6

static NDCfunc_st funclists[MAX_FUNC_COUNT];
static pthread_mutex_t funclists_mutex = PTHREAD_MUTEX_INITIALIZER;
static uint16_t base_id;
static atomic_ushort counter = 0;

void init_cmd_id_base()
{
    srand(time(NULL) ^ getpid());
    base_id = (rand() & 0x000F) << 12; // FIXME should be more random
}

uint16_t generate_cmd_id()
{
    uint16_t count = atomic_fetch_add(&counter, 1) & 0x0FFF;
    return base_id | count;
}

void clear_function_by_module(NDCmodule mod)
{
    if (!mod)
        return;

    pthread_mutex_lock(&funclists_mutex);

    for (int i = 0; i < MAX_FUNC_COUNT; i++) {
        if (funclists[i].mod == mod)
            funclists[i].mod = NULL;
    }

    pthread_mutex_unlock(&funclists_mutex);
}

int set_new_func(NDCmod_st *mod, const char *fname)
{
    int rc = 0;
    struct stat file_stat;

    if (stat(fname, &file_stat) != 0) {
        ndcError("Failed to get file attributes: %s\n", strerror(errno));
        return errno;
    }

    unsigned char hash[EVP_MAX_MD_SIZE];
    unsigned int hash_len;

    rc = calculate_sha256(fname, hash, &hash_len);
    if (rc) {
        ndcError("Failed to sha256sum file: %s\n", strerror(rc));
        return rc;
    }

    ndcDebug("[%s:%d] hash length: %d\n", __func__, __LINE__, hash_len);

    // XOR
    uint64_t func_id = 0;
    for (int j = 0; j < hash_len; j += 8) {
        uint64_t part = 0;
        for (int k = 0; k < 8 && (j + k) < hash_len; k++) {
            part = (part << 8) | hash[j + k];
        }
        ndcDebug("[%s:%d] part: 0x%16lx, func_id: 0x%16lx\n",
                    __func__, __LINE__, part, func_id);
        func_id ^= part;
    }

    ndcDebug("[%s:%d] XOR-ed hash: 0x%lx\n", __func__, __LINE__, func_id);

    pthread_mutex_lock(&funclists_mutex);
    for (int i = 0; i < MAX_FUNC_COUNT; i++) {
        if (funclists[i].mod)
            continue;

        funclists[i].mod = mod;
        snprintf(funclists[i].name, MAX_NAME_LEN, "%s", fname);
        funclists[i].size = file_stat.st_size;
        funclists[i].identifier = func_id;
        funclists[i].slot_idx = -1;

        pthread_mutex_unlock(&funclists_mutex);
        return rc;
    }

    ndcError("[%s:%d] No space left in funclists\n", __func__, __LINE__);

    pthread_mutex_unlock(&funclists_mutex);
    return ENOSPC;
}

static int get_file_size(const char *src_path, size_t *file_size)
{
    int fd_src = -1, rc;
    struct stat st;

    if (!src_path || !file_size)
        return EINVAL;

    if ((fd_src = open(src_path, O_RDONLY)) < 0) {
        rc = errno;
        ndcError("Failed to open %s: %s\n", src_path, strerror(rc));
        return rc;
    }

    if (fstat(fd_src, &st) < 0) {
        rc = errno;
        ndcError("Invalid fstat: %s\n", strerror(rc));
        close(fd_src);
        return rc;
    }

    *file_size = st.st_size;
    if (*file_size == 0) {
        ndcError("%s is empty\n", src_path);
        close(fd_src);
        return EINVAL;
    }

    return 0;
}

#define CHUNK_SIZE     64        // 64 bytes per chunk
static int copy_file_to_cxl(const char *src_path, void *hptr, size_t file_size)
{
    int fd_src = -1;
    struct stat st;
    off_t offset;
    char buf[CHUNK_SIZE];
    ssize_t nread;

    if (!src_path || !hptr || file_size == 0)
        return -1;

    if ((fd_src = open(src_path, O_RDONLY)) < 0) {
        ndcError("Failed to open %s: %s\n", src_path, strerror(errno));
        return -1;
    }

    ndcDebug("%s size = %lld bytes\n", src_path, (long long)file_size);
    ndcDebug("Start to copy file to device memory ...\n");
    for (offset = 0; offset < file_size; offset += CHUNK_SIZE) {
        size_t to_read = (file_size - offset > CHUNK_SIZE)
                           ? CHUNK_SIZE
                           : (size_t)(file_size - offset);

        if ((nread = pread(fd_src, buf, to_read, offset)) < 0) {
            ndcError("Error in pread()\n");
            close(fd_src);
            return -1;
        }

        memcpy(hptr + offset, buf, to_read);
        for (size_t i = 0; i < to_read; i += 64) {
            _mm_clflush(hptr + offset + i);
        }
        _mm_sfence();
    }
    printf("\n"); /* for progress bar */
    ndcDebug("Finished copying %lld bytes to device memory\n",
           (long long)file_size);

    close(fd_src);
    return 0;
}

static pthread_mutex_t load_kernel_mutex = PTHREAD_MUTEX_INITIALIZER;
static int __load_kernel(NDCdev_internal *dev, NDCfunc_st *func)
{
    int rc = 0, slot;
    NDCreq_st req;
    NDCresp_st resp;
    NDCresult result;
    void *hptr, *dptr;
    size_t file_size;

    pthread_mutex_lock(&load_kernel_mutex);
    rc = find_kernel_from_slot(dev, func);
    if (rc) {
        pthread_mutex_unlock(&load_kernel_mutex);
        return rc;
    }

    if (func->slot_idx != -1) {
        ndcDebug("Kernel is already loaded\n");
        pthread_mutex_unlock(&load_kernel_mutex);
        return 0;
    }

    rc = get_empty_slot(dev, &slot);
    if (rc) {
        ndcError("No empty slot: %s\n", strerror(rc));
        pthread_mutex_unlock(&load_kernel_mutex);
        return rc;
    }

    ndcDebug("Load Kernel: slot: %d, identifier: 0x%lx\n",
             slot, func->identifier);

    rc = get_file_size(func->name, &file_size);
    if (rc) {
        ndcError("Failed to get file size: %s\n", func->name);
        pthread_mutex_unlock(&load_kernel_mutex);
        return rc;
    }

    result = ndcMemAlloc(&hptr, file_size);
    if (result != NDC_SUCCESS) {
        ndcError("Failed to allocation device memory\n");
        pthread_mutex_unlock(&load_kernel_mutex);
        return ENOMEM;
    }

    if (0 != copy_file_to_cxl(func->name, hptr, file_size)) {
        ndcError("Failed to write kernel to device\n");
        ndcMemFree(hptr);
        pthread_mutex_unlock(&load_kernel_mutex);
        return EINVAL;
    }

    result = ndcMemGetDevicePointer(&dptr, hptr);
    if (result != NDC_SUCCESS) {
        ndcError("Failed to get device pointer\n");
        ndcMemFree(hptr);
        pthread_mutex_unlock(&load_kernel_mutex);
        return EINVAL;
    }

    req.identifier = generate_cmd_id();
    req.opcode = NDC_CMD_LOAD_KERNEL;
    req.field0 = ((slot << 0) | ((uint64_t)func->size << 32));
    req.field1 = (func->size << 0);
    req.field2 = func->identifier;
    req.baddr0 = (uint64_t)dptr;
    req.baddr1 = 0;

    rc = write_to_enqueue(dev, &req);
    if (rc) {
        if (rc != EBUSY)
            ndcError("Failed to enqueue command\n");
        ndcMemFree(hptr);
        pthread_mutex_unlock(&load_kernel_mutex);
        return rc;
    }

    // FIXME Under the assumption that the kernel executed first is executed first.
    rc = read_from_resp_queue(dev, &req, &resp);
    if (rc) {
        ndcError("Failed to read response queue\n");
        ndcMemFree(hptr);
        pthread_mutex_unlock(&load_kernel_mutex);
        return rc;
    }

    ndcMemFree(hptr);

    if (resp.status == NDC_SUCCESS) {
        func->slot_idx = slot;
        pthread_mutex_unlock(&load_kernel_mutex);
        return 0;
    }

    pthread_mutex_unlock(&load_kernel_mutex);
    return EINVAL;
}

static int __activate_kernel(NDCdev_internal *dev, NDCfunc_st *func)
{
    int rc = 0;
    NDCreq_st req;
    NDCresp_st resp;

    rc = find_kernel_from_slot(dev, func);
    if (rc)
        return rc;

    if (check_kernel_activated(dev, func)) {
        ndcDebug("Kernel is already activated\n");
        return 0;
    }

    req.identifier = generate_cmd_id();
    req.opcode = NDC_CMD_ACTIVATE_KERNEL;
    req.field0 = (func->slot_idx << 0);
    req.field1 = 0;
    req.field2 = 0;
    req.baddr0 = 0;
    req.baddr1 = 0;

    rc = write_to_enqueue(dev, &req);
    if (rc) {
        if (rc != EBUSY)
            ndcError("Failed to enqueue command\n");
        return rc;
    }

    // FIXME Under the assumption that the kernel executed first is executed first.
    rc = read_from_resp_queue(dev, &req, &resp);
    if (rc) {
        ndcError("Failed to read response queue\n");
        return rc;
    }

    if (resp.status == NDC_ERROR_ALREADY_ACTIVATED) {
        ndcDebug("Already activated\n");
        return NDC_SUCCESS;
    }

    if (resp.status != NDC_SUCCESS) {
        ndcError("Failed to activate kernel\n");
        return NDC_ERROR_UNKNOWN;
    }

    return rc;
}

static int __execute_kernel(NDCdev_internal *dev, NDCfunc_st *func, void *args)
{
    int rc = 0;
    NDCreq_st req;
    NDCresp_st resp;

    req.identifier = generate_cmd_id();
    req.opcode = NDC_CMD_EXECUTE_KERNEL;
    req.field0 = (func->slot_idx << 0);
    req.field1 = 0;
    req.field2 = 0;
    req.baddr0 = (uint64_t)args;
    req.baddr1 = 0; // FIXME

    rc = write_to_enqueue(dev, &req);
    if (rc) {
        if (rc != EBUSY)
            ndcError("Failed to enqueue command\n");
        return rc;
    }

    // FIXME Under the assumption that the kernel executed first is executed first.
    rc = read_from_resp_queue(dev, &req, &resp);
    if (rc) {
        ndcError("Failed to read response queue\n");
        return rc;
    }

    if (resp.status != NDC_SUCCESS) {
        ndcError("Failed to execute kernel\n");
        return NDC_ERROR_UNKNOWN;
    }

    return rc;
}

NDCresult ndcGetFunc(NDCmodule mod, const char *name, NDCfunction *func)
{
    ndcDebug("[%s:%d]\n", __func__, __LINE__);

    pthread_mutex_lock(&funclists_mutex);
    for (int i = 0; i < MAX_FUNC_COUNT; i++) {
        if (funclists[i].mod == mod) {
            *func = &funclists[i];
            pthread_mutex_unlock(&funclists_mutex);
            return NDC_SUCCESS;
        }
    }

    ndcError("Failed to find function\n");

    pthread_mutex_unlock(&funclists_mutex);
    return NDC_ERROR_ITEM_NOT_FOUND;
}

NDCresult ndcLaunchFunc(NDCfunction func, void *args)
{
    int rc;

    if (!func) { // args can be 0x0 (DPA 0x0 is valid)
        ndcError("Invalid argument\n");
        return NDC_ERROR_INVALID_VALUE;
    }

    ndcDebug("[%s:%d]\n", __func__, __LINE__);

    rc = __load_kernel(func->mod->ctx->dev, func);
    if (rc) {
        if (rc == EBUSY)
            return NDC_ERROR_DEVICE_BUSY;

        ndcError("Failed to load kernel\n");
        return NDC_ERROR_UNKNOWN;
    }

    rc = __activate_kernel(func->mod->ctx->dev, func);
    if (rc) {
        if (rc == EBUSY)
            return NDC_ERROR_DEVICE_BUSY;

        ndcError("Failed to activate kernel\n");
        return NDC_ERROR_UNKNOWN;
    }

    rc = __execute_kernel(func->mod->ctx->dev, func, args);
    if (rc) {
        if (rc == EBUSY)
            return NDC_ERROR_DEVICE_BUSY;

        ndcError("Failed to execute kernel\n");
        return NDC_ERROR_UNKNOWN;
    }

    return NDC_SUCCESS;
}
