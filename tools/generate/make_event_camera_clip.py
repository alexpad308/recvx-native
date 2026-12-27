"""Generate unchanged pinned event clip selectors over native scalar state."""
from project_paths import WORKSPACE
from source_inputs import source_pin
import re
from make_pad_source import ROOT, UP, PIN, source, function


def main():
    assert source_pin() == PIN
    header = source('include/ps2/veronica/prog/event.h')
    kind = re.search(r'typedef struct VIEW_CLIP\s*\{.*?\}\s*VIEW_CLIP;', header, re.S)[0]
    text = source('src/ps2/veronica/prog/event.c')
    prefix = '''#include "event_camera_clip.h"
#include <math.h>
static struct { unsigned int ts_flg; char stg_no, rom_no; } system_view, *sys = &system_view;
static struct { unsigned int flg; int ncut; } cam;
static float GameNear, GameFar;
static RecvxEventCameraClip clip;
static int Ps2_ice_flag;
static void njClipZ(float near_z, float far_z) { clip.near_z=near_z; clip.far_z=far_z; }
static void _Make_ClipVolume(float x, float y) { clip.volume_x=x; clip.volume_y=y; }
#define bhChangeViewClip recvx_source_event_view_clip
#define bhChangeClipVolume recvx_source_event_clip_volume
#define bhChangeViewClipRM recvx_source_room_view_clip
#define bhChangeClipVolumeRM recvx_source_room_clip_volume
'''
    suffix = '''
int recvx_event_camera_clip(unsigned stage, unsigned room, unsigned room_case,
                            unsigned camera, uint32_t tasks, int ice,
                            RecvxEventCameraClip *output)
{
    if (!output || stage>=10 || room>127 || room_case>127 || camera>255) return 2;
    system_view.ts_flg=tasks; Ps2_ice_flag=ice;
    bhChangeViewClip((char)stage,(char)room,(char)room_case,(int)camera);
    bhChangeClipVolume((char)stage,(char)room,(char)room_case,(int)camera);
    clip.ice=Ps2_ice_flag; *output=clip;
    return 0;
}
int recvx_room_camera_clip(unsigned stage, unsigned room, unsigned cut,
                           uint32_t camera_flags, int ice,
                           RecvxEventCameraClip *output)
{
    if (!output || stage>=10 || room>127 || cut>255) return 2;
    system_view.stg_no=(char)stage; system_view.rom_no=(char)room;
    cam.ncut=(int)cut; cam.flg=camera_flags; Ps2_ice_flag=ice;
    bhChangeViewClipRM();
    bhChangeClipVolumeRM();
    clip.ice=Ps2_ice_flag; *output=clip;
    return 0;
}
RecvxEventCameraClip recvx_player_eye_clip(uint8_t weapon)
{
    const RecvxEventCameraClip eye = {
        (weapon == 10u || weapon == 19u) ? -1.1f : -1.0f, -20000.0f, 320.0f, 240.0f, 0
    };
    return eye;
}
int recvx_inventory_camera_clip(unsigned stage, unsigned room, unsigned room_case,
                                unsigned camera, uint32_t tasks, uint32_t game_flags,
                                uint32_t player_status, unsigned weapon,
                                float game_near, float game_far,
                                RecvxEventCameraClip *output)
{
    if (!output || stage>=10 || room>127 || room_case>127 || camera>255 || weapon>255)
        return 2;
    RecvxEventCameraClip prepared = {0};
    prepared.volume_x=320.0f; prepared.volume_y=240.0f;
    if (game_flags & 0x40u) {
        prepared=recvx_player_eye_clip((uint8_t)weapon);
    } else if (player_status & 0x1000000u) {
        system_view.ts_flg=tasks; Ps2_ice_flag=0;
        bhChangeViewClip((char)stage,(char)room,(char)room_case,(int)camera);
        prepared.near_z=clip.near_z; prepared.far_z=clip.far_z;
    } else {
        if (!isfinite(game_near) || !isfinite(game_far) ||
            game_near>=0.0f || game_far>=game_near) return 2;
        prepared.near_z=game_near; prepared.far_z=game_far;
    }
    *output=prepared;
    return 0;
}
'''
    out = WORKSPACE/'source/build/generated/event_camera_clip.c'
    out.parent.mkdir(parents=True, exist_ok=True)
    bodies = []
    for n in ['bhChangeViewClip','bhChangeClipVolume','bhChangeViewClipRM','bhChangeClipVolumeRM']:
        body = function(text, n)
        # The source uses unsuffixed decimal constants; generated C is built
        # with /WX, so preserve the value while making intentional float
        # conversions explicit in this host-only translation unit.
        body = re.sub(r'(?<![A-Za-z0-9_.])(\d+\.\d+)(?![A-Za-z0-9_.f])', r'\1f', body)
        bodies.append(body)
    out.write_text(prefix+kind+'\n_Static_assert(sizeof(VIEW_CLIP)==12,"PS2 clip table size");\n'+
                   '\n'.join(bodies)+
                   suffix, encoding='utf-8')


if __name__ == '__main__':
    main()
