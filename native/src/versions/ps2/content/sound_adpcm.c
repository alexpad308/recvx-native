#include "versions/ps2/content/sound_adpcm.h"
#include <string.h>

static int floor_div(int value, int divisor)
{
    return value >= 0 ? value/divisor : -((-value+divisor-1)/divisor);
}

int recvx_adpcm_block(const uint8_t *bytes, size_t size,
    int16_t *recent, int16_t *previous, int16_t output[28], uint8_t *flags)
{
    static const int coefficients[5][2]={{0,0},{60,0},{115,-52},{98,-55},{122,-60}};
    if (!bytes || size<16 || !recent || !previous || !output || !flags || recent==previous)
        return RECVX_ADPCM_INVALID;
    const unsigned predictor=bytes[0]>>4, shift=bytes[0]&15;
    if (predictor>4 || shift>12 || bytes[1]>7) return RECVX_ADPCM_REQUIRED;
    int r=*recent,p=*previous;
    int16_t staged[28];
    for (unsigned i=0;i<28;++i) {
        const int nibble=(bytes[2+i/2]>>((i&1)*4))&15;
        const int residual=floor_div((nibble<8 ? nibble : nibble-16)*4096,1<<shift);
        int value=residual+floor_div(coefficients[predictor][0]*r+
                                      coefficients[predictor][1]*p+32,64);
        if (value>32767) value=32767;
        if (value< -32768) value=-32768;
        staged[i]=(int16_t)value;
        p=r;r=value;
    }
    memcpy(output,staged,sizeof(staged));
    *recent=(int16_t)r;*previous=(int16_t)p;*flags=bytes[1];
    return RECVX_ADPCM_OK;
}

int recvx_adpcm_stream_init(size_t size, RecvxAdpcmStream *output)
{
    if (!output || !size || size%16 || size>16u*1024u*1024u) return RECVX_ADPCM_INVALID;
    RecvxAdpcmStream staged={0};staged.size=(uint32_t)size;
    *output=staged;
    return RECVX_ADPCM_OK;
}

int recvx_adpcm_stream_next(const uint8_t *bytes, size_t size,
    RecvxAdpcmStream *stream, int16_t output[28])
{
    if (!bytes || !stream || !output || size!=stream->size || !size || size%16 ||
        size>16u*1024u*1024u || stream->next_block%16 || stream->next_block>=size ||
        stream->loop_block%16 || stream->loop_block>=size || stream->end_seen>1 ||
        stream->stopped>1 || (stream->stopped && !stream->end_seen)) return RECVX_ADPCM_INVALID;
    if (stream->stopped) return RECVX_ADPCM_STOPPED;
    RecvxAdpcmStream staged=*stream;
    uint8_t flags=0;int16_t samples[28];
    const int result=recvx_adpcm_block(bytes+staged.next_block,size-staged.next_block,
                                       &staged.recent,&staged.previous,samples,&flags);
    if (result) return result;
    if (flags&4) staged.loop_block=staged.next_block;
    if (flags&1) {
        staged.end_seen=1;
        staged.next_block=staged.loop_block;
        if (!(flags&2)) staged.stopped=1;
    } else {
        staged.next_block+=16;
        if (staged.next_block>=size) return RECVX_ADPCM_INVALID;
    }
    memcpy(output,samples,sizeof(samples));*stream=staged;
    return RECVX_ADPCM_OK;
}
