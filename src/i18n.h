#ifndef GMBOX_I18N_H
#define GMBOX_I18N_H
const char *gm_tr(const char *source);
const char *gm_language(void);
void gm_language_load(void);
int gm_language_set(const char *language,int persist);
#endif
