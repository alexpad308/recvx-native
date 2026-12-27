#pragma once
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif
/* Installed pack is immutable for the process. Changes apply on next resource
 * creation, never to a borrowed model, registered texture or queued scene. */
int recvx_dc_available(void);
int recvx_dc_duel_available(void);
int recvx_dc_duel_enabled(void);
void recvx_dc_duel_select(int enabled);
const unsigned char *recvx_dc_duel_room(unsigned entry,const unsigned char *base,
    size_t base_size,size_t *size);
/* Only the installed alternate event callbacks call this. PC is post-consume. */
const unsigned char *recvx_dc_duel_adx(int voice,unsigned number,unsigned next_pc,size_t *size);
int recvx_dc_steve_enabled(void);
/* Immutable item 138 MDL followed by 256x256 RGBA (opaque alpha 128). */
const unsigned char *recvx_dc_steve_photo(const unsigned char *base,size_t size,size_t *model_size);
void recvx_dc_select(int steve,int wesker);
int recvx_dc_player(unsigned entry,unsigned char *copy,size_t size);
int recvx_dc_room(unsigned entry,unsigned char *copy,size_t size);
int recvx_dc_checkpoint_digest(const unsigned char *data,size_t size,char digest[65]);
enum RecvxDcImage {
    RECVX_DC_STATUS=1, RECVX_DC_STEVE_CARD, RECVX_DC_WESKER_CARD,
    RECVX_DC_STEVE_RESULT, RECVX_DC_WESKER_RESULT
};
const unsigned char *recvx_dc_image(enum RecvxDcImage image,unsigned *size);
#ifdef __cplusplus
}
#endif
