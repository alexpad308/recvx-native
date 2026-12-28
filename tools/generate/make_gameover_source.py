"""Adopt pinned normal Game Over controllers and original death/retry source order.

Explosion death runs through the native player actor and effect/sound services;
the fixed death camera, default texture restore and model-node un-hide remain
bounded with the Game Over presenter.  Portable draw services capture source
strips/fonts by value for synchronous native presentation.
"""
from project_paths import WORKSPACE
from pathlib import Path
import re,json,hashlib,difflib
from make_exit_chain import source,extract,ROOT,PIN
from source_inputs import source_pin

def main():
    assert source_pin()==PIN
    text=source('src/ps2/veronica/prog/gameover.c')
    types=source('include/ps2/veronica/prog/gameover.h')
    gv=types[types.index('typedef struct GV_WORK'):types.index('typedef struct GV_WRK')]
    gv=gv.replace('NJS_POINT3COL','GvoPoint3Col').replace('NJS_COLOR','GvoColor')
    gvw=types[types.index('typedef struct GV_WRK'):types.index('} GV_WRK;')+len('} GV_WRK;')]
    tables=text[text.index('const float gov_yn'):text.index('STRIPPED_DOUBLE_CODE')]
    mtn=re.search(r'const [^;\n]+ PlMtnAct\[.*?\};',source('src/ps2/veronica/prog/player.c'),re.S)
    if not mtn: raise ValueError('PlMtnAct player table drift')
    names=['bhControlGameOver','bhSelectContinue','bhInitGameOver','bhMainGameOver','bhExitGameOver','bhDrawGameOver']
    parts=['/* recvx-decomp '+PIN+'\n'+(ROOT/'deps/sources/recvx-decomp/LICENSE').read_text()+'\n*/',
        'typedef struct { float x,y; } GvoPoint2;',
        'typedef union { uint32_t color; struct { uint16_t u,v; } tex; } GvoColor;',
        'typedef struct { NJS_POINT3 *p; GvoColor *col,*tex; int num; } GvoPoint3Col;',gv,gvw,tables,'static '+mtn[0],
        '''/* Explosion death setup: original selects the PlMtnAct death motion while the
 * frame counter still belongs to the interrupted motion.  Guard the source
 * table indexes and remap the frame through bhGetFrameNum (same as injury). */
static void gvo_player_death_motion(uint8_t weapon_type, uint8_t damage_level)
{
    const RecvxRoomMotionBank *interrupted=player_actor.motion_bank;
    const RecvxRoomMotionBank *bank=player_actor.previous_motion_bank;
    const unsigned old=player_actor.motion_number;
    if (weapon_type>1u || damage_level>2u) {
        fprintf(stderr,"Monitor boundary=gameover.explosion-motion-index weapon=%u damage=%u\\n",
            (unsigned)weapon_type,(unsigned)damage_level);gvo_failed=1;return;
    }
    const unsigned motion=PlMtnAct[weapon_type][damage_level][3];
    if (!interrupted || !bank || old>=interrupted->slot_count || motion>=bank->slot_count ||
        !interrupted->slots[old].data || !bank->slots[motion].data) {
        fprintf(stderr,"Monitor boundary=gameover.explosion-motion-bank old=%u new=%u\\n",
            old,motion);gvo_failed=1;return;
    }
    int32_t remapped=0;
    if (recvx_player_frame_remap(interrupted->slots[old].frame_count,
            bank->slots[motion].frame_count,player_actor.frame,&remapped)) {
        fprintf(stderr,"Monitor boundary=gameover.explosion-motion-remap old=%u new=%u frame=%d\\n",
            old,motion,(int)player_actor.frame);gvo_failed=1;return;
    }
    monitor_bind_player_motion_bank(bank);
    player_actor.frame=remapped;
    player_actor.motion_number=motion;
}''']
    parts += ['static void gvo_'+n+'(void);' for n in names]
    parts += ['static void (*const gvo_modes[4])(void) = {'+', '.join('gvo_'+n for n in names[1:5])+'};']
    rows=[];diff=[]
    for name in names:
        original=extract(text,name); body=original
        body=re.sub(r'void '+name+r'\(\)', 'static void gvo_'+name+'(void)',body,count=1)
        body=body.replace('NJS_POINT2','GvoPoint2').replace('NJS_POINT3COL','GvoPoint3Col').replace('NJS_COLOR','GvoColor')
        if name=='bhSelectContinue':body=body.replace('bhGetFreeMemory(sizeof(GV_WORK), 32)','gvo_allocate(sizeof(GV_WORK))')
        if name=='bhControlGameOver':body=body.replace('bhCtrGov_mode0[sys->gov_md0]()','gvo_modes[sys->gov_md0]()')
        if name=='bhInitGameOver':
            body=body.replace('gv->cl[i].color = -1;', 'gv->cl[i].color = UINT32_MAX;')
            body=re.sub(r'(gv->uv[^;]+\.tex\.[uv] = )([^;]+);', r'\1(uint16_t)(\2);', body)
            body=body.replace('volatile int stack __attribute__((aligned(16)))','int stack').replace('    stack;','    (void)stack;')
            body=body.replace('sys->evt_tmd = 0;','event_runtime.runtime_flags &= ~0u; /* evt_tmd handled by gvo_timer_clear below. */') if False else body
            body=body.replace('    sys->evt_tmd = 0;\n    sys->evt_tim = 0;', '    gvo_timer_clear();')
        if name=='bhMainGameOver':
            a=body.index('            if ((sys->gm_flg & 0x400))');b=body.index('            sys->gov_md1++;',a)
            explosion=body[a:b]
            explosion=re.sub(r'plp->mlwP->owP\[7\].*?owP\[4\]\.flg\s*&=\s*~0x2;',
                '/* Source un-hides player model nodes 7/11/5/4 for the death camera; native node clip ownership is unchanged. */',explosion,flags=re.S)
            explosion=re.sub(r'cam\.flg = 0x40;.*?cam\.pz = cam\.pzp = 35\.0f;',
                '/* Source fixed death camera flg0x40/pers11832/ln0/angles0/pos(0,10,35): the native Game Over presenter owns the explosion view. */',explosion,flags=re.S)
            for old,new in [
                ('plp->stflg &= ~0x1000000;','player_stflg &= ~0x1000000u;\n                sys->player_status_flags = player_stflg;'),
                ('plp->px = 0;','room_runtime.player_state.position[0] = 0.0f;'),
                ('plp->py = 0;','room_runtime.player_state.position[1] = 0.0f;'),
                ('plp->pz = 0;','room_runtime.player_state.position[2] = 0.0f;'),
                ('plp->ay = 35499;','room_runtime.player_state.angles[1] = 35499;\n                gvo_player_death_matrix();'),
                ('plp->mnwP = plp->mnwPb;','/* Restore mnwPb after sampling the interrupted clip for frame remapping. */'),
                ('plp->mtn_no = PlMtnAct[((EXP_WORK*)plp->exp0)->wpntp][((EXP_WORK*)plp->exp0)->dmlvl][3];','gvo_player_death_motion(player_action_work.weapon_type, player_action_work.damage_level);\n                if (gvo_failed) return;'),
                ('plp->hokan_rate  = 0;','player_actor.interpolation_rate = 0;'),
                ('plp->hokan_count = 0;','player_actor.interpolation_count = 0;'),
                ('plp->mtn_add = 65536;','player_actor.motion_add = 65536;'),
                ('plp->mlwP->texP = plp->txp[0];','/* Source restores the default player texture; the native texture owner retains the installed set. */'),
                ('bhClearEffect();','if (!gvo_clear_effects()) return;'),
            ]:
                if old not in explosion: raise ValueError('explosion source drift: '+old)
                explosion=explosion.replace(old,new)
            explosion=re.sub(r'sys->obwp\[0\]\.mdflg &= ~0x1;\s*\n\s*sys->obwp\[1\]\.mdflg &= ~0x1;',
                'if (sys->obwp) { sys->obwp[0].mdflg &= ~0x1u; sys->obwp[1].mdflg &= ~0x1u; }',explosion)
            if 'sys->obwp' not in explosion: raise ValueError('explosion source drift: obwp')
            if 'plp->' in explosion or 'cam.' in explosion: raise ValueError('explosion source drift: unmapped plp/cam')
            body=body[:a]+explosion+body[b:]
            a=body.index('    case 10:');b=body.index('\n    }',a)
            case10=body[a:b]
            for old,new in [
                ('bhSetMotion(plp, plp->mtn_add, 0, NULL);','gvo_player_motion_step();\n        if (gvo_failed) return;'),
                ('bhCalcModel(plp);','/* Motion clock/pose/tree publication is atomic in gvo_player_motion_step. */'),
                ('(plp->mtn_no == 25) && ((plp->frm_no / 65536) == 0)','(player_actor.motion_number == 25u) && ((player_actor.frame / 65536) == 0)'),
                ('plp->mtn_no = 26;','player_actor.motion_number = 26u;'),
                ('plp->mtn_no = 25;','player_actor.motion_number = 25u;'),
                ('plp->hokan_rate  = 49152;','player_actor.interpolation_rate = 49152;'),
                ('plp->hokan_count = 8;','player_actor.interpolation_count = 8;'),
                ('plp->mtn_add = 65536;','player_actor.motion_add = 65536;'),
                ('plp->frm_no = 0;','player_actor.frame = 0;'),
                ('bhSetScreenFade(-1, 30.0f);','bhSetScreenFade(0xFFFFFFFFu, 30.0f);'),
                ('CallPlayerActionSe(534, 1);','gvo_action_se(534u);'),
                ('bhSetExplosionEffect((NJS_POINT3*)&gov_etb[gv->exp_ct].px);','gvo_explosion(&gov_etb[gv->exp_ct].px);'),
            ]:
                if old not in case10: raise ValueError('case10 source drift: '+old)
                case10=case10.replace(old,new)
            if 'plp->' in case10: raise ValueError('case10 source drift: unmapped plp')
            body=body[:a]+case10+'    default:\n        recvx_title_required("gameover.submode-source-required");'+body[b:]
            body=body.replace('    njSetPerspective(11832);\n    njSetMatrix(NULL, cmat);','    /* Original fixed perspective11832, unit cmat: consumed by the Game Over presenter. */')
            body=body.replace('yn = (float*)&gov_yn;','yn = gov_yn;').replace('float* yn;','const float* yn;')
            body=body.replace('(((int)(128.0f * njSin(gv->cur_ct)) + 120) << 24)', '((uint32_t)((int)(128.0f * njSin(gv->cur_ct)) + 120) << 24)')
        if name=='bhDrawGameOver':
            a=body.index('    njTextureFilterMode(1);');b=body.index('    p3c.p',a)
            body=body[:a]+'    gvo_material(); /* filter1, blend8/6, SYSTEM texture4 */\n\n'+body[b:]
        replacements={'sys->ev_flg':'sys->event_flags','sys->st_flg':'sys->state_flags',
            'bhCrFlg(':'gvo_clear_flag(','bhCkFlg(':'gvo_check_flag(',
            'bhDispMessageEx(':'gvo_message(','bhDispFontEx(':'gvo_font(',
            'CallPlayerDeadVoice(':'gvo_dead_voice(','bhPopGameData();':'gvo_pop();',
            'njFogDisable();':'/* Fog is disabled in the isolated overlay pass. */',
            'njClipZ(-2.0f, -20000.0f);':'/* Fixed overlay clip -2..-20000, independent from room camera. */',
            'njDrawTriangle3D(':'gvo_emit('}
        for a,b in replacements.items():body=body.replace(a,b)
        body=body.replace('gvo_emit(&p3c,', 'gvo_emit(p3c.p,p3c.col,p3c.tex,p3c.num,')
        for n in names:body=re.sub(r'(?<![\w])'+n+r'\(', 'gvo_'+n+'(',body)
        parts.append(body)
        rows.append(dict(function=name,complete=name!='bhMainGameOver',source_sha256=hashlib.sha256(original.encode()).hexdigest(),generated_sha256=hashlib.sha256(body.encode()).hexdigest(),caller='original task14 -> monitor_gameover_tick',owner='SYS gov fields / one native GV_WORK / value draw snapshot',remaining='explosion branch native; fixed camera/texture/node presentation bounded' if name=='bhMainGameOver' else 'native service adaptation; visual parity bounded'))
        diff+=list(difflib.unified_diff(original.splitlines(True),body.splitlines(True),fromfile='upstream/'+name,tofile='host/'+name))
    # Enemy-owned mode6 now runs in the authoritative actor source player
    # family with its shared collision tail; retire this host-state duplicate.
    # Controller wrapper comes after the source declarations.
    parts.append('''int recvx_monitor_gameover_tick(void)
{
    if (!sys || !source || !room_resource_generation || gvo_failed) {
        monitor_failure="Game Over requires retained live room/source owner"; return 0;
    }
    if (sys->gov_md0>=4u) {monitor_failure="Game Over mode malformed";return 0;}
    unsigned mouse_edge=0;
    if(menu_mouse.owner==MouseRetry && gvo_draw.retry_cursor && gvo_draw.retry_prompt &&
       !((sys->pad_ps|sys->pad_on)&0x180cu)) {
        const int x=menu_mouse.x,y=menu_mouse.y;
        menu_mouse.owner=MouseNone;
        if(menu_mouse.click==2)mouse_edge=8u;
        else if(y>=235 && y<272 && x>=212 && x<432) {
            mouse_edge=x<324?4u:8u;
            if(menu_mouse.click==1)mouse_edge|=0x800u;
        } else if(menu_mouse.click==1 && y>=283 && y<313 && x>=184 && x<498)
            mouse_edge=x<216?4u:x<328?8u:0x800u;
    }
    gvo_draw=(RecvxGameOverDraw){0};
    gvo_draw.generation=room_resource_generation;
    sys->pad_ps|=mouse_edge;
    gvo_bhControlGameOver();
    sys->pad_ps&=~mouse_edge;
    if (gvo_failed) {monitor_failure="Game Over retained source/service prefix";return 0;}
    if (source && sys->gov_md0==2u && sys->gov_md1!=0u)gvo_draw.black=1u;
    return 1;
}''')
    out=WORKSPACE/'source/build/generated/gameover_source.inc';out.write_text('\n\n'.join(parts)+'\n',encoding='utf-8',newline='\n')
    (WORKSPACE/'source/build/reports/data/gameover_source.json').write_text(json.dumps({'pin':PIN,'functions':rows},indent=2)+'\n')
    (WORKSPACE/'source/build/reports/gameover_source.diff').write_text(''.join(diff))
    print('Generated Game Over controller / native explosion death branch')
if __name__=='__main__':main()
