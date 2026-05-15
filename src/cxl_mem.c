#include "ndc_internal.h"
#include <unistd.h>
#include <dirent.h>
#include <regex.h>
#include <stdbool.h>
#include <pthread.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <stdint.h>
#include <bits/mman-linux.h>
#include "cxl_mem.h"

typedef struct slot_info_st {
    unsigned int idx;
    bool occupied, activated;
    size_t size;
    uint64_t identifier;
} slot_info;

static int map_queue(void* addr, NDCstate* cndc) {
    // addr init
    NDC_Cap* ndc_cap = (NDC_Cap*)(addr);
    cndc->cap = ndc_cap;

    if (ndc_cap->stored_kernel_offset == 0x0 ||
        ndc_cap->req_q_offset == 0x0 ||
        ndc_cap->resp_q_offset == 0x0) {
        fprintf(stderr, "Bad offset for capabilities: 0x%lx, 0x%lx, 0x%lx\n",
                ndc_cap->stored_kernel_offset, ndc_cap->req_q_offset, ndc_cap->resp_q_offset);
        return -1;
    }

    // cpu util init
    cndc->cpu_total_util = (uint16_t*)(addr + NDC_CPU_UTIL_REGISTER_OFFSET);

    // queue head tail init
    Queue_Info* ndc_q_info = (Queue_Info*)(addr + NDC_REQUEST_QUEUE_HEAD);
    cndc->q_head_tail = ndc_q_info;

    // stored kernel list init
    Kernel_Slot* ndc_stored_kernel = (Kernel_Slot*)(addr + (ndc_cap->stored_kernel_offset));
    for (int i = 0; i < NDC_MAX_KERNEL_SLOT_COUNT; ++i) {
        cndc->stored_kernel_list[i] = ndc_stored_kernel;
        ndc_stored_kernel++;
    }

    Req_Queue* ndc_req_queue = (Req_Queue*)(addr + (ndc_cap->req_q_offset));
    for (int i = 0; i < NDC_REQ_QUEUE_SIZE; ++i) {
        cndc->req_queue[i] = ndc_req_queue;
        ndc_req_queue++;
    }

    Resp_Queue* ndc_resp_queue = (Resp_Queue*)(addr + (ndc_cap->resp_q_offset));
    for (int i = 0; i < NDC_RESP_QUEUE_SIZE; ++i) {
        cndc->resp_queue[i] = ndc_resp_queue;
        ndc_resp_queue++;
    }

    return 0;
}

/*
 *  open cxl queue region
 */
static volatile int open_mmap_space(int *fd, NDCstate* cndc, unsigned int major, unsigned int minor) {
    char dev_path[200];
    snprintf(dev_path, 200, "%s%d.%d", CXL_MEM_PATH, major, minor);
    *fd = open(dev_path, O_RDWR | O_SYNC);
    if (*fd == -1) {
        ndcError("Failed to open %s: %s\n", dev_path, strerror(errno));
        return errno;
    }

    volatile void *mapped_addr = mmap(NULL, CXL_MEM_QUEUE_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, *fd, CXL_MEM_ADDR);
    if (mapped_addr == MAP_FAILED) {
        int err = errno;
        ndcError("Failed to mmap CXL memory region: %s\n", strerror(err));
        close(*fd);
        return err;
    }

    ndcMemFlushCpuCache((void *)mapped_addr, CXL_MEM_QUEUE_SIZE);

    if (0 > map_queue((void *)mapped_addr, cndc)) {
        ndcError("Failed to map interface info\n");
        close(*fd);
        return EINVAL;
    }

    return 0;
}

/*
 *  close cxl queue region
 */
static int free_mmap_space(int *fd, volatile void *mapped_addr) {
    if (munmap((void*)mapped_addr, CXL_MEM_QUEUE_SIZE) == -1) {
        ndcError("Failed to unmap CXL memory region.\n", strerror(-1));
    }
    close(*fd);
    return 0;
}

/*
 *  print Kernel slot status
 */
static int retrieve_kernel_info(volatile Kernel_Slot* kernel_slot) {
    // TODO: occupied, activated -> should they be represented as T/F?
    ndcDebug("Slot %d: occupied: %c, activated %c, size: %d, identifier: 0x%lx\n",
                kernel_slot->slot_idx, kernel_slot->occupied, kernel_slot->activated,
                kernel_slot->program_size, kernel_slot->program_identifier);
    return 0;
}

/*
 *  find empty kernel slot
 */
int get_empty_slot(NDCdev_internal *dev, int *slot_idx) {
    int fd;
    NDCstate state;

    if (!dev || !slot_idx)
        return EINVAL;

    int rt = open_mmap_space(&fd, &state, dev->major, dev->minor);
    if (rt)
        return rt;

    for (int i = 0; i < NDC_MAX_KERNEL_SLOT_COUNT; i++) {
        retrieve_kernel_info(state.stored_kernel_list[i]);
        if (state.stored_kernel_list[i]->occupied == 0) {
            *slot_idx = i;
            free_mmap_space(&fd, (void*)state.cap);
            return 0;
        }
    }

    free_mmap_space(&fd, (void*)state.cap);
    return ENOSPC;
}

int get_cpu_util(float* util, NDCdev_internal* dev) {
    int fd;
    NDCstate state;

    if (!util || !dev)
        return EINVAL;

    int rt = open_mmap_space(&fd, &state, dev->major, dev->minor);
    if (rt)
        return rt;

    uint16_t raw_util = *(state.cpu_total_util);
    (*util) = (float) (((uint32_t) raw_util) / 100.0);
    ndcMemFlushCpuCache((void*)util, sizeof(float));
    free_mmap_space(&fd, (void*)state.cap);
    return 0;
}

int get_kernel_slot_cnt(void) {
    return NDC_MAX_KERNEL_SLOT_COUNT;
}

int check_kernel_activated(NDCdev_internal *dev, NDCfunc_st *func) {
    int fd;
    NDCstate state;
    if (!dev || !func) {
        ndcError("Invalid argument\n");
        return false;
    }

    if (open_mmap_space(&fd, &state, dev->major, dev->minor))
        return false;

    retrieve_kernel_info(state.stored_kernel_list[func->slot_idx]);
    if ((state.stored_kernel_list[func->slot_idx]->occupied == 1) && (state.stored_kernel_list[func->slot_idx]->activated == 1)) {
        free_mmap_space(&fd, (void*)state.cap);
        return true;
    }
    free_mmap_space(&fd, (void*)state.cap);
    return false;
}

/*
 *  Check if the same kernel exists in the kernel slot
 */
int find_kernel_from_slot(NDCdev_internal *dev, NDCfunc_st *func) {
    int fd;
    NDCstate state;

    if (!dev || !func)
        return EINVAL;

    int rt = open_mmap_space(&fd, &state, dev->major, dev->minor);
    if (rt) {
        ndcError("Failed to open mmap space\n");
        return rt;
    }

    for (int i = 0; i < NDC_MAX_KERNEL_SLOT_COUNT; i++) {
        retrieve_kernel_info(state.stored_kernel_list[i]);
        if ((state.stored_kernel_list[i]->occupied == 1) && (func->identifier == state.stored_kernel_list[i]->program_identifier)) {
            func->slot_idx = i;
            free_mmap_space(&fd, (void*)state.cap);
            return 0;
        }
    }
    free_mmap_space(&fd, (void*)state.cap);
    return 0;
}

int get_ndc_devices_info(void) {
    DIR* dir;
    struct dirent *entry;
    int cnt = 0;

    dir = opendir("/dev/");
    if (!dir) {
        ndcError("Failed to open /dev/\n", strerror(errno));
        return -1;
    }

    while ((entry = readdir(dir)) != NULL) {
        if (strstr(entry->d_name, "dax") != NULL) {
            const char *dev_name = entry->d_name;
            if (strncmp(dev_name, "dax", 3) == 0) {
                dev_name += 3;
                errno = 0;
                char *endptr;
                long x = strtol(dev_name, &endptr, 10);
                if (endptr == dev_name || errno == ERANGE) {
                    ndcError("Failed to get Major.\n");
                    continue;
                }
                if (*endptr != '.') {
                    ndcError("Failed to get DAX.\n");
                    continue;
                }
                endptr++;
                errno = 0;
                long y = strtol(endptr, &endptr, 10);
                if (endptr == dev_name || errno == ERANGE) {
                    ndcError("Failed to get Minor.\n");
                    continue;
                }
                devlists[cnt].id = cnt;
                devlists[cnt].major = x;
                devlists[cnt].minor = y;
                devlists[cnt].region_id = -1;
                char dev_path[200];
                snprintf(dev_path, 200, "ndc_mem%ld.%ld", x, y);
                strcpy(devlists[cnt].name, dev_path);
                cnt++;
            }
        }
    }
    closedir(dir);

    return cnt;
}

static pthread_mutex_t enqueue_mutex = PTHREAD_MUTEX_INITIALIZER;
int write_to_enqueue(NDCdev_internal *dev, NDCreq_st *req) {
    int rc = 0;
    ndcDebug("[%s:%d] (0x%x)\n", __func__, __LINE__, req->identifier);

    if (!dev || !req) {
        ndcError("Bad parameters: %s\n", __func__);
        return NDC_ERROR_INVALID_VALUE;
    }

    int fd;
    NDCstate state;
    int rt = open_mmap_space(&fd, &state, dev->major, dev->minor);
    if (rt) {
        ndcError("Failed to open mmap space\n");
        return EINVAL;
    }

    ndcDebug("I need enqueue lock (0x%x)\n", req->identifier);
    pthread_mutex_lock(&enqueue_mutex);
    ndcDebug("I got enqueue lock (0x%x)\n", req->identifier);
    ndcDebug("HEAD, TAIL: %d, %d\n", state.q_head_tail->req_q_head, state.q_head_tail->req_q_tail);
    while (true) {
        if (state.q_head_tail->req_q_head != ((state.q_head_tail->req_q_tail+1) % 8)) {
            printf("Not Full! head: %d, tail: %d\n", state.q_head_tail->req_q_head, state.q_head_tail->req_q_tail);
            break;
        }
    }
    ndcDebug(("Write to Tail\n"));

    volatile Req_Queue* req_queue = state.req_queue[state.q_head_tail->req_q_tail];
    req_queue->identifier = req->identifier;
    req_queue->opcode = req->opcode;
    req_queue->field1 = req->field0;
    req_queue->field2 = req->field1;
    req_queue->field3 = req->field2;
    req_queue->baddr1 = req->baddr0;
    req_queue->baddr2 = req->baddr1;
    ndcMemFlushCpuCache((void*)req_queue, sizeof(Req_Queue));

    state.q_head_tail->req_q_tail = (state.q_head_tail->req_q_tail + 1) % NDC_REQ_QUEUE_SIZE;
    ndcMemFlushCpuCache((void*)state.q_head_tail, sizeof(Queue_Info));
    pthread_mutex_unlock(&enqueue_mutex);
    ndcDebug("Successfully wrote to file. 0x%lx\n", req->identifier);
    free_mmap_space(&fd, (void*)state.cap);
    return rc;
}

static pthread_mutex_t head_tail_mutex = PTHREAD_MUTEX_INITIALIZER;
int read_from_resp_queue(NDCdev_internal *dev, const NDCreq_st *req,
                         NDCresp_st *resp) {
    int rc = 0;
    ndcDebug("[%s:%d]\n", __func__, __LINE__);

    if (!dev || !resp) {
        ndcError("Bad parameters: %s\n", __func__);
        return NDC_ERROR_INVALID_VALUE;
    }
    int fd;
    NDCstate state;
    int rt = open_mmap_space(&fd, &state, dev->major, dev->minor);
    if(rt) {
        ndcError("Failed to open mmap space\n");
        return rt;
    }

    do {
        pthread_mutex_lock(&head_tail_mutex);
        ndcMemFlushCpuCache((void *)state.q_head_tail, sizeof(Queue_Info));
        if (state.q_head_tail->resp_q_head == state.q_head_tail->resp_q_tail) {
            ndcDebug("\rNo response available (0x%x)", req->identifier);
            pthread_mutex_unlock(&head_tail_mutex);
            usleep(10 * 1000);
            continue;
        }

        volatile Resp_Queue* resp_q = state.resp_queue[state.q_head_tail->resp_q_tail];
        ndcMemFlushCpuCache((void *)resp_q, sizeof(Resp_Queue));

        resp->identifier = resp_q->identifier;
        resp->status = resp_q->status;

        ndcDebug("[%s:%d] identifier: 0x%04x, status: 0x%x (0x%x)\n", __func__, __LINE__,
                resp->identifier, resp->status, req->identifier);

        state.q_head_tail->resp_q_head = (state.q_head_tail->resp_q_head + 1) % NDC_RESP_QUEUE_SIZE;
        ndcMemFlushCpuCache((void *)state.q_head_tail, sizeof(Queue_Info));

        pthread_mutex_unlock(&head_tail_mutex);
        free_mmap_space(&fd, (void*)state.cap);
        break;
    } while (true);
    pthread_mutex_unlock(&head_tail_mutex);
    return rc;
}