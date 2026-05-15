#include "ndc_internal.h"
#include <unistd.h>
#include <pthread.h>

static NDCmod_st modlists[MAX_MOD_COUNT];
static pthread_mutex_t modlists_mutex = PTHREAD_MUTEX_INITIALIZER;

static int check_File_exists(const char *filename)
{
    if (!filename)
        return -1;

    if (access(filename, F_OK) == 0)
        return 0;

    ndcError("File '%s' does not exist: %s\n", filename, strerror(errno));
    return -1;
}

void clear_module_by_context(NDCcontext ctx)
{
    if (!ctx)
        return;

    pthread_mutex_lock(&modlists_mutex);

    for (int i = 0; i < MAX_MOD_COUNT; i++) {
        if (modlists[i].ctx == ctx) {
            modlists[i].ctx = NULL;
            clear_function_by_module(&modlists[i]);
        }
    }

    pthread_mutex_unlock(&modlists_mutex);
}

NDCresult ndcCreateModule(NDCcontext ctx, NDCmodule *module)
{
    ndcDebug("[%s:%d]\n", __func__, __LINE__);

    pthread_mutex_lock(&modlists_mutex);

    for (int i = 0; i < MAX_MOD_COUNT; i++) {
        if (modlists[i].ctx)
            continue;

        modlists[i].ctx = ctx;
        *module = &modlists[i];

        pthread_mutex_unlock(&modlists_mutex);
        return NDC_SUCCESS;
    }
    ndcError("No more space for modules\n");

    pthread_mutex_unlock(&modlists_mutex);
    return NDC_ERROR_OUT_OF_MEMORY;
}

NDCresult ndcLoadModule(NDCmodule module, const char *fname)
{
    int ret = 0;

    if (!module || !fname)
        return NDC_ERROR_INVALID_VALUE;

    ndcDebug("[%s:%d]\n", __func__, __LINE__);

    ret = check_File_exists(fname);
    if (ret < 0) {
        ndcError("File does not exist\n");
        return NDC_ERROR_INVALID_VALUE;
    }

    if (set_new_func(module, fname))
        return NDC_ERROR_UNKNOWN;

    return NDC_SUCCESS;
}