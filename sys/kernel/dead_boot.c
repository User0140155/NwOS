#include "fb.h"
#include "../../include/LogoNwOS.h"
#include "recovery/recovery.h"

void dead_boot(void) {
    recovery_screen("The installed system was deleted or damaged.");
}