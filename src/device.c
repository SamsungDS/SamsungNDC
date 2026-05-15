#include "ndc_internal.h"
#include <string.h>

NDCdev_internal devlists[MAX_DEV_COUNT];
unsigned int devcnt;

/**
 * @brief Returns device object
 */
NDCdev_internal *get_device(NDCdevice dev)
{
    int idx = (int)dev;
    
    if (idx > MAX_DEV_COUNT - 1)
        return NULL;

    return &devlists[idx];
}

/**
 * @brief Returns the CPU utilization of NDC devices
 */
NDCresult ndcGetDeviceCpuUtil(float *util, NDCdevice dev)
{
    ndcDebug("[%s:%d]\n", __func__, __LINE__);

    NDCdev_internal* d = get_device(dev);

    int err = get_cpu_util(util, d);
    if (err) {
        if (err == EINVAL)
            return NDC_ERROR_INVALID_VALUE;
        else if (err == ENOMEM)
            return NDC_ERROR_OUT_OF_MEMORY;
        else
            return NDC_ERROR_UNKNOWN;
    }

    return NDC_SUCCESS;
}

/**
 * @brief Returns the number of NDC devices
 */
NDCresult ndcGetDeviceCount(int *count)
{
    ndcDebug("[%s:%d]\n", __func__, __LINE__);

    *count = devcnt;

    return NDC_SUCCESS;
}

/**
 * @brief Returns device object
 */
NDCresult ndcGetDevice(NDCdevice *dev, int dev_id)
{
    ndcDebug("[%s:%d]\n", __func__, __LINE__);

    NDCdev_internal *dev_internal = get_device((NDCdevice)dev_id);
    *dev = (NDCdevice)dev_internal->id;

    return NDC_SUCCESS;
}

/**
 * @brief Returns device name
 */
NDCresult ndcGetDeviceName(NDCdevice dev, char *name, int len)
{
    NDCdev_internal *dev_internal = NULL;
    
    ndcDebug("[%s:%d]\n", __func__, __LINE__);

    if (!name || len <= 0) {
        ndcError("Wrong Param\n");
        return NDC_ERROR_INVALID_VALUE;
    }

    dev_internal = get_device(dev);
    if (!dev_internal) {
        ndcError("No device found\n");
        return NDC_ERROR_INVALID_VALUE;
    }

    snprintf(name, MAX_NAME_LEN, "%s", dev_internal->name);

    return NDC_SUCCESS;
}
