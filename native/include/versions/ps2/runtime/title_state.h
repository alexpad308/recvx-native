#pragma once
#include "versions/ps2/ninja/adv_fade.h"
#include "versions/ps2/content/texture.h"
#ifdef __cplusplus
extern "C"
{
#endif
    typedef int (*RecvxTitleUpload)(void *context, unsigned slot, const RecvxImage *image);
    typedef void (*RecvxTitleRelease)(void *context, unsigned slot);
    /* Isolated original Title/caller session, owns arena/AFS/input/ADV state. Does not
     * execute njUserInit, warning, IPL or movie. Exactly one session at a time.
     * Unsupported reached services terminate with exit78, never report success. */
    int recvx_title_state_open(RecvxDisc *disc, RecvxTitleUpload upload, RecvxTitleRelease release,
                               void *context);
    /* Consume once per Title tick, independent of Present. */
    /* A black transition has two halves. Title runs at 30 Hz and rounds
     * the half to its nearest full tick. Host pages use wall time. */
    enum { RECVX_MERC_FADE_HALF_MS = 375 };
    static inline float recvx_merc_title_fade_speed(void)
    {
        return 1.0f / (float)((RECVX_MERC_FADE_HALF_MS * 30 + 500) / 1000);
    }
    void recvx_title_request_quit(void);
    int recvx_title_quit_requested(void);
    void recvx_title_style_default(int modern);
    int recvx_title_style_active(void);
    int recvx_title_style_modern(void);
    int recvx_title_style_input(unsigned press);
    int recvx_title_style_confirm(void);
    void recvx_title_menu_reset(void);
    void recvx_title_pointer(int row,int click);
    unsigned recvx_title_pointer_press(int level,int load_available);
    /* State dispatch then input/file services, matching task-before-poll ordering.
     * Caller supplies one raw packet (or disconnected) per explicit logic tick.
     * No hardware IRQ, VBlank or full sound callback timing claim. */
    int recvx_title_state_tick(RecvxTitleFrame *frame, const uint8_t packet[32], int connected,
                               int *return_code);
    void recvx_title_state_close(void);
    void recvx_title_state_disc_present(int present);
    size_t recvx_title_state_heap_used(void);
    /* Read-only align4(memp)/endp mapping. 0=room, 1=source capacity
     * refusal (including equal end), -1=missing/foreign arena owner. */
    int recvx_title_effect_scratch(size_t charge,unsigned char **scratch);
    int recvx_title_state_prepare_rewind(const unsigned char *saved,
                                         unsigned char **prepared);
    unsigned recvx_title_state_read_ticks(void);
    void recvx_title_state_service_files(void);
    int recvx_title_state_file_status(void);
    /* Optional host notification before terminating at a missing service.
     * Diagnostic probes leave this unset and retain the same exit code. */
    typedef void (*RecvxRequiredNotice)(void *context, const char *operation);
    void recvx_title_set_required_notice(RecvxRequiredNotice notice, void *context);
    /* Explicit required-service failure, also used by generated read guard. */
    __declspec(noreturn) void recvx_title_required(const char *operation);
#ifdef __cplusplus
}
#endif
