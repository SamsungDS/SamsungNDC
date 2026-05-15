#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <openssl/evp.h>
#include "ndc.h"

#define IOCTL_SET_REGION_INFO _IOW('N', 1, struct ndc_region_info)
#define IOCTL_GET_MEM_INFO    _IOR('N', 2, struct ndc_mem_info)
#define IOCTL_SELECT_REGION   _IOW('N', 4, int)
#define IOCTL_GET_DEVICE_PTR  _IOWR('N', 5, struct ndc_user_query)
#define MAX_REGION_COUNT 32

#define MAX_DEV_COUNT   1024
#define MAX_CTX_COUNT   1024
#define MAX_MOD_COUNT   1024
#define MAX_FUNC_COUNT  1024

#define DEVICE_FILE "/dev/pnm"

struct ndc_region_info {
    uint64_t resource;
    uint64_t size;
    int region_id;
};

struct ndc_mem_info {
    uint64_t total;
    uint64_t free;
};

struct ndc_user_query {
    uint64_t user_vaddr;
    uint64_t device_offset;
};

typedef struct NDCreq_st {
    uint16_t identifier;
    unsigned int opcode;
    uint64_t field0, field1, field2;
    uint64_t baddr0, baddr1;
} NDCreq_st;

typedef struct NDCresp_st {
    uint16_t identifier;
    uint16_t status;
} NDCresp_st;

typedef struct NDCdev_internal_st {
    unsigned int id;
    unsigned int major, minor;
    char name[MAX_NAME_LEN];
    unsigned int region_id;
} NDCdev_internal;

extern NDCdev_internal devlists[MAX_DEV_COUNT];
extern unsigned int devcnt;

typedef struct NDCctx_st {
    unsigned int flags;
    NDCdev_internal *dev;
} NDCctx_st;

typedef struct NDCmod_st {
    NDCctx_st *ctx;
} NDCmod_st;

typedef struct NDCfunc_st {
    NDCmod_st *mod;
    uint64_t identifier;
    char name[MAX_NAME_LEN];
    int size;
    int slot_idx;
} NDCfunc_st;

extern void init_cmd_id_base(void);

extern NDCdev_internal *get_device(NDCdevice dev);
extern NDCresult push_device(int major, int minor, const char *name);
extern int get_ndc_devices_info(void);
extern int write_to_enqueue(NDCdev_internal *dev, NDCreq_st *req);
extern int read_from_resp_queue(NDCdev_internal *dev, const NDCreq_st *req,
                                NDCresp_st *resp);
extern int get_kernel_slot_cnt(void);
extern int get_empty_slot(NDCdev_internal *dev, int *slot_idx);
extern int check_kernel_activated(NDCdev_internal *dev, NDCfunc_st *func);
extern int find_kernel_from_slot(NDCdev_internal *dev, NDCfunc_st *func);
extern int set_new_func(NDCmod_st *mod, const char *fname);
extern int calculate_sha256(const char *filename, unsigned char *hash,
                            unsigned int *hash_len);
extern int get_current_region(void);
extern void clear_module_by_context(NDCcontext ctx);
extern void clear_function_by_module(NDCmodule mod);
extern int get_cpu_util(float* util, NDCdev_internal *dev);