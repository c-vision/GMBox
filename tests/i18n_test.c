#include "../src/i18n.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void)
{
    assert(!strcmp(gm_language(),"en"));assert(!strcmp(gm_tr("Risorse"),"Resources"));
    assert(!strcmp(gm_tr("Spegni la VM prima di modificarne l'hardware."),"Shut down the VM before changing its hardware."));
    assert(gm_language_set("it",0)==0);assert(!strcmp(gm_tr("Risorse"),"Risorse"));
    assert(gm_language_set("invalid",0)<0 && !strcmp(gm_language(),"it"));
    const char *custom="My VM — αβγ";assert(gm_tr(custom)==custom);
    assert(gm_language_set("en",0)==0);assert(!strcmp(gm_tr("Lingua"),"Language"));
    assert(!strcmp(gm_tr("Avvio fallito: %s"),"Could not start the VM: %s"));
    puts("PASS: English default, English/Italian switching, validation errors, custom names unchanged");return 0;
}
