/*
 * Copyright (C) 2025 Samsung Electronics Co. LTD
 *
 * This software is a property of Samsung Electronics. No part of this
 * software, either material or conceptual may be copied or distributed,
 * transmitted, transcribed, stored in a retrieval system or translated
 * into any human or computer language in any form by any means, electronic,
 * mechanical, manual or otherwise, or disclosed to third parties without
 * the express written permission of Samsung Electronics.
 * (Use of the Software is restricted to non-commercial, personal or academic,
 * research purpose only)
 */

#ifndef _NDC_H_
#define _NDC_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdlib.h>
#include <stdint.h>
#include "log.h"

#define MAX_NAME_LEN 1024
#define MAX_BUF_LEN 1024

typedef enum NDCresult_enum {
	NDC_SUCCESS                 = 0,
	NDC_ERROR_INVALID_VALUE     = 1,
	NDC_ERROR_OUT_OF_MEMORY     = 2,
	NDC_ERROR_NOT_INITIALIZED   = 3,
	NDC_ERROR_DEINITIALIZED     = 4,
	NDC_ERROR_ITEM_NOT_FOUND    = 5,
	NDC_ERROR_ALREADY_ACTIVATED = 6,
	NDC_ERROR_ACTIVATION_FAILED = 7,
	NDC_ERROR_DEVICE_BUSY       = 8,
	NDC_ERROR_UNKNOWN           = 999,
} NDCresult;

typedef enum NDCdevice_attr_enum {
	NDC_DEVICE_ATTRIBUTE_PCIID,
	NDC_DEVICE_ATTRIBUTE_MAX,
} NDCdevice_attr;

typedef unsigned int NDCdevice;
typedef struct NDCctx_st *NDCcontext;
typedef struct NDCmod_st *NDCmodule;
typedef struct NDCfunc_st *NDCfunction;

/**
 * @defgroup Platform
 */
NDCresult ndcInitPlatform(void);

/**
 * @defgroup Device
 */
NDCresult ndcGetDeviceCpuUtil(float *util, NDCdevice dev);

NDCresult ndcGetDeviceCount(int *count);

NDCresult ndcGetDevice(NDCdevice *dev, int dev_id);

NDCresult ndcGetDeviceName(NDCdevice dev, char *name, int len);

/**
 * @defgroup Context
 */
NDCresult ndcCreateContext(NDCcontext *pctx, unsigned int flags, NDCdevice dev);

NDCresult ndcSetContext(NDCcontext ctx);

NDCresult ndcDeleteContext(NDCcontext ctx);

/**
 * @defgroup Module
 */
NDCresult ndcCreateModule(NDCcontext ctx, NDCmodule *module);

NDCresult ndcLoadModule(NDCmodule module, const char *fname);

/**
 * @defgroup Function
 */
NDCresult ndcGetFunc(NDCmodule mod, const char *fname, NDCfunction *func);

NDCresult ndcLaunchFunc(NDCfunction func, void *args);

/**
 * @defgroup Memory
 */
NDCresult ndcMemGetInfo(uint64_t *total, uint64_t *free);

NDCresult ndcMemAlloc(void **hptr, size_t size);

NDCresult ndcMemFree(void *hptr);

NDCresult ndcMemGetDevicePointer(void **dptr, void *hptr);

void ndcMemFlushCpuCache(const void *hptr, size_t size);

#ifdef __cplusplus
}
#endif

#endif
