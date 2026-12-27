#ifndef RECVX_TITLE_LOAD_H
#define RECVX_TITLE_LOAD_H
#include "versions/ps2/content/texture.h"
#include "versions/ps2/cri/file_wrappers.h"
#ifdef __cplusplus
extern "C"
{
#endif
    /* Isolated original file-loading path; not InitAdx, njUserInit or Title logic.
     * Disc must already pass the US executable identity gate. Owns/reset file-service
     * globals for this session; callback returns zero on window/user cancellation. */
    int recvx_load_title_original(RecvxDisc *disc, RecvxImage images[2], RecvxFilePump pump,
                                  void *context, unsigned *ticks);
#ifdef __cplusplus
}
#endif
#endif
