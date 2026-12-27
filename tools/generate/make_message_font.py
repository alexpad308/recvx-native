"""Extract original US message metrics behind fixed-width host declarations."""
from project_paths import WORKSPACE
from source_inputs import source_pin
import re
import difflib, hashlib, json
from make_title_state import extract
from make_pad_source import ROOT, UP, PIN, source, function

def main():
    assert source_pin()==PIN
    text=source('src/ps2/veronica/prog/message.c')
    sizes=re.search(r'const unsigned char FontSz\[126\] = .*?;',text,re.S)[0]
    positions=re.search(r'const float mes_spos\[3\]\[4\] = .*?;',text,re.S)[0]
    body=function(text,'bhGetFontSize')
    prefix='#include "message_runtime.h"\n#define FontSz recvx_message_font_sizes\n#define bhGetFontSize recvx_message_font_size\n#define mes_spos recvx_message_positions\n'
    (WORKSPACE/'source/build/generated/message_font.c').write_text(prefix+sizes+'\n'+positions+'\n'+body+'\n',encoding='utf-8')

    # Complete shared name decoder/control body. Table/word and glyph services
    # are checked host boundaries; the existing APIs admit unit-font decoding.
    original=extract(text,'bhDispItemName')
    replacements=[
        ('int bhDispItemName(NJS_POINT2* pos, int id, int color, int count, float pri)',
         'static int message_source_item_name(MessageNameSource *name_source, MessageNamePoint *pos, int id, int color, int count, float pri)'),
        ('    unsigned short* dp;','    /* Bounded disk-word reader owns the source cursor. */'),
        ('dp = (unsigned short*)((char*)sys->mes_ip + sys->mes_ip[id + 1]);',
         'if (!message_name_bind(name_source,id)) return -1;'),
        ('while (TRUE)','while (1)'),
        ('cd = *dp++;','if (!message_name_read(name_source,&cd)) return -1;'),
        ('bhDispFont(pos, cd, color, pri);','if (!message_name_glyph(name_source,pos,cd,color,pri)) return -1;'),
        ('FontScaleX','name_source->scale_x'),
        ('bhGetFontSize(cd)','recvx_message_font_size(cd)'),
    ]
    adapted=original
    for before,after in replacements:
        expected=2 if before=='FontScaleX' else 1
        if adapted.count(before)!=expected:raise ValueError('bhDispItemName source drift: '+before)
        adapted=adapted.replace(before,after)
    notice='/* Generated from recvx-decomp '+PIN+'; do not edit.\n'+(UP/'LICENSE').read_text(encoding='utf-8')+'\n*/\n'
    out=WORKSPACE/'source/build/generated'
    (out/'message_item_name.inc').write_text(notice+adapted+'\n',encoding='utf-8')
    (out/'message_item_name.patch').write_text(''.join(difflib.unified_diff(original.splitlines(True),adapted.splitlines(True),fromfile='message.c:bhDispItemName',tofile='message_item_name.inc:message_source_item_name')),encoding='utf-8')
    (out/'message_item_name.json').write_text(json.dumps({'pin':PIN,'source_file':'src/ps2/veronica/prog/message.c',
        'source_file_sha256':hashlib.sha256(text.encode()).hexdigest(),
        'function':'bhDispItemName','source_sha256':hashlib.sha256(original.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(adapted.encode()).hexdigest(),'replacements':replacements,
        'scope':'complete original name control/advance/count body over checked reader and unit-font glyph capture; not GPU/font-scale/depth or SpriteOnOff closure',
        'failure':'per-API staging atomic; accepted internal reader/position/glyph writes retained until API boundary; first rejected seam stops source body'},indent=2)+'\n',encoding='utf-8')


    original=extract(text,'bhDispFont')
    replacements=[
        ('NJS_POINT2COL','MessageFontPolygon'),('NJS_POINT2','MessageFontPoint'),('NJS_COLOR','MessageFontColor'),
        ('void bhDispFont(MessageFontPoint* pos, int code, int color, float pri)',
         'static void message_source_font(MessageFontCapture *capture, const MessageFontPoint *pos, int code, int color, float pri)'),
        ('njTextureFilterMode(0);','if (!message_font_filter(capture,0)) return;'),
        ('njColorBlendingMode(0, 8);','if (!message_font_blend(capture,0,8)) return;'),
        ('njColorBlendingMode(1, 6);','if (!message_font_blend(capture,1,6)) return;'),
        ('njSetTexture(&sys->ef_tlist);','if (!message_font_texture(capture)) return;'),
        ('njSetTextureNum(code / 324);','if (!message_font_slot(capture,code / 324)) return;'),
        ('FontScaleX','capture->scale_x'),('FontScaleY','capture->scale_y'),
        ('njDrawPolygon2DM(&p2c, 4, pri, 0x80000060);',
         'message_font_polygon(capture,&p2c,4,pri,0x80000060u);'),
    ]
    adapted=original
    for before,after in replacements:
        if before not in adapted:raise ValueError('bhDispFont source drift: '+before)
        adapted=adapted.replace(before,after)
    (out/'message_font_polygon.inc').write_text(notice+adapted+'\n',encoding='utf-8')
    (out/'message_font_polygon.patch').write_text(''.join(difflib.unified_diff(original.splitlines(True),adapted.splitlines(True),fromfile='message.c:bhDispFont',tofile='message_font_polygon.inc:message_source_font')),encoding='utf-8')
    (out/'message_font_polygon.json').write_text(json.dumps({'pin':PIN,'source_file':'src/ps2/veronica/prog/message.c',
        'function':'bhDispFont','source_sha256':hashlib.sha256(original.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(adapted.encode()).hexdigest(),'replacements':replacements,
        'scope':'complete source font geometry/color/UV and ordered filter/blend/font-slot contract; unit-font fallback consumer; persistent Ninja/OT/depth remains open'},indent=2)+'\n',encoding='utf-8')


    # Complete static room/system caller pair, including authored count rules.
    rows=[]; bodies=[]; patches=[]
    for symbol,target in [('bhDispMessage','message_source_static'),('bhDispMessageEx','message_source_static_ex')]:
        original=extract(text,symbol)
        signature=original[:original.index('\n{')]
        adapted_signature=signature.replace('int '+symbol+'(', 'static int '+target+'(MessageStaticSource *message_source, ')
        replacements=[(signature,adapted_signature),('NJS_POINT2','MessageStaticPoint'),
            ('    unsigned short* dp;', '    /* Checked disk-word cursor belongs to message_source. */'),
            ('    unsigned int* mes_dp;', '    /* Table owner is bound explicitly; no pointer overlay. */'),
            ('    float stx;', '    /* No source uses stx. */'),
            ('    float sty;', '    /* No source uses sty. */'),
            ('mes_dp = rom->mesp;', '/* Room table was admitted by the concrete caller. */'),
            ('mes_dp = sys->mes_sp;', '/* System table was admitted by the concrete caller. */'),
            ('dp = (unsigned short*)((char*)mes_dp + rom->mesp[mes_idx + 1]);',
             'if (!message_static_bind(message_source,0,mes_idx)) return -1;'),
            ('dp = (unsigned short*)((char*)mes_dp + sys->mes_sp[mes_idx + 1]);',
             'if (!message_static_bind(message_source,1,mes_idx)) return -1;'),
            ('dp = sys->mes_tp;', 'if (!message_static_bind(message_source,2,mes_idx)) return -1;'),
            ('while (TRUE)', 'while (1)'),
            ('cd = *dp++;', 'if (!message_static_read(message_source,&cd)) return -1;'),
            ('dp++;', 'if (!message_static_skip(message_source)) return -1;'),
            ('FontScaleX', 'message_source->scale_x'),('FontScaleCR', 'message_source->scale_cr'),
            ('bhGetFontSize(cd)', 'recvx_message_font_size(cd)')]
        if symbol=='bhDispMessage':
            replacements.append(('bhDispFont(&pos, cd, color, pri);',
                'if (!message_static_glyph(message_source,&pos,cd,color,pri)) return -1;'))
        else:
            replacements.append(('bhDispFontEx(&pos, cd, argb, pri);',
                'if (!message_static_glyph_ex(message_source,&pos,cd,argb,pri)) return -1;'))
        adapted=original
        for before,after in replacements:
            if before not in adapted:raise ValueError(symbol+' source drift: '+before)
            adapted=adapted.replace(before,after)
        inverse=adapted
        for before,after in reversed(replacements):inverse=inverse.replace(after,before)
        if inverse!=original:raise ValueError(symbol+' inverse drift')
        rows.append({'function':symbol,'generated_function':target,'source_sha256':hashlib.sha256(original.encode()).hexdigest(),
            'generated_sha256':hashlib.sha256(adapted.encode()).hexdigest(),'replacements':replacements})
        bodies.append(adapted)
        patches.append(''.join(difflib.unified_diff(original.splitlines(True),adapted.splitlines(True),fromfile='message.c:'+symbol,tofile='message_static.inc:'+target)))
    (out/'message_static.inc').write_text(notice+'\n\n'.join(bodies)+'\n',encoding='utf-8')
    (out/'message_static.patch').write_text('\n'.join(patches),encoding='utf-8')
    (out/'message_static.json').write_text(json.dumps({'pin':PIN,'source_file':'src/ps2/veronica/prog/message.c',
        'source_file_sha256':hashlib.sha256(text.encode()).hexdigest(),'functions':rows,
        'scope':'complete room/system static message caller control; checked bounded words and unit-font glyph capture; prefix Ex accepts indexed palette only; no global font/OT closure'},indent=2)+'\n',encoding='utf-8')


    # Complete interactive controller; existing authoritative objects are referenced.
    original=extract(text,'bhControlMessage')
    replacements=[
        ('void bhControlMessage(int mode)', 'static void message_source_control(MessageControlSource *control, int mode)'),
        ('NJS_POINT2', 'MessageControlPoint'),
        ('    unsigned short* dt;', '    /* Checked control cursor replaces the guest pointer. */'),
        ('dt = (unsigned short*)sys->mes_dp;', 'control->cursor = control->state->offset;'),
        ('cd = *dt++;', 'if (!message_control_read(control,&cd)) return;'),
        ('id = *dt++;', 'if (!message_control_read(control,&id)) return;'),
        ('dt++;', 'if (!message_control_skip(control)) return;'),
        ('sys->mes_tim = *dt++;', 'if (!message_control_wait(control)) return;'),
        ('sys->mes_dp = (unsigned int*)dt;', 'control->state->offset = control->cursor;'),
        ('itn = bhDispItemName(&pos, id, 0, (sys->mes_ct - mct) + 1, -0.9f);',
         'if (!message_control_name(control,&pos,id,mct,&itn)) return;'),
        ('bhDispFont(&pos, cd, col, -0.9f);', 'if (!message_control_glyph(control,&pos,cd,col,0)) return;'),
        ('bhDispFont(&pos, 28, 0, -0.9f);', 'if (!message_control_glyph(control,&pos,28,0,1)) return;'),
        ('bhDispFont(&pos, 29, 0, -0.9f);', 'if (!message_control_glyph(control,&pos,29,0,1)) return;'),
        ('CallSystemSe(0, 2);', 'if (!message_control_sound(control)) return;'),
        ('sys->mes_ct += 65536;', 'if (!message_control_add(control,&control->state->count,65536)) return;'),
        ('sys->mes_ct += 4;', 'if (!message_control_add(control,&control->state->count,4)) return;'),
        ('sys->mes_ct++;', 'if (!message_control_add(control,&control->state->count,1)) return;'),
        ('mct += itn;', 'if (!message_control_add(control,&mct,itn)) return;'),
        ('mct++;', 'if (!message_control_add(control,&mct,1)) return;'),
        ('sys->mes_sel += 100;', 'if (!message_control_add(control,&control->state->selection,100)) return;'),
        ('sys->mes_sel--;', 'if (!message_control_add(control,&control->state->selection,-1)) return;'),
        ('sys->mes_sel++;', 'if (!message_control_add(control,&control->state->selection,1)) return;'),
        ('sys->mes_sps[sys->mes_seln].x = pos.x;',
         'if (!message_control_anchor(control,&pos)) return;'),
        ('sys->mes_sps[sys->mes_seln].y = pos.y;', '/* Both checked anchor coordinates were captured together. */'),
        ('pos.x = sys->mes_sps[sys->mes_sel].x;', 'if (!message_control_position(control,&pos)) return;'),
        ('pos.y = sys->mes_sps[sys->mes_sel].y;', '/* Both checked selection coordinates were loaded together. */'),
        ('if ((sys->st_flg & 0x8000)) \n        {',
         'if ((sys->st_flg & 0x8000)) \n        {\n            if (!message_control_selection(control)) return;'),
        ('sys->pad_old = sys->pad_oldb;', 'sys->pad_old = sys->pad_oldb;\n                control->pad->valid = (sys->st_flg & 0x80) ? 1u : 0u;'),
        ('sys->sp_flg = -1;', '*control->special = UINT32_MAX;'),
        ('mes_spos', 'recvx_message_positions'),('FontScaleX', 'control->scale_x'),('FontScaleCR', 'control->scale_cr'),
        ('bhGetFontSize(cd)', 'recvx_message_font_size(cd)'),
    ]
    # Replace the longer pointer-read assignment before the generic dt++ skip.
    wait=replacements.pop(7);replacements.insert(6,wait)
    mappings={'mes_ct':'control->state->count','mes_tim':'control->state->timer',
        'mes_fls':'control->state->flash','mes_sel':'control->state->selection',
        'mes_seln':'control->state->selection_count','st_flg':'(*control->flags)',
        'cb_flg':'(*control->callback)','sp_flg':'(*control->special)',
        'gm_flg':'control->game_flags','tk_flg':'control->task_flags','ts_flg':'control->task_suspended',
        'sb_id':'control->item_id','pad_onb':'control->pad->saved_on','pad_psb':'control->pad->saved_press',
        'pad_oldb':'control->pad->saved_old','pad_on':'control->pad->on','pad_ps':'control->pad->press','pad_old':'control->pad->old'}
    # Map authoritative fields before adapting checked statements. Reverse longer
    # host expressions first, avoiding selection/selection_count prefix aliases.
    field_rows=[('sys->'+key,value) for key,value in sorted(mappings.items(),key=lambda row:len(row[1]))]
    def mapped(value):
        for before,after in field_rows:value=re.sub(re.escape(before)+r'\b',lambda match:after,value)
        return value
    replacements=field_rows+[(mapped(before),mapped(after)) for before,after in replacements]
    for literal in sorted(set(re.findall(r'0x[0-9A-Fa-f]+',original)),key=lambda value:(-len(value),value)):
        if literal!='0x1F':replacements.append((literal,literal+'u'))
    adapted=original
    for before,after in replacements:
        if before not in adapted:raise ValueError('bhControlMessage source drift: '+before)
        adapted=re.sub(re.escape(before)+r'\b',lambda match:after,adapted) if before.startswith('0x') or (before,after) in field_rows else adapted.replace(before,after)
    inverse=adapted
    for before,after in reversed(replacements):inverse=inverse.replace(after,before)
    if inverse!=original:raise ValueError('bhControlMessage inverse drift')
    if 'sys->' in adapted or re.search(r'\bdt\b',adapted):raise ValueError('Unadapted control guest owner')
    (out/'message_control.inc').write_text(notice+adapted+'\n',encoding='utf-8')
    (out/'message_control.patch').write_text(''.join(difflib.unified_diff(original.splitlines(True),adapted.splitlines(True),fromfile='message.c:bhControlMessage',tofile='message_control.inc:message_source_control')),encoding='utf-8')
    (out/'message_control.json').write_text(json.dumps({'pin':PIN,'source_file':'src/ps2/veronica/prog/message.c',
        'function':'bhControlMessage','source_sha256':hashlib.sha256(original.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(adapted.encode()).hexdigest(),'replacements':replacements,
        'scope':'complete interactive source controller over authoritative state references; checked cursor/name/glyph/selection/arithmetic/sound; production partial writes retained, legacy wrapper staging explicit'},indent=2)+'\n',encoding='utf-8')


    # Full initializer shared by admitted room/system callers.
    original=extract(text,'bhSetMessage')
    replacements=[
        ('void bhSetMessage(int mes_typ, int mes_idx)',
         'static void message_source_init(MessageInitSource *init, int mes_typ, int mes_idx)'),
        ('sys->mes_dp = rom->mesp;', 'if (!message_init_table(init,0)) return;'),
        ('sys->mes_dp = sys->mes_sp;', 'if (!message_init_table(init,1)) return;'),
        ('sys->mes_idx = mes_idx + 1;', 'init->state->index = (uint32_t)mes_idx + 1u;'),
        ('sys->mes_dp = (unsigned int*)((unsigned char*)sys->mes_dp + sys->mes_dp[sys->mes_idx]);',
         'if (!message_init_cursor(init)) return;'),
        ('sys->mes_ct','init->state->count'),('sys->mes_tim','init->state->timer'),
        ('sys->mes_fls','init->state->flash'),('sys->mes_sel','init->state->selection'),
        ('sys->st_flg','(*init->flags)'),('sys->cb_flg','(*init->callback)'),
    ]
    for literal in sorted(set(re.findall(r'0x[0-9A-Fa-f]+',original)),key=lambda value:(-len(value),value)):
        replacements.append((literal,literal+'u'))
    adapted=original
    for before,after in replacements:
        if before not in adapted:raise ValueError('bhSetMessage source drift: '+before)
        adapted=re.sub(re.escape(before)+r'\b',lambda match:after,adapted) if before.startswith('0x') else adapted.replace(before,after)
    inverse=adapted
    for before,after in reversed(replacements):inverse=inverse.replace(after,before)
    if inverse!=original or 'sys->' in adapted or 'rom->' in adapted:raise ValueError('bhSetMessage inverse/owner drift')
    (out/'message_init.inc').write_text(notice+adapted+'\n',encoding='utf-8')
    (out/'message_init.patch').write_text(''.join(difflib.unified_diff(original.splitlines(True),adapted.splitlines(True),fromfile='message.c:bhSetMessage',tofile='message_init.inc:message_source_init')),encoding='utf-8')
    (out/'message_init.json').write_text(json.dumps({'pin':PIN,'source_file':'src/ps2/veronica/prog/message.c',
        'function':'bhSetMessage','source_sha256':hashlib.sha256(original.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(adapted.encode()).hexdigest(),'replacements':replacements,
        'scope':'complete source room/system initializer after existing table admission; checked selected-offset seam; atomic public publication'},indent=2)+'\n',encoding='utf-8')



    # Complete setter reused by actual call-time name owner and both font views.
    original=extract(text,'bhFontScaleSet')
    replacements=[('void bhFontScaleSet(float ScaleX, float ScaleY, float ScaleCR)',
        'static void message_source_scale(RecvxMessageFontStyle *style, float ScaleX, float ScaleY, float ScaleCR)'),
        ('FontScaleX','style->scale_x'),('FontScaleY','style->scale_y'),('FontScaleCR','style->scale_cr')]
    adapted=original
    for before,after in replacements:
        if before not in adapted:raise ValueError('Font setter drift '+before)
        adapted=adapted.replace(before,after)
    inverse=adapted
    for before,after in reversed(replacements):inverse=inverse.replace(after,before)
    if inverse!=original:raise ValueError('Font setter inverse drift')
    (out/'message_font_scale.inc').write_text(notice+adapted+'\n',encoding='utf-8')
    (out/'message_font_scale.patch').write_text(''.join(difflib.unified_diff(original.splitlines(True),adapted.splitlines(True),fromfile='message.c:bhFontScaleSet',tofile='message_font_scale.inc:message_source_scale')),encoding='utf-8')
    (out/'message_font_scale.json').write_text(json.dumps({'pin':PIN,'source_file':'src/ps2/veronica/prog/message.c','function':'bhFontScaleSet',
        'source_sha256':hashlib.sha256(original.encode()).hexdigest(),'generated_sha256':hashlib.sha256(adapted.encode()).hexdigest(),
        'replacements':replacements,'scope':'complete original assignment order over explicit call-time style; persistent whole-game font owner remains incomplete'},indent=2)+'\n',encoding='utf-8')


if __name__=='__main__':
    main()
