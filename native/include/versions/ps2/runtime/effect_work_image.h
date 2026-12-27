#pragma once
#include <stddef.h>
/* Native value images of adopted eff work and actual retained queue views.
 * Never serialized, never a second live owner. CHECK is read-only; restore
 * requires the same live storage and no intervening source slot claim.
 * Cross-claim restore and overwritten source scratch remain REQUIRED.
 * Images never contain a jmp_buf, call context, GPU lease or external SYS. */
enum { RECVX_EFFECT_IMAGE_SAVE_WORK, RECVX_EFFECT_IMAGE_SAVE_QUEUES,
    RECVX_EFFECT_IMAGE_CHECK, RECVX_EFFECT_IMAGE_RESTORE_WORK,
    RECVX_EFFECT_IMAGE_RESTORE_QUEUES };
