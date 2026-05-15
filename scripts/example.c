#include <stdio.h>
#include <unistd.h>
#include <time.h>
#include "ndc.h"

#define SIZE        100
#define SLEEP_US    100000    // 100 ms

typedef struct kernel_args {
    uint64_t a_arr_d;
    uint64_t b_arr_d;
    uint64_t c_arr_d;
} kernel_args;

static void fillRandom(unsigned int *arr, int size)
{
    srand(time(0));

    for (int i = 0; i < size; i++)
        arr[i] = (unsigned int)rand() % 100;
}

static void checkResult(unsigned int *a_arr_h, unsigned int *b_arr_h,
    unsigned int *c_arr_h)
{
    int fail = 0;
    printf("=====|=====================\n");
    printf("%4s | %4s | %4s | %4s\n", "Idx", "A", "B", "C");
    printf("=====|=====================\n");
    for (int i = 0; i < SIZE; i++) {
        if (a_arr_h[i] + b_arr_h[i] != c_arr_h[i]) {
            printf("%4d | %4d + %4d != %4d\n",
                i, a_arr_h[i], b_arr_h[i], c_arr_h[i]);
            fail = 1;
            break;
        }
        printf("%4d | %4d + %4d = %4d\n",
            i, a_arr_h[i], b_arr_h[i], c_arr_h[i]);
    }
    printf("=====|=====================\n");
    if (!fail)
        printf("     |Offloading succeeded\n");
    else
        printf("     |Offloading failed\n");
    printf("=====|=====================\n");

}

int main()
{
    int dev_cnt;
    NDCresult ret;
    NDCdevice dev;
    NDCcontext ctx;
    NDCmodule module;
    NDCfunction func;
    const char *fname = "/path/to/kernel";
    const char *func_name = "test";
    char devname[MAX_NAME_LEN];
    uint64_t total, free;
    kernel_args *args_h;
    uint64_t args_d;
    unsigned int *a_arr_h, *b_arr_h, *c_arr_h;

    ret = ndcInitPlatform();
    if (ret != NDC_SUCCESS) {
        fprintf(stderr, "Failed to initialize platform\n");
        return EXIT_FAILURE;
    }

    ret = ndcGetDeviceCount(&dev_cnt);
    if (ret != NDC_SUCCESS) {
        fprintf(stderr, "Failed to get device count\n");
        return EXIT_FAILURE;
    }
    printf("Device Count: %d\n", dev_cnt);

    for (int i = 0; i < dev_cnt; i++) {
        ret = ndcGetDevice(&dev, i);
        if (ret != NDC_SUCCESS) {
            fprintf(stderr, "Failed to get device: %d\n", i);
            continue;
        }

        ret = ndcGetDeviceName(dev, devname, MAX_NAME_LEN);
        if (ret != NDC_SUCCESS) {
            fprintf(stderr, "Failed to get device name\n");
            continue;
        }

        printf("Device Name: %s\n", devname);

        ret = ndcCreateContext(&ctx, 0, dev);
        if (ret != NDC_SUCCESS) {
            fprintf(stderr, "Failed to create context\n");
            continue;
        }

        ret = ndcCreateModule(ctx, &module);
        if (ret != NDC_SUCCESS) {
            fprintf(stderr, "Failed to create module\n");
            goto delete_context;
        }

        ret = ndcLoadModule(module, fname);
        if (ret != NDC_SUCCESS) {
            fprintf(stderr, "Failed to load module: %s\n", fname);
            goto delete_context;
        }

        ret = ndcGetFunc(module, func_name, &func);
        if (ret != NDC_SUCCESS) {
            fprintf(stderr, "Failed to get function: %s\n", fname);
            goto delete_context;
        }

        ret = ndcMemGetInfo(&total, &free);
        if (ret != NDC_SUCCESS) {
            fprintf(stderr, "Failed to get memory info\n");
            goto delete_context;
        }

        printf("Memory: total=%lu, free=%lu\n", total, free);

        ret = ndcMemAlloc((void**) &args_h, sizeof(kernel_args));
        if (ret != NDC_SUCCESS) {
            fprintf(stderr, "ndcMemAlloc(args_h) failed: %d\n", ret);
            goto delete_context;
        }

        ret = ndcMemAlloc((void**) &a_arr_h, sizeof(unsigned int) * SIZE);
        if (ret != NDC_SUCCESS) {
            fprintf(stderr, "ndcMemAlloc(a_arr_h) failed: %d\n", ret);
            goto free_args;
        }

        ret = ndcMemAlloc((void**) &b_arr_h, sizeof(unsigned int) * SIZE);
        if (ret != NDC_SUCCESS) {
            fprintf(stderr, "ndcMemAlloc(b_arr_h) failed: %d\n", ret);
            goto free_a;
        }

        ret = ndcMemAlloc((void**) &c_arr_h, sizeof(unsigned int) * SIZE);
        if (ret != NDC_SUCCESS) {
            fprintf(stderr, "ndcMemAlloc(c_arr_h) failed: %d\n", ret);
            goto free_b;
        }

        printf("Fill random value to array A ...\n");
        fillRandom(a_arr_h, SIZE);

        printf("Fill random value to array B ...\n");
        fillRandom(b_arr_h, SIZE);

        /* Get Deivce Pointers */
        if (NDC_SUCCESS != ndcMemGetDevicePointer((void**)&args_h->a_arr_d, a_arr_h) ||
            NDC_SUCCESS != ndcMemGetDevicePointer((void**)&args_h->b_arr_d, b_arr_h) ||
            NDC_SUCCESS != ndcMemGetDevicePointer((void**)&args_h->c_arr_d, c_arr_h) ||
            NDC_SUCCESS != ndcMemGetDevicePointer((void**)&args_d, args_h)) {
            fprintf(stderr, "Failed to get device pointer\n");
            goto free_c;
        }

        /* Flush CPU cache */
        ndcMemFlushCpuCache(args_h, sizeof(kernel_args));
        ndcMemFlushCpuCache(a_arr_h, sizeof(unsigned int) * SIZE);
        ndcMemFlushCpuCache(b_arr_h, sizeof(unsigned int) * SIZE);
        ndcMemFlushCpuCache(c_arr_h, sizeof(unsigned int) * SIZE);

        /* Launch Function */
        ret = ndcLaunchFunc(func, (void *)args_d);
        if (ret != NDC_SUCCESS) {
            fprintf(stderr, "Failed to launch function: %s\n", fname);
            goto free_c;
        }

        /* Check Result */
        checkResult(a_arr_h, b_arr_h, c_arr_h);

free_c:
        ret = ndcMemFree(c_arr_h);
        if (ret != NDC_SUCCESS) {
            fprintf(stderr, "ndcMemAlloc(c_arr_h) failed: %d\n", ret);
            /* Ignore and continue */
        }
free_b:
        ret = ndcMemFree(b_arr_h);
        if (ret != NDC_SUCCESS) {
            fprintf(stderr, "ndcMemAlloc(b_arr_h) failed: %d\n", ret);
            /* Ignore and continue */
        }
free_a:
        ret = ndcMemFree(a_arr_h);
        if (ret != NDC_SUCCESS) {
            fprintf(stderr, "ndcMemAlloc(a_arr_h) failed\n");
            /* Ignore and continue */
        }
free_args:
        ret = ndcMemFree(args_h);
        if (ret != NDC_SUCCESS) {
            fprintf(stderr, "ndcMemAlloc(args_h) failed\n");
            /* Ignore and continue */
        }
delete_context:
        ret = ndcDeleteContext(ctx);
        if (ret != NDC_SUCCESS) {
            fprintf(stderr, "Failed to delete context\n");
            /* Ignore and continue */
        }
    }

    return EXIT_SUCCESS;
}
