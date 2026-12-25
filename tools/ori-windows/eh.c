#include "boot.h"
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
#include "eh_probe.h"

// RuntimeGuidMapping.Parse handles an exception during Wwise startup. Keep the
// original catch (0x165214170) and the translated continuation at 0x16471a2d0.
#ifdef PC_WWISE
extern void __real_F_16471a1a0(CPU *);
void __wrap_F_16471a1a0(CPU *c) { catch_frame(c, __real_F_16471a1a0); }
#endif
