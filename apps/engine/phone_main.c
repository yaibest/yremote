#include "phone_main.h"
#include "app/ident.h"

#include "yremote/base/ident.h"

void yremote_phone_start(void) { yr_ident_set(&yremote_ident); }
