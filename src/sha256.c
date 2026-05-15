#include "ndc_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int calculate_sha256(const char *filename, unsigned char *hash,
                     unsigned int *hash_len)
{
    int ret = 0;

    FILE *file = fopen(filename, "rb");
    if (!file) {
        ndcError("Failed to open file: %s\n", filename);
        return -1;
    }

    EVP_MD_CTX *mdctx = EVP_MD_CTX_new();
    if (!mdctx) {
        ndcError("Failed to create EVP_MD_CTX\n");
        fclose(file);
        return -1;
    }

    if (EVP_DigestInit_ex(mdctx, EVP_sha256(), NULL) != 1) {
        ndcError("Failed to initialize digest\n");
        EVP_MD_CTX_free(mdctx);
        fclose(file);
        return -1;
    }

    unsigned char buffer[4096];
    size_t bytes_read;
    while ((bytes_read = fread(buffer, 1, sizeof(buffer), file)) > 0) {
        if (EVP_DigestUpdate(mdctx, buffer, bytes_read) != 1) {
            ndcError("Failed to update digest\n");
            EVP_MD_CTX_free(mdctx);
            fclose(file);
            return -1;
        }
    }

    if (ferror(file)) {
        ndcError("Error reading file: %s\n", file);
        fclose(file);
        return -1;
    }

    fclose(file);

    if (EVP_DigestFinal_ex(mdctx, hash, hash_len) != 1) {
        ndcError("Failed to finalize digest\n");
        EVP_MD_CTX_free(mdctx);
        return -1;
    }

    EVP_MD_CTX_free(mdctx);
    
    return 0;
}