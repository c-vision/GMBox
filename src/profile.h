#ifndef GMBOX_PROFILE_H
#define GMBOX_PROFILE_H
#include "vmfc.h"
typedef struct gm_profile {
    vm_config vm;
    char usb_image[PATH_MAX];
    int usb_readonly, network, vars_readonly;
    unsigned refresh_ms;
} gm_profile;
int gm_profile_load(const char *folder, gm_profile *p, char *error, size_t n);
int gm_profile_validate(const gm_profile *p, char *error, size_t n);
int gm_profile_save(const gm_profile *p, char *error, size_t n);
int gm_profile_busy(const gm_profile *p);
int gm_profile_allowed(const char *folder);
#endif
