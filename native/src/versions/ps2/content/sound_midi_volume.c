#include "versions/ps2/content/sound_midi_volume.h"
#include <string.h>

void recvx_sound_midi_volume_init(RecvxSoundMidiVolume *state)
{
    if(!state) return;
    memset(state,0,sizeof(*state));
    memset(state->sequence,127,sizeof(state->sequence));
    memset(state->trim,128,sizeof(state->trim));
    state->master=128;state->bound=1;
}
int recvx_sound_midi_volume_sequence_reset(RecvxSoundMidiVolume *state)
{
    if(!state) return RECVX_SOUND_SEQUENCE_INVALID;
    if(state->bound!=1) return RECVX_SOUND_SEQUENCE_REQUIRED;
    memset(state->sequence,127,sizeof(state->sequence));
    return RECVX_SOUND_SEQUENCE_OK;
}
int recvx_sound_midi_volume_value(const RecvxSoundMidiVolume *state,unsigned channel,uint8_t *output)
{
    if(!state || !output || channel>=16) return RECVX_SOUND_SEQUENCE_INVALID;
    if(state->bound!=1) return RECVX_SOUND_SEQUENCE_REQUIRED;
    if(state->sequence[channel]>127) return RECVX_SOUND_SEQUENCE_INVALID;
    /* MODMIDI f30: unsigned byte product >>14, then saturate127. */
    const unsigned value=(unsigned)state->sequence[channel]*state->trim[channel]*state->master/16384u;
    *output=(uint8_t)(value>127 ? 127 : value);
    return RECVX_SOUND_SEQUENCE_OK;
}
static int normalize(int result)
{
    return result==RECVX_SOUND_SEQUENCE_INVALID ? result : RECVX_SOUND_SEQUENCE_REQUIRED;
}
int recvx_sound_midi_volume_set(RecvxSoundMidiVolume *state,unsigned selector,unsigned value,
    unsigned active,RecvxSoundMidiVolumeAccept accept,void *context)
{
    if(!state || (selector>=16 && selector!=255) || value>255 || active>1)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if(state->bound!=1) return RECVX_SOUND_SEQUENCE_REQUIRED;
    RecvxSoundMidiVolume next=*state;
    if(selector==255) next.master=(uint8_t)value;
    else next.trim[selector]=(uint8_t)value;
    if(active) {
        if(!accept) return RECVX_SOUND_SEQUENCE_REQUIRED;
        RecvxSoundMidiVolumeBatch batch={0};
        batch.count=(uint8_t)(selector==255 ? 16 : 1);
        for(unsigned i=0;i<batch.count;++i) {
            batch.channel[i]=(uint8_t)(selector==255 ? i : selector);
            const int result=recvx_sound_midi_volume_value(&next,batch.channel[i],batch.value+i);
            if(result) return result;
        }
        const int result=accept(context,&batch);
        if(result) return normalize(result);
    }
    *state=next;return RECVX_SOUND_SEQUENCE_OK;
}
int recvx_sound_midi_volume_dispatch(RecvxSoundMidiVolume *state,
    const RecvxSoundSequenceEvent *event,RecvxSoundSequenceDispatch dispatch,void *context)
{
    if(!state || !event) return RECVX_SOUND_SEQUENCE_INVALID;
    if(state->bound!=1 || !dispatch) return RECVX_SOUND_SEQUENCE_REQUIRED;
    RecvxSoundMidiVolume next=*state;
    RecvxSoundSequenceEvent sent=*event;
    if((event->status&0xf0u)==0xb0 && event->data1==7) {
        if(event->data_count!=2 || event->data2>127) return RECVX_SOUND_SEQUENCE_INVALID;
        const unsigned channel=event->status&15u;
        next.sequence[channel]=event->data2;
        const int result=recvx_sound_midi_volume_value(&next,channel,&sent.data2);
        if(result) return result;
    }
    const int result=dispatch(context,&sent);
    if(result) return normalize(result);
    *state=next;return RECVX_SOUND_SEQUENCE_OK;
}
