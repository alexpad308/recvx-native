#pragma once

#include "versions/ps2/runtime/title_state_host.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Source-owned return/exit/reset entry points. The generated implementation
 * keeps PS2 flag order and routes pointer-bearing services through native
 * retirement owners. */
void bhReturnTitle(void);
void bhExitGame(void);
void bhInitSystem(void);

#ifdef __cplusplus
}
#endif
