#ifndef GMBOX_RUNTIME_H
#define GMBOX_RUNTIME_H
#include <limits.h>
#include <stddef.h>
typedef struct gm_runtime {
    char executable[PATH_MAX],native[PATH_MAX],assets[PATH_MAX],firmware[PATH_MAX],dtb[PATH_MAX];
} gm_runtime;
int gm_runtime_resolve(const char *self,gm_runtime *out,char *error,size_t n);
#endif
