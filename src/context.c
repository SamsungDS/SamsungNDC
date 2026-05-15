#include "ndc_internal.h"
#include <pthread.h>
#define NDC_CONF "/etc/ndc.conf"

static NDCctx_st ctxlists[MAX_CTX_COUNT];
static pthread_mutex_t ctxlists_mutex = PTHREAD_MUTEX_INITIALIZER;

static pthread_key_t ctx_key;
static pthread_once_t ctx_key_once = PTHREAD_ONCE_INIT;
static void init_ctx_key(void)
{
    pthread_key_create(&ctx_key, NULL);
}

static NDCctx_st *get_current_ctx(void)
{
    pthread_once(&ctx_key_once, init_ctx_key);
    return (NDCctx_st *)pthread_getspecific(ctx_key);
}

static void set_current_ctx(NDCctx_st *ctx)
{
    pthread_once(&ctx_key_once, init_ctx_key);
    pthread_setspecific(ctx_key, ctx);
}

int get_current_region(void)
{
    NDCcontext ctx = get_current_ctx();
    if (!ctx) {
        ndcError("No context is set.\n");
        return -1;
    }
    if (!ctx->dev) {
        ndcError("No device is set.\n");
        return -1;
    }
    return ctx->dev->region_id;
}

/**
 * @brief
 */
NDCresult ndcCreateContext(NDCcontext *pctx, unsigned int flags, NDCdevice dev)
{
    ndcDebug("[%s:%d]\n", __func__, __LINE__);

    NDCdev_internal *devobj = get_device((NDCdevice)dev);
    if (!devobj) {
        ndcError("Failed to get device info.\n");
        return NDC_ERROR_INVALID_VALUE;
    }

    FILE *fp = fopen(NDC_CONF, "r");
    if (!fp) {
        ndcError("Failed to open %s: %s\n", NDC_CONF, strerror(errno));
        if (errno == ENOENT) {
            ndcError("Can't find %s\n", NDC_CONF);
            return NDC_ERROR_ITEM_NOT_FOUND;
        } else {
            return NDC_ERROR_UNKNOWN;
        }
    }

    char line[128];
    char ndc_dev[64], region[64];
    int match_region = 0;

    while (fgets(line, sizeof(line), fp) != NULL) {
        if (sscanf(line, "%s %s", ndc_dev, region) == 2) {
            if (strcmp(ndc_dev, devobj->name) == 0) {
                ndcDebug("[%s:%d] %s:%s\n", __func__, __LINE__, devobj->name, region);
                match_region = 1;
                break;
            }
        }
    }

    fclose(fp);

    if (!match_region) {
        ndcError("Failed to match the device (%s) and region(s)\n", devobj->name);
        return NDC_ERROR_INVALID_VALUE;
    }

    devobj->region_id = atoi(region + 6);

    pthread_mutex_lock(&ctxlists_mutex);
    for (int i = 0; i < MAX_CTX_COUNT; i++) {
        if (ctxlists[i].dev)
            continue;

        ctxlists[i].dev = devobj;
        ctxlists[i].flags = flags;

        *pctx = &ctxlists[i];
        set_current_ctx(*pctx);

        pthread_mutex_unlock(&ctxlists_mutex);
        return NDC_SUCCESS;
    }
    ndcError("No more contexts available.\n");

    pthread_mutex_unlock(&ctxlists_mutex);
    return NDC_ERROR_OUT_OF_MEMORY;
}

NDCresult ndcSetContext(NDCcontext ctx)
{
    ndcDebug("[%s:%d]\n", __func__, __LINE__);

    pthread_mutex_lock(&ctxlists_mutex);
    for (int i = 0; i < MAX_CTX_COUNT; i++) {
        if (&ctxlists[i] == ctx) {
            set_current_ctx(ctx);
            pthread_mutex_unlock(&ctxlists_mutex);
            return NDC_SUCCESS;
        }
    }

    ndcError("Failed to set context.\n");

    pthread_mutex_unlock(&ctxlists_mutex);
    return NDC_ERROR_INVALID_VALUE;
}

/**
 * @brief
 */
NDCresult ndcDeleteContext(NDCcontext ctx)
{
    ndcDebug("[%s:%d]\n", __func__, __LINE__);

    pthread_mutex_lock(&ctxlists_mutex);
    for (int i = 0; i < MAX_CTX_COUNT; i++) {
        if (&ctxlists[i] == ctx) {
            ctxlists[i].dev = NULL;
            ctxlists[i].flags = 0;

            clear_module_by_context(ctx);

            if (ctx == get_current_ctx())
                set_current_ctx(NULL);

            pthread_mutex_unlock(&ctxlists_mutex);
            return NDC_SUCCESS;
        }
    }
    ndcError("Failed to delete context.\n");

    pthread_mutex_unlock(&ctxlists_mutex);
    return NDC_ERROR_ITEM_NOT_FOUND;
}
