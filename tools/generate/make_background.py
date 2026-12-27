"""Reuse pinned background color bodies and tables without changing upstream."""
from project_paths import WORKSPACE
from source_inputs import source_pin
import hashlib
import json
import re
from make_pad_source import ROOT, UP, PIN, source, function


def main():
    revision = source_pin()
    if revision != PIN:
        raise ValueError('Review background selection before upstream update')
    text = source('src/ps2/veronica/prog/ps2_event.c')
    header = source('include/ps2/veronica/prog/ps2_event.h')
    kind = re.search(r'typedef struct EVT_WRK\s*\{.*?\}\s*EVT_WRK;', header, re.S)[0]
    names = ['bhChangeBackColor', 'bhChangeBackColorEvt']
    bodies = [function(text, name) for name in names]
    prefix = '''#include "background.h"
#include <string.h>
/* File-local source globals: scalar host views, never binary overlays. */
/* Validated keys are 0..127. Compare in the signed domain of the table sentinels. */
static struct { unsigned int stg_no, ev_flg[32]; int rom_no, rcase; } system_view, *sys = &system_view;
static struct { unsigned int bak_col; } room_view, *rom = &room_view;
static struct { int ncut, evc_no; unsigned int fog_col; } cam;
static unsigned char BackColorFlag;
static uint32_t selected_color;
static unsigned selected_calls;
static void njSetBackColor(unsigned int a, unsigned int b, unsigned int c)
{ if (a == b && b == c) { selected_color = a; ++selected_calls; } }
#define bhChangeBackColor recvx_source_back_color
#define bhChangeBackColorEvt recvx_source_back_color_event
'''
    suffix = '''
int recvx_background_select(const RecvxBackgroundInput *input, uint32_t *color)
{
    if (!input || !color || input->stage >= 10 || input->room > 127 ||
        input->room_case > 127 || input->camera_number > 127 ||
        (input->event_camera != 0 && input->event_camera != 1)) return 2;
    system_view.stg_no=input->stage; system_view.rom_no=(int)input->room;
    system_view.rcase=(int)input->room_case;
    memcpy(system_view.ev_flg,input->event_flags,sizeof(system_view.ev_flg));
    room_view.bak_col=input->room_color;
    cam.ncut=cam.evc_no=(int)input->camera_number; cam.fog_col=input->fog_color;
    BackColorFlag=1; selected_calls=0;
    if(input->event_camera) bhChangeBackColorEvt(); else bhChangeBackColor();
    if(selected_calls!=1) return 1;
    *color=selected_color;
    return 0;
}
'''
    out = WORKSPACE / 'source/build/generated/background.c'
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(prefix+kind+'\n_Static_assert(sizeof(EVT_WRK)==16,"Original table width");\n'+
                   '\n\n'.join(bodies)+suffix, encoding='utf-8')
    report = {'upstream': revision, 'functions': [
        {'name': n, 'sha256': hashlib.sha256(b.encode()).hexdigest(), 'body_changed': False}
        for n, b in zip(names, bodies)]}
    (WORKSPACE/'source/build/reports/data/background_source.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')


if __name__ == '__main__':
    main()
