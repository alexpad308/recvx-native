"""Adopt pinned fileview family over Monitor-owned UI/resources."""
from project_paths import WORKSPACE
from source_inputs import enhanced_source, source_pin
import re,hashlib,json,difflib
from make_pad_source import ROOT,UP,PIN,source
from make_title_state import extract

def checked_menu_sounds(body,name,total,insertions):
    """Stop void source callers at a rejected native seam; retain prior writes."""
    pattern=r'(?m)^([ \t]*)file_sound\([^;\n]*\);[ \t]*$'
    sites=list(re.finditer(pattern,body))
    if len(sites)!=total:raise ValueError(name+' menu sound source drift')
    added=0
    for site in reversed(sites):
        if re.match(r'\s*return;',body[site.end():]):continue
        body=body[:site.end()]+'\n'+site[1]+'if (file_source_failure) return;'+body[site.end():]
        added+=1
    if added!=insertions:raise ValueError(name+' menu sound return drift')
    return body


def portable_parts_table(table):
    """Explicit signed anim terminator; never narrow literal255 into char."""
    if not table.startswith('PARTS '):raise ValueError('PARTS declaration required')
    adapted,count=re.subn(r'(0x00,\s*)0xFF(?=,)',r'\g<1>-1',table)
    if count!=table.count('0xFF') or count>1:
        raise ValueError('Review PARTS anim terminator: '+table.splitlines()[0])
    replacements=[]
    if count:
        a=re.search(r'0x00,\s*0xFF,',table).group()
        replacements=[(a,a.replace('0xFF','-1'))]
    return adapted,replacements


def main():
    if source_pin()!=PIN:raise ValueError('Review fileview pin')
    original=source('src/ps2/veronica/prog/fileview.c')
    types=source('include/ps2/veronica/prog/types.h')
    names=['ControlFileView','FileSelect','FileFlagInit01','FileFlagInit','GetFile','FileViewInit','FileViewMain','FileViewExit','FileExit00','FileExit01','SearchTag','SelectFile','SelectTag','FileScreenCancel','FileScrollSet','FileGetWait','PageScroll','FileEtcDisplay','StatusToFileView','ReadFstx','FileNumberSwitch','PlayPageCheck']
    notice='/* AshfordFamily/recvx-decomp '+PIN+'\n'+(UP/'LICENSE').read_text()+'*/\n'
    hdr=re.search(r'typedef struct FV_WORK\s*\{.*?\} FV_WORK;',types,re.S).group()
    hdr=hdr.replace('NJS_TEXNAME','RecvxFileTexName').replace('NJS_TEXLIST','RecvxFileTexList').replace('NJS_ARGB','RecvxFileColor')
    parts=re.search(r'typedef struct PARTS\s*\{.*?\} PARTS;',types,re.S).group().replace('NJS_ARGB','RecvxFileColor').replace('PARTS','RecvxFilePart')
    if parts.count('    char anim;')!=1:raise ValueError('PARTS anim type drift')
    parts=parts.replace('    char anim;','    signed char anim;')
    data=original[original.index('unsigned int fstbl'):original.index('typedef void (*FileViewMode_proc)')]
    sub=source('src/ps2/veronica/prog/sub1.c')
    start=sub.index('PARTS parts_22b[6]');end=sub.index('};',start)+2
    data+=sub[start:end].replace('PARTS','RecvxFilePart')+'\n'
    start=sub.index('float cen_pos99[12][6]');end=sub.index('};',start)+2
    data+=sub[start:end]+'\nstatic float cen_pos[12][6];\n'
    table_evidence=[];table_portability_patch=[]
    # Keep original shutter, label and command tables in the one menu session.
    for declaration in ('NJS_TEXANIM parts_00[8]', 'NJS_TEXANIM parts_11[4]', 'NJS_TEXANIM parts_12[4]', 'NJS_TEXANIM parts_13[4]', 'PARTS parts_00b[24]', 'unsigned char menuanim[3][4]', 'NJS_TEXANIM parts_08[4]', 'NJS_TEXANIM parts_19[32]', 'NJS_TEXANIM parts_10[20]', 'NJS_TEXANIM parts_14[24]', 'PARTS parts_06b[24]', 'PARTS parts_08b[8]', 'PARTS parts_10b[24]', 'PARTS parts_01b[24]', 'PARTS parts_12b[8]', 'NJS_TEXANIM parts_07[4]', 'NJS_TEXANIM parts_05[8]', 'PARTS parts_02b[16]'):
        start=sub.index(declaration); end=sub.index('};',start)+2
        original_table=sub[start:end]
        if original_table.startswith('PARTS '):
            table,table_replacements=portable_parts_table(original_table)
        else:table,table_replacements=original_table,[]
        table=table.replace('NJS_TEXANIM','RecvxInventoryMenuAtlas').replace('PARTS','RecvxFilePart')
        table_evidence.append({'declaration':declaration,'sha256':hashlib.sha256(sub[start:end].encode()).hexdigest(),
            'generated_sha256':hashlib.sha256(table.encode()).hexdigest(),'replacements':table_replacements})
        if table_replacements:
            table_portability_patch.extend(difflib.unified_diff(original_table.splitlines(True),table.splitlines(True),
                fromfile='sub1.c:'+declaration,tofile='file_view.inc:'+declaration))
        data+=table+'\n'
    # One original cursor PARTS/atlas owner, shared by all live controllers.
    for declaration in ('PARTS parts_09b[8]','NJS_TEXANIM parts_15[8]'):
        start=sub.index(declaration);end=sub.index('};',start)+2
        original_table=sub[start:end]
        adapted=original_table.replace('PARTS','RecvxFilePart').replace('NJS_TEXANIM','RecvxInventoryMenuAtlas')
        data+=adapted+'\n'
        table_evidence.append({'declaration':declaration,'sha256':hashlib.sha256(original_table.encode()).hexdigest(),
            'generated_sha256':hashlib.sha256(adapted.encode()).hexdigest(),
            'replacements':[],'owner':'live original cursor PARTS/atlas; source static initialization, no pointer ownership'})
    # FILE sprite atlas shares the existing original parts22b controller.
    declaration='NJS_TEXANIM parts_22[8]'
    start=sub.index(declaration);end=sub.index('};',start)+2
    original_table=sub[start:end]
    table=original_table.replace('NJS_TEXANIM','RecvxInventoryMenuAtlas')
    data+=table+'\n'
    table_evidence.append({'declaration':declaration,'sha256':hashlib.sha256(original_table.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(table.encode()).hexdigest(),'replacements':[],
        'owner':'FILE parts22b live atlas; checked fstx_list consumer; framebuffer part0 separate'})
    data+='static unsigned char ViewCnt,cnt;\n'
    decl=''.join(('static '+('unsigned int ' if n=='FileNumberSwitch' else 'int ' if n in ('SearchTag','PlayPageCheck') else 'void ')+'fv_'+n+'(void);\n') for n in names if n not in ('SearchTag','FileNumberSwitch','SelectFile','SelectTag'))
    decl+='static void fv_SelectFile(RecvxItemDisplayResource *r);\nstatic void fv_SelectTag(RecvxItemDisplayResource *r);\n'
    decl+='static void fv_NameChangeSet(MonitorInventoryWork *st);\n'
    # Do not reuse monitor.c's global player_weapon name as a generated
    # parameter.  MSVC /W4 reports C4459 (shadowing), and the title-state
    # target treats that warning as an error.
    decl+='static void fv_WeaponSet(MonitorInventoryWork *st,unsigned int wpncsr,unsigned int lt_c,uint32_t *game_flags,unsigned int *event_flags,unsigned char *player_weapon_out,unsigned char *actor_mode,unsigned char modes[4]);\n'
    decl+='static int fv_SearchTag(int dir);\nstatic unsigned int fv_FileNumberSwitch(unsigned int num);\n'
    decl+='typedef void (*FileViewMode_proc)(void);\nstatic FileViewMode_proc FileViewMode[5]={fv_FileSelect,fv_FileViewInit,fv_FileViewMain,fv_FileViewExit,fv_FileGetWait};\n'
    bodies=[];ev=[];patch=table_portability_patch
    # Complete polygon wrapper shared by the three live visual callers.
    # Texture selection is call-local admission; no parallel Ninja state.
    old=extract(sub,'DrawPoly2D')
    replacements={
        'void DrawPoly2D(NJS_POINT2* pos00, NJS_COLOR* col00, NJS_COLOR* uv00, float pri, unsigned int atr, int texnum)':
            'static int fv_DrawPoly2D(RecvxInventoryPulseDraw *draw,const RecvxFilePoint2* pos00,const RecvxFilePackedColor* col00,const RecvxFilePackedColor* uv00,float pri,unsigned int atr,int texnum)',
        'NJS_POINT2COL':'FileSourcePoint2Color',
        'NJS_POINT2':'RecvxFilePoint2',
        'NJS_COLOR':'RecvxFilePackedColor',
        'njSetTexture(&swork.subtx_list);':'if (!file_poly_texture(texnum,atr)) return 0;',
        'njSetTextureNum(texnum);':'/* Texture index admitted above; no persistent host selector. */',
        'njDrawPolygon2D(&p2c, 4, pri, atr);':'return file_poly_capture(draw,&p2c,4,pri,atr);',
    }
    new=old
    for before,after in replacements.items():
        if before not in new:raise ValueError('DrawPoly2D source drift: '+before)
        new=new.replace(before,after)
    if re.search(r'\b(NJS_\w+|swork|njSetTexture|njSetTextureNum|njDrawPolygon2D)\b',new):raise ValueError('Unmapped DrawPoly2D dependency')
    bodies.append(new+'\n')
    ev.append({'function':'DrawPoly2D','source_file':'sub1.c','source_scope':'complete function',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'replacements':list(replacements.items()),
        'adaptation':'complete original quad/UV wrapper; const borrowed inputs; explicit derived output; checked real texture admission and polygon capture; no persistent selector'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='sub1.c:DrawPoly2D',tofile='file_view.inc:DrawPoly2D'))
    # Complete common PARTS sprite caller; device submission is a checked
    # derived view, not a second PARTS controller or a PS2 packet emulator.
    old=extract(sub,'SpriteSet2D')
    new=old.replace('void SpriteSet2D(S_WORK* st, PARTS* cbjim, NJS_TEXANIM* anim1, NJS_TEXLIST* tlist)',
        'static int fv_SpriteSet2D(RecvxInventoryShutterDraw *draw,const RecvxFilePart *cbjim,const RecvxInventoryMenuAtlas *anim1,const void *tlist)')
    new=new.replace('NJS_SPRITE spr2d;', 'FileSourceSprite spr2d;')
    new=new.replace('swork.statusflg','inventory_work.statusflg')
    new=new.replace('njDrawSprite2D(&spr2d, cbjim->anim, spr2d.p.z, atr1 | 0x20);',
        'if (!file_sprite_capture(draw,&spr2d,cbjim->anim,spr2d.p.z,atr1 | 0x20,&cbjim->col)) return 0;')
    new=new.rstrip()[:-1]+'    return 1;\n}'
    if re.search(r'\b(NJS_\w+|S_WORK|PARTS|swork|njDrawSprite2D)\b',new):raise ValueError('Unmapped SpriteSet2D dependency')
    bodies.append(new+'\n')
    ev.append({'function':'SpriteSet2D','source_file':'sub1.c','source_scope':'complete function',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'adaptation':'read-only original PARTS/atlas; native sprite semantic view; checked derived capture; original attributes/floor/angle/depth/ViewCnt; no GS packet or sampler parity claim'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='sub1.c:SpriteSet2D',tofile='file_view.inc:SpriteSet2D'))
    for name in ('ExtraGameItemInit','GameClearScore','AllRanking'):
        filename='sub1.c' if name=='ExtraGameItemInit' else 'ranking.c'
        old=extract(source('src/ps2/veronica/prog/'+filename),name)
        new='static '+old.replace(name+'(', 'fv_'+name+'(',1)
        new=new.replace('fv_ExtraGameItemInit()', 'fv_ExtraGameItemInit(void)')
        new=new.replace('S_WORK* st = &swork;', 'MonitorInventoryWork* st = &inventory_work;')
        new=new.replace('(unsigned int*)&getbulletmax','&recvx_source_getbulletmax')
        new=new.replace('(itemid << 16)','((unsigned)itemid << 16)')
        new=new.replace('sys->ply_id','(unsigned char)sys->ply_id')
        new=new.replace('bhCkFlg(sys->ev_flg, 75)','(sys->event_flags[2] & 0x00100000u)')
        if name in ('GameClearScore','AllRanking'):
            if name=='GameClearScore':
                new=re.sub(r'\btime\b','elapsed',new)
            new=new.replace('unsigned int ply_id;', 'unsigned int ply_id = 0;')
        if name=='GameClearScore':
            # Easy modes enter the same story scorer, but the US source
            # leaves ply_id indeterminate. Keep the original timescore selector
            # and use the story time boundaries for all three campaigns.
            if new.count("if (gm_mode == 0)")!=1:raise ValueError("story score mode drift")
            new=new.replace("if (gm_mode == 0)", "if ((unsigned)gm_mode < 3u)")
            key='    if ((elapsed >= cleartime[8 * ply_id][0])'
            if new.count(key)!=1:raise ValueError('GameClearScore row guard drift')
            new=new.replace(key,'    else { recvx_title_required("ranking.mode"); }\n'
                                '    if (ply_id >= 6u) recvx_title_required("ranking.player");\n'+key)
        if 'bhCkFlg' in new or '&swork' in new:raise ValueError(name)
        bodies.append(new+'\n')
        ev.append({'function':name,'source_file':filename,'source_scope':'complete function',
            'source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),
            'adaptation':'Live SYS, story time row for modes 0..2, Battle S_WORK, quantity table and high-bit-first event 75'})
        patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile=filename+':'+name,tofile='file_view.inc:'+name))
    # Complete New Game initializer shares the live SYS.itm and S_WORK pip.
    # All original mode branches/tables remain; host startup admission is separate.
    old=extract(sub,'AllItemInit')
    new=old.replace('void AllItemInit()', 'static void fv_AllItemInit(void)')
    new=new.replace('swork.pip','inventory_work.pip')
    # All four original count cells are positive literals in the same body.
    # Explicit unsigned bounds retain their comparisons without MSVC C4018.
    new=re.sub(r'i < (s?boxinit\[[01]\]\[0\])',r'i < (unsigned int)\1',new)
    bodies.append(new+'\n')
    ev.append({'function':'AllItemInit','source_file':'sub1.c','source_scope':'complete function',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'adaptation':'original complete local tables and ordered SYS.itm/ic_flg writes; live S_WORK pip alias; explicit C void signature; production profile admission remains separate'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='sub1.c:AllItemInit',tofile='file_view.inc:AllItemInit'))
    # Complete texture initializer and task root share live FV_WORK.
    # Host services retain real sparse palettes and existing native resources.
    old=extract(sub,'SbsTextureInit')
    new=old.replace('void SbsTextureInit()', 'static void fv_SbsTextureInit(void)')
    new=new.replace('PushPalletBuffer();','if (!file_sbs_push_palette()) return;')
    new=new.replace('swork.subtx_list.textures = swork.subtx;',
        'inventory_work.subtx_list.textures = inventory_work.subtx;')
    new=new.replace('swork.subtx_list.nbTexture = bhSetMemPvpTexture(&swork.subtx_list, sys->subtxp, 0);',
        'if (!file_sbs_bind_inventory()) return;')
    bodies.append(new+'\n')
    ev.append({'function':'SbsTextureInit','source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'adaptation':'complete initializer; checked sparse palette backup and existing resource publication; live FV_WORK.tex_flg'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='sub1.c:SbsTextureInit',tofile='file_view.inc:SbsTextureInit'))
    # Complete root owns entry, reinitialize, final close and drain predicates.
    # Services return at their original positions; accepted writes are retained.
    old=extract(sub,'ItemTaskCheck')
    new=old.replace('void ItemTaskCheck()', 'static int fv_ItemTaskCheck(uint32_t active_mode)')
    new=new.replace('S_WORK','MonitorInventoryWork').replace('swork','inventory_work')
    new=new.replace('st->scr','st->screen').replace('sys->st_flg','sys->state_flags')
    new=new.replace('*(int*)&sys->mn_md0','active_mode')
    replacements={
        'CallSystemSe(0, 3);':'file_sound(0, 3);\n        if (file_source_failure) return 0;',
        'bhStandPlayerMotion();':'if (!file_task_stand()) return 0;',
        'bhReleaseFreeMemory(st->ssp);':'if (!file_close_allocation()) return 0;',
        'sys->memp = st->subp;':'if (!file_task_reinitialize(st->subp)) return 0;',
        'sys->mpmd = 4;':'if (!file_task_map()) return 0;',
        'sys->memp = sys->sbs_sp;':'if (!file_task_rewind()) return 0;',
        'rom->mdl.texP != NULL':'inventory_room_backup != NULL',
        'bhCopyMainmem2Texmem(rom->mdl.texP);':'if (!file_task_room_textures()) return 0;',
        'Ps2_rendertex_initflag = 1;':'if (!file_task_render_target()) return 0;',
        'njClipZ(-1.1f, -20000.0f);':'if (!file_task_clip(-1.1f, -20000.0f)) return 0;',
        'njClipZ(-1.0f, -20000.0f);':'if (!file_task_clip(-1.0f, -20000.0f)) return 0;',
        'njClipZ(GameNear, GameFar);':'if (!file_task_clip(room_game_clip.near_z, room_game_clip.far_z)) return 0;',
        'bhChangeViewClip(sys->stg_no, sys->rom_no, sys->rcase, cam.evc_no);':'if (!file_task_event_clip(sys->stg_no, sys->rom_no, sys->rcase, cam.evc_no)) return 0;',
        'njSetFogColor(cam.fog_col);':'if (!file_task_fog(cam.fog_col)) return 0;',
        'njSetFogColor(sys->fog_col & 0xFFFFFF);':'if (!file_task_fog(sys->fog_color & 0xFFFFFF)) return 0;',
        'PopPalletBuffer();':'if (!file_task_pop_palette()) return 0;',
        'njControl3D(0);':'if (!file_task_control_retired()) return 0;',
        'sys->sp_flg = -1;':'sys->sp_flg = UINT32_MAX;',
    }
    for before,after in replacements.items():
        if new.count(before)!=1:raise ValueError('ItemTaskCheck service drift: '+before)
        new=new.replace(before,after)
    screen_calls={
        'njSetScreen(&st->screen);':'if (!file_task_screen(&st->screen)) return 0;',
        'njSetAspect(1.0f, 1.0f);':'if (!file_task_aspect(1.0f, 1.0f)) return 0;',
        'njSetAspect(BHD_ASPECT_X, BHD_ASPECT_Y);':'if (!file_task_aspect(BHD_ASPECT_X, BHD_ASPECT_Y)) return 0;',
    }
    for before,after in screen_calls.items():
        if new.count(before)!=(2 if before.startswith('njSetScreen') else 1):
            raise ValueError('ItemTaskCheck screen service drift')
        new=new.replace(before,after)
    new=new.replace('plp->wpnr_no','player_weapon').replace('plp->stflg','player_stflg')
    release='njReleaseTexture(&st->subtx_list);\n                \n                bhGarbageTexture(NULL, 0);'
    if new.count(release)!=1:raise ValueError('ItemTaskCheck drain pair drift')
    new=new.replace(release,'if (!file_task_release_menu()) return 0;')
    new=new[:new.rfind('}')]+ '    return 1;\n}'
    if re.search(r'\b(S_WORK|swork|plp|rom|GameNear|GameFar|Ps2_rendertex_initflag|bhStandPlayerMotion|bhReleaseFreeMemory|njReleaseTexture|bhGarbageTexture|njControl3D|njSetFogColor|PopPalletBuffer)\b',new):
        raise ValueError('Unmapped complete ItemTaskCheck dependency')
    bodies.append(new+'\n')
    ev.append({'function':'ItemTaskCheck','source_file':'sub1.c','source_scope':'complete function; checked required reinitialize/MAP/special services',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'adaptation':'live S_WORK/FV_WORK/SYS; single live SYS Monitor execution word; checked ordered services; native pre-backup cursor and retained texture list; release/garbage share checked GPU then source-list retirement/collection; partial writes retained',
        'replacements':list(replacements.items())+list(screen_calls.items())+[(release,'if (!file_task_release_menu()) return 0;')]})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='sub1.c:ItemTaskCheck',tofile='file_view.inc:ItemTaskCheck'))
    for n in names:
        old=extract(original,n);new=old
        for symbol in names:new=re.sub(r'\b'+symbol+r'\b','fv_'+symbol,new)
        new=new.replace('S_WORK','MonitorInventoryWork').replace('swork','inventory_work')
        if n=='ControlFileView':
            new=new.replace('FileViewMode[fvwork.mode_00]();',
                'FileViewMode[fvwork.mode_00]();\n    if (file_source_failure) return;')
        new=new.replace('sys->sb_id','player_interaction_item_id').replace('sys->st_flg','sys->state_flags').replace('sys->ev_flg','sys->event_flags')
        new=new.replace('sys->itm_partid','0u')
        if n in ('SelectFile','SelectTag'):
            # Original book transforms write the realized display pose directly.
            # Node indices are a call-local ABI view, never another pose owner.
            new=new.replace('void fv_'+n+'()', 'void fv_'+n+'(RecvxItemDisplayResource *r)')
            new=re.sub(r'^[ \t]*SITEM\* si;[^\n]*\n','',new,flags=re.M)
            new=new.replace('si = &sitem;', 'unsigned nodes[4];\n    if (!file_book_nodes(r,nodes)) return;')
            for depth in reversed(range(4)):
                chain='si->mdl.objP'+('->child'+'->sibling'*(depth-1) if depth else '')
                new=new.replace(chain+'->pos[','r->pose[nodes['+str(depth)+']].position[')
                new=new.replace(chain+'->ang[','r->pose[nodes['+str(depth)+']].angles[')
            if re.search(r'\b(SITEM|sitem|si)\b',new):raise ValueError('Unmapped FILE book pose: '+n)
        else:
            for callee in ('SelectFile','SelectTag'):
                new=new.replace('fv_'+callee+'();','fv_'+callee+'(pickup_display_resource);')
        new=new.replace('bhSetMessage(1, 152);','if (!file_set_message(152)) return;')
        page_draw='bhDispMessage(parts_22b->pos[0], 64.0f, -1.0f, 1, fv->bufnum, 0, 0);'
        if n=='PageScroll' and new.count(page_draw)!=1:
            raise ValueError('PageScroll message submission drift')
        new=new.replace(page_draw,'if (!file_draw_page(fv->bufnum,parts_22b->pos[0])) return;')
        new=new.replace('bhDispItemName(&mpos, title, 0, 0, -1.0f);','if (!file_draw_name((unsigned)title,mpos.x,mpos.y)) return;')
        new=new.replace('bhCkFlg(sys->event_flags,','file_check_flag(sys->event_flags,')
        new=new.replace('PlayPageCheck(fv->filenum)','PlayPageCheck()')
        new=new.replace('fv_PlayPageCheck(fv->filenum)','fv_PlayPageCheck()')
        new=new.replace('njReleaseTexture(&st->subtx_list);','if (!file_release_inventory()) return;')
        new=new.replace('njReleaseTexture(&fv->fstx_list);','if (!file_release_wallpaper()) return;')
        new=new.replace('bhGarbageTexture(tbuf, 256);','/* Native texture slots own retirement; no PS2 tbuf overlay. */')
        new=new.replace('fv->fstx_list.nbTexture = bhSetMemPvpTexture(&fv->fstx_list, fv->fsp, 0);','if (!file_bind_wallpaper(&fv->fstx_list)) return;')
        new=new.replace('njSetTexture(&fv->fstx_list);','/* File backend reads the accepted wallpaper owner. */')
        new=new.replace('njSetTexture(&st->subtx_list);','/* Inventory backend reads the restored owner. */')
        new=new.replace('st->subtx_list.nbTexture = 5;','st->subtx_list.nbTexture = 5;')
        new=new.replace('bhSetMemPvpTexture(&st->subtx_list, st->ssp, 0);','if (!file_bind_inventory()) return;')
        new=new.replace('wp = ItemSearch(145);','wp = file_find_item(145);\n        if (!wp) { file_source_failure = "FileExit01 manual owner required"; return; }')
        if n=='FileExit01':
            for before,after in (
                ('EraseItem(wp);','if (!file_erase_item(wp)) return;'),
                ('if (*itm == 0x910001)',
                 'if ((*itm & ~0x08000000u) == 0x910001u && file_manual_item_slot((unsigned)num))'),
                ('                *itm = 0;', '                if (!file_erase_manual((unsigned)num)) return;')):
                if new.count(before)!=1:raise ValueError('FileExit01 manual seam drift: '+before)
                new=new.replace(before,after)
        new=new.replace('NameChangeSet(st);','fv_NameChangeSet(st);')
        new=new.replace('CallSystemSe(0,','file_sound(0,')
        if n=='ReadFstx':
            new=new.replace('fv->rdsz = GetInsideFileSize(fv->part_id, num);',
                'fv->rdsz = file_read_size(num);\n        if (file_source_failure) return;')
            new=new.replace('fv->fsp = bhGetFreeMemory(fv->rdsz, 32);',
                'fv->fsp = file_read_allocate(0,fv->rdsz);\n            if (file_source_failure) return;')
            new=new.replace('RequestReadInsideFile(fv->part_id, num, fv->fsp);',
                'if (!file_read_request(0,num,fv->fsp)) return;')
            new=new.replace('sz = GetInsideFileSize(0u, 145);',
                'sz = file_read_size(145);\n            if (file_source_failure) return;')
            new=new.replace('st->ssp = bhGetFreeMemory(sz, 32);',
                'st->ssp = file_read_allocate(1,sz);\n            if (file_source_failure) return;')
            new=new.replace('RequestReadInsideFile(0u, 145, st->ssp);',
                'if (!file_read_request(1,145,st->ssp)) return;')
        new=new.replace('GetReadFileStatus()','file_read_status()')
        new=new.replace('sys->memp = st->sspb;', 'if (!file_restore_cursor(st->sspb)) return;')
        new=new.replace('parts_00b[num + 11].anim = menuanim[0][num];','parts_00b[num + 11].anim = (char)menuanim[0][num];')
        new=new.replace('st->sprflg = st->wn;', 'st->sprflg = (uint8_t)st->wn;')
        new=new.replace('parts_10b[15].anim = anim[st->sprflg][st->dflg];',
                        'parts_10b[15].anim = (char)anim[st->sprflg][st->dflg];')
        new=new.replace('unsigned int tagbak;', 'int tagbak;')
        new=new.replace('fv->bufnum = fv->page + 280;', 'fv->bufnum = (short)(fv->page + 280);')
        new=new.replace('fv->bufnum = (fv->page + 280) + fsheader[fv->filenum];', 'fv->bufnum = (short)((fv->page + 280) + fsheader[fv->filenum]);')
        new=new.replace('player_interaction_item_id = fv->filenum + 159;', 'player_interaction_item_id = (uint16_t)(fv->filenum + 159);')
        # Fallible reader services stop their original caller immediately.
        # Source-authored immediate returns already propagate the failure.
        checked_file_calls={
            'FileViewMain':{'fv_FileScrollSet':(1,1),'fv_PageScroll':(1,1)},
            'SelectFile':{'file_sound':(4,4)},
            'SelectTag':{'file_sound':(4,4)},
            'FileScrollSet':{'file_sound':(6,1)},
            'FileGetWait':{'file_sound':(1,1)},
            'ReadFstx':{'file_sound':(1,1)},
        }.get(n,{})
        for callee,(expected,insertions) in checked_file_calls.items():
            pattern=r'(?m)^([ \t]*)([^;\n]*\b'+callee+r'\([^;\n]*\);)([ \t]*)$'
            sites=list(re.finditer(pattern,new))
            if len(sites)!=expected:raise ValueError(n+' checked FILE source drift: '+callee)
            added=0
            for site in reversed(sites):
                if re.match(r'\s*return;',new[site.end():]):continue
                new=new[:site.end()]+'\n'+site[1]+'if (file_source_failure) return;'+new[site.end():]
                added+=1
            if added!=insertions:raise ValueError(n+' checked FILE return drift: '+callee)
        new=new.replace('NJS_POINT2','RecvxFilePoint2')
        new='static '+new
        bodies.append(new)
        ev.append({'function':n,'source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest()})
        if checked_file_calls:ev[-1]['checked_failure_calls']=checked_file_calls
        if n=='FileExit01':
            ev[-1]['adaptation']='Both manual routes keep the equipped record through ItemSort; Files scans original 192 words, ignores metadata and accepts ItemSort infinite flag; box erase stays in place.'
        if n=='ReadFstx':
            ev[-1]['adaptation']='complete allocation/request/wait flow; checked title spans and actual reads; decode/bind consumes completed bytes; synchronous next-tick observation; source same-call rewind borrow'
        if n=='PageScroll':
            ev[-1]['adaptation']='complete source scroll/waits; capture message and X at bhDispMessage call, before subsequent ReadFstx PARTS writes; no replay of an earlier submission'
        if n in ('SelectFile','SelectTag'):
            ev[-1]['adaptation']='complete source on live menu/FV_WORK and realized item139 pose; checked call-local hierarchy indices; no transform copyback'
        patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='fileview.c:'+n,tofile='file_view.inc:'+n))
    # WeaponSet is the complete source owner for main-menu equipment. Its
    # native seam exposes only live host fields; item tables and PARTS remain
    # source-backed. No handwritten weapon-number switch remains in that caller.
    weapon_old=extract(sub,'WeaponSet')
    weapon_new=weapon_old.replace('void WeaponSet(unsigned int wpncsr, unsigned int lt_c)',
        'void fv_WeaponSet(MonitorInventoryWork *st,unsigned int wpncsr,unsigned int lt_c,uint32_t *game_flags,unsigned int *event_flags,unsigned char *player_weapon_out,unsigned char *actor_mode,unsigned char modes[4])',1)
    weapon_new=weapon_new.replace('    S_WORK* st;        \n','').replace('    st = &swork;\n','')
    weapon_new=weapon_new.replace('plp->wpnr_no','*player_weapon_out').replace('plp->mode3','*actor_mode')
    weapon_new=weapon_new.replace('sys->gm_flg','*game_flags').replace('sys->ev_flg','event_flags')
    weapon_new=weapon_new.replace('swork.statusflg','st->statusflg')
    weapon_new=weapon_new.replace('*(int*)&sys->mn_mode0 = 3;','modes[0] = 3; modes[1] = modes[2] = modes[3] = 0;')
    weapon_new=weapon_new.replace('bhCrFlg(event_flags, 74);','file_clear_flag(event_flags, 74);').replace('bhStFlg(event_flags, 74);','file_set_flag(event_flags, 74);')
    weapon_new=weapon_new.replace('void fv_WeaponSet','static void fv_WeaponSet')
    bodies.append(weapon_new+'\n')
    ev.append({'function':'WeaponSet','source_sha256':hashlib.sha256(weapon_old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(weapon_new.encode()).hexdigest(),'adaptation':'live inventory, game/event flags, player weapon/mode and menu modes'})
    patch.extend(difflib.unified_diff(weapon_old.splitlines(True),weapon_new.splitlines(True),fromfile='sub1.c:WeaponSet',tofile='file_view.inc:WeaponSet'))
    init=extract(sub,'StatusInit')
    # Complete source helper plus contiguous pre-scalar PARTS block. Cursor
    # storage uses the live original parts_09b owner.
    # The reviewed upstream now inlines this loop in StatusInit. Keep the
    # contiguous source slice below authoritative instead of recreating a helper.
    start=init.index('    parts_09b->anim = 0;')
    end=init.index('    swork.statusflg &= 0xE014F0C0;',start)
    old=init[start:end].rstrip()
    replacements={
        'parts_09b->anim':'parts_09b[0].anim',
    }
    new=old
    for before,after in replacements.items():
        if new.count(before)!=1:raise ValueError('StatusInit prefix source drift: '+before)
        new=new.replace(before,after)
    prelude='static void fv_StatusPartsInit(void)\n{\n    RecvxFilePart *pb, *pbtmp;\n    short test;\n'
    body=prelude+new+'\n}'
    bodies.append(body+'\n')
    ev.append({'function':'StatusInit.parts-prefix','source_file':'sub1.c',
        'source_scope':'contiguous pre-scalar PARTS block only; not complete StatusInit',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':list(replacements.items()),
        'adaptation':'existing cursor/PARTS owners; original helper and FILE hide loop; retires shutter-only slice'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='sub1.c:StatusInit.parts-prefix',tofile='file_view.inc:StatusPartsInit'))
    # One contiguous source scalar/health block over the existing live owner.
    # Named slice only: the surrounding PARTS/Ninja/arena order remains partial.
    start=init.index('    swork.statusflg &= 0xE014F0C0;')
    end=init.index('    pb2 = *sprset;',start)
    old=init[start:end].rstrip()
    replacements={
        'swork.statusflg':'st->statusflg',
        'sys->itm[sys->ply_id * 16]':'sys->itm[(unsigned char)sys->ply_id * 16u]',
        'st->clip[0].x':'st->clip[0][0]', 'st->clip[0].y':'st->clip[0][1]',
        'st->clip[1].x':'st->clip[1][0]', 'st->clip[1].y':'st->clip[1][1]',
        'plp->hp':'current_hp', 'plp->stflg':'current_status',
        'st->hp':'st->previous_health', 'st->abc':'st->health',
    }
    new=old
    for before,after in replacements.items():
        if before not in new:raise ValueError('StatusInit work source drift: '+before)
        new=new.replace(before,after)
    if re.search(r'\b(swork|plp|sprset|S_WORK)\b',new):raise ValueError('Unmapped StatusInit work dependency')
    prelude='static void fv_StatusWorkInit(MonitorInventoryWork *st,int32_t current_hp,uint32_t current_status)\n{\n'
    body=prelude+new+'\n}'
    bodies.append(body+'\n')
    ev.append({'function':'StatusInit.work-init','source_file':'sub1.c',
        'source_scope':'contiguous status/scalar/pip/clip/health block only; not complete StatusInit',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':list(replacements.items()),
        'adaptation':'one live MonitorInventoryWork; HP/status inputs, explicit player index and point-array mapping'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='sub1.c:StatusInit.work-init',tofile='file_view.inc:StatusWorkInit'))
    # Named depth-call slice only; the complete initializer is not adopted.
    old=re.search(r'    njClipZ\([^;]+;',init).group()
    new=old
    bodies.append('static void fv_StatusDepthInit(void)\n{\n'+new+'\n}\n')
    ev.append({'function':'StatusInit.depth-profile','source_scope':'single original depth call only',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest()})
    for n in ('CenterPositionInit','StatusCancel','SpriteH','SpriteUV','NameChangeSet','WindowJyoutai','TrigerSet','ItemCommandErase'):
        old=extract(sub,n)
        new=old.replace(n,'fv_'+n).replace('S_WORK','MonitorInventoryWork').replace('swork','inventory_work')
        new=new.replace('CallSystemSe(', 'file_sound(')
        if n in ('SpriteH','SpriteUV'):new=checked_menu_sounds(new,n,1,1)
        new=new.replace('itemdata[st->itemid].type','item_type')
        new=new.replace('fv_TrigerSet(MonitorInventoryWork* st)', 'fv_TrigerSet(MonitorInventoryWork* st, unsigned item_type)')
        new=new.replace('bhCkFlg(sys->ev_flg, 74)', 'file_check_flag(sys->event_flags, 74)')
        if n=='TrigerSet':
            if new.count('st->itemid == 10')!=1:raise ValueError('TrigerSet weapon drift')
            new=new.replace('    if ((item_type & 0x1))',
                '    parts_06b[16].anim = 8; /* Restore Use after a bow menu. */\n    if ((item_type & 0x1))')
            new=new.replace('st->itemid == 10','fire_mode_item(st->itemid)')
            start=new.index('            if (file_check_flag(sys->event_flags, 74)')
            end=new.index('            }',new.index('parts_06b[17].anim = 11;',start))+13
            new=new[:start]+"""            if (st->itemid == 7u)
            {
                parts_06b[16].anim = fire_mode_tile(7u);
                parts_06b[17].anim = 8;
            }
            else
            {
                parts_06b[17].anim = fire_mode_tile(10u);
            }"""+new[end:]
        if n=='ItemCommandErase':
            new=new.replace('{\n', '{\n    (void)param; /* Unused source ABI parameter. */\n', 1)
        # PARTS.anim is a signed byte while the source animation table and
        # work fields are wider on the native host.  Keep the PS2 byte
        # assignment explicit so MSVC /W4 /WX does not reject the generated
        # source for an implicit narrowing conversion.
        new=new.replace('st->sprflg = st->wn;', 'st->sprflg = (uint8_t)st->wn;')
        new=new.replace('parts_10b[15].anim = anim[st->sprflg][st->dflg];',
                        'parts_10b[15].anim = (char)anim[st->sprflg][st->dflg];')
        new=new.replace('parts_00b[num + 11].anim = menuanim[0][num];','parts_00b[num + 11].anim = (char)menuanim[0][num];')
        new=new.replace('unsigned int tagbak;', 'int tagbak;')
        new=new.replace('fv->bufnum = fv->page + 280;', 'fv->bufnum = (short)(fv->page + 280);')
        new=new.replace('fv->bufnum = (fv->page + 280) + fsheader[fv->filenum];', 'fv->bufnum = (short)((fv->page + 280) + fsheader[fv->filenum]);')
        new=new.replace('player_interaction_item_id = fv->filenum + 159;', 'player_interaction_item_id = (uint16_t)(fv->filenum + 159);')
        new=new.replace('NJS_POINT2','RecvxFilePoint2')
        new='static '+new
        bodies.append(new)
        ev.append({'function':n,'source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest()})
        if n in ('SpriteH','SpriteUV'):ev[-1]['checked_failure_calls']={'file_sound':(1,1)}
        patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='sub1.c:'+n,tofile='file_view.inc:'+n))
    # Complete ordinary cursor caller over the existing S_WORK and shared
    # cursor PARTS. Only the texture width and source item type cross the ABI.
    for name in ('CursorInit','CursorMove'):
        old=extract(sub,name)
        new=old.replace('S_WORK','MonitorInventoryWork')
        new=new.replace('swork.statusflg','st->statusflg')
        new=new.replace('st->color00','st->cursor_brightness')
        new=new.replace('st->colorcount','st->cursor_colorcount')
        new=new.replace('st->colorflg','st->cursor_rising')
        if name=='CursorInit':
            overlay='((unsigned short*)&itemdata->type)[((st->pip[2] >> 16) & 0xFF) * 3]'
            if new.count(overlay)!=1: raise ValueError('CursorInit item type drift')
            new=new.replace(overlay,'item_type2')
            new=new.replace('void CursorInit(NJS_TEXANIM* disp_a00, PARTS* disp_b00, MonitorInventoryWork* st)',
                'static void fv_CursorInit(RecvxInventoryMenuAtlas *disp_a00, RecvxFilePart *disp_b00, MonitorInventoryWork* st, unsigned item_type2)')
        else:
            new=new.replace('void CursorMove(MonitorInventoryWork* st)',
                'static void fv_CursorMove(MonitorInventoryWork* st, RecvxFilePart *cursor, unsigned item_type2, uint32_t active_mode)')
            new=new.replace('CursorInit(testset[15], sprset[9], st);',
                'fv_CursorInit(parts_15, cursor, st, item_type2);')
            new=new.replace('parts_09b[1]','cursor[1]').replace('parts_09b->','cursor[0].')
            new=re.sub(r'\bsakai\b','st->sakai',new)
            new=new.replace('*(unsigned int*)&sys->mn_md0','active_mode')
            new=new.replace('StatusCancel(st);','fv_StatusCancel(st);')
            new=new.replace('CallSystemSe(', 'file_sound(')
            new=checked_menu_sounds(new,name,9,9)
            new=new.replace('st->itemid = (st->pip[st->listcsr_0] >> 16) & 0xFF;',
                'st->itemid = (uint16_t)((st->pip[st->listcsr_0] >> 16) & 0xFFu);')
        if re.search(r'\b(NJS_\w+|PARTS|testset|sprset|itemdata|swork)\b',new):
            raise ValueError('Unmapped ordinary cursor dependency: '+name)
        bodies.append(new+'\n')
        ev.append({'function':name,'source_file':'sub1.c','source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),'adaptation':'complete source caller; existing menu and shared cursor PARTS; explicit item type and active Monitor mode ABI; original PARTS/atlas; original sound/close services'})
        if name=='CursorMove':ev[-1]['checked_failure_calls']={'file_sound':(9,9)}
        patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='sub1.c:'+name,tofile='file_view.inc:'+name))
    # Adopt the whole original caller and Combi family on the live menu.
    # Timer/static locals are fields of its existing embedded animation work.
    item_source=source('src/ps2/veronica/prog/item.c')
    cmb_match=re.search(r'const short combidata\[410\]\s*=\s*(\{.*?\n\});',item_source,re.S)
    records=re.search(r'const ITEM_WORK itemdata\[156\]\s*=\s*(\{.*?\n\});',item_source,re.S)
    if not cmb_match or not records: raise ValueError('Combination source tables missing')
    rows=re.findall(r'\{\s*(-?\d+),\s*(-?\d+),\s*(-?\d+)\s*\}',records[1])
    if len(rows)!=156: raise ValueError('Combination item table drift')
    recipe_words=list(map(int,re.findall(r'-?\d+',cmb_match[1])))
    if len(recipe_words)!=410:raise ValueError('Combination recipe size drift')
    for _,offset,_ in rows:
        offset=int(offset)
        if offset<0:continue
        if offset>=410 or recipe_words[offset]<0 or offset+1+3*recipe_words[offset]>410:
            raise ValueError('Combination recipe range drift')
        for index in range(offset+1,offset+1+3*recipe_words[offset],3):
            match,result,selector=recipe_words[index:index+3]
            # item33 retains an authored -1 match sentinel; it cannot equal
            # the caller's unsigned item id. Never invent a replacement row.
            if not (-1<=match<156 and 0<=result<156 and 0<=(selector&255)<=11):
                raise ValueError('Combination recipe fields drift')
            if (selector&255)==6 and not (21<=match<=26 and 24<=result<=29):
                raise ValueError('Direct herb confirmation recipe scope drift')
    table_evidence.append({'declaration':'combidata[410]','sha256':hashlib.sha256(cmb_match[1].encode()).hexdigest()})
    table_evidence.append({'declaration':'itemdata[156].cmb','sha256':hashlib.sha256(records[1].encode()).hexdigest()})
    data+='static const int16_t fv_combidata[410] = '+cmb_match[1]+';\n'
    data+='static const int16_t fv_item_cmb[156] = {'+', '.join(row[1] for row in rows)+'};\n'
    for name in ('Combi_00','Combi_01','Combi_02','Combi_03','Combi_04','Combi_05','ItemCombination'):
        old=extract(sub,name)
        new=old.replace('S_WORK','MonitorInventoryWork')
        if name=='ItemCombination':
            new=new.replace('void ItemCombination(MonitorInventoryWork* st)',
                'static void fv_ItemCombination(MonitorInventoryWork* st)')
            for decl_ in ('static float mpt[2];','static unsigned char mct;','static unsigned char ok;','static unsigned char mct_00;'):
                if new.count(decl_)!=1: raise ValueError('Combination static owner drift: '+decl_)
                new=new.replace(decl_,'')
            for sym,field in (('mct_00','delay'),('mct','steps'),('mpt','delta'),('ok','result')):
                new=re.sub(r'\b'+sym+r'\b','st->combine_animation.'+field,new)
            new=new.replace('st->listcsr_1','st->combine_first_slot').replace('st->listcsr_3','st->combine_first_screen')
            new=re.sub(r'\bsakai\b','st->sakai',new)
            new=new.replace('st->color00','st->cursor_brightness').replace('st->colorcount','st->cursor_colorcount').replace('st->colorflg','st->cursor_rising')
            new=new.replace('itemdata[st->itemid].type','recvx_source_inventory_item_types[st->itemid]')
            new=re.sub(r'itemdata\[(itemid[12])\].cmb',r'fv_item_cmb[\1]',new)
            new=new.replace('WeaponSet(csrtest2, csrtest2);','if (!file_combination_weapon(st,csrtest2)) return;')
            new=new.replace('WeaponSet(csrtest1, csrtest1);','if (!file_combination_weapon(st,csrtest1)) return;')
            # Pinned selector6 recipes are herb mixes. Reuse direct Combi_03;
            # target confirm commits, source animation/count/retirement stay.
            herb_wait=re.search(r'        case 6:.*?(?=        case 7:)',new,re.S)
            if not herb_wait or herb_wait[0].count('bhSetMessage(1, 155);')!=1:
                raise ValueError('Herb confirmation source drift')
            if new.count('        case 9:')!=1:raise ValueError('Direct mix arm drift')
            new=new[:herb_wait.start()]+new[herb_wait.end():]
            new=new.replace('        case 9:','        case 6: /* Herb target confirmation is sufficient. */\n        case 9:',1)
            switch='        switch ((unsigned char)(&combidata[2])[st->cmbitm])'
            new=new.replace(switch,'        if (!file_combination_recipe(st)) return;\n'+switch)
        else:
            new=new.replace('unsigned char '+name+'(short ps, unsigned int* moto, unsigned int* aite)',
                'static unsigned char fv_'+name+'(MonitorInventoryWork* st, short ps, unsigned int* moto, unsigned int* aite)')
            new=new.replace('    MonitorInventoryWork* st;','').replace('    MonitorInventoryWork* st = &swork;','').replace('    st = &swork;','')
            if name=='Combi_05':new=new.replace('{\n','{\n    (void)ps; /* Original ABI parameter is unused. */\n',1)
            if name in ('Combi_01','Combi_04'):
                new=new.replace('{\n','{\n    (void)st; /* Source function only mutates its operands. */\n',1)
        new=new.replace('swork.','st->').replace('sys->st_flg','sys->state_flags').replace('sys->mes_sel','message_runtime.selection')
        new=new.replace('st->listcsr_1','st->combine_first_slot')
        new=new.replace('combidata','fv_combidata').replace('getbulletmax','recvx_source_getbulletmax')
        new=new.replace('(short*)&fv_combidata[num1]','&fv_combidata[num1]').replace('short* datP;','const short* datP;')
        new=new.replace('(unsigned int*)&recvx_source_getbulletmax','&recvx_source_getbulletmax')
        new=new.replace('tmp = *(unsigned short*)st->gb;','tmp = (uint16_t)*st->gb;')
        new=new.replace('CallSystemSe(', 'file_sound(')
        if name=='ItemCombination':new=checked_menu_sounds(new,name,13,7)
        new=re.sub(r'bhSetMessage\(1, (\d+)\);',r'if (!file_set_message(\1)) return 0;' if name!='ItemCombination' else r'if (!file_set_message(\1)) return;',new)
        if name=='ItemCombination':
            for comb in ('Combi_00','Combi_01','Combi_02','Combi_03','Combi_04','Combi_05'):
                new=re.sub(r'('+re.escape('st->combine_animation.result')+r' = )'+comb+r'\(st->cmbitm, (moto|aite), (moto|aite)\);',
                    r'if (!file_combination_operands(st,\2,\3,"'+comb+r'")) return;\n            \1fv_'+comb+r'(st,(short)st->cmbitm, \2, \3);\n            if (file_source_failure) return;',new)
        # Pack source 16-bit item/flag words without signed-int shift overflow.
        new=re.sub(r'\((itemid[123]|bullet2) << 16\)',r'((uint32_t)\1 << 16)',new)
        # Explicit PS2 narrowing; live x64 fields are semantic projections.
        variables={}
        for kind,narrow in (('unsigned short','uint16_t'),('unsigned char','uint8_t'),('short','int16_t')):
            for decl_ in re.findall(r'(?m)^    '+kind+r' ([^;]+);',new):
                for var in decl_.split(','):
                    var=var.strip()
                    if re.fullmatch(r'\w+',var):variables[var]=narrow
        if name=='ItemCombination':variables['st->itemid']='uint16_t'
        for var,kind in variables.items():
            new=re.sub(r'(?<![\w.>])'+re.escape(var)+r'\s+= ([^;\n]+);',lambda m:var+' = ('+kind+')('+m[1]+');',new)
        if name=='ItemCombination':
            if new.count('file_combination_operands(')!=11:
                raise ValueError('Complete combination dispatch drift')
            new=new.replace('st->cmbitm = num1;','st->cmbitm = (uint16_t)num1;')
        if new.count('{')!=new.count('}'):raise ValueError('Combination braces drift: '+name)
        if re.search(r'\b(S_WORK|swork|itemdata|combidata|getbulletmax|WeaponSet|bhSetMessage)\b|\bCombi_0[0-5]\s*\(',new):
            raise ValueError('Unmapped complete combination dependency: '+name)
        bodies.append(new+'\n')
        ev.append({'function':name,'source_file':'sub1.c','source_scope':'complete function','source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),'adaptation':'live menu/inventory; embedded source static locals; original shared cursor PARTS/atlas; checked message/sound/weapon and recipe bounds; explicit native narrowing'})
        if name=='ItemCombination':
            ev[-1]['checked_failure_calls']={'file_sound':(13,7)}
            ev[-1]['behavior_change']='Herb selector6 shares direct Combi_03 selector9 arm; target confirm commits, no message155; source animation and retirement retained'
        patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='sub1.c:'+name,tofile='file_view.inc:'+name))
    # Full CursorSet updates the live menu, without the isolated combine ABI.
    old=extract(sub,'CursorSet')
    new=old.replace('void CursorSet(S_WORK* st)',
        'static void fv_CursorSet(MonitorInventoryWork* st)')
    overlay='((unsigned short*)&itemdata->type)[((st->pip[st->listcsr_0] >> 16) & 0xFF) * 3]'
    if new.count(overlay)!=2:raise ValueError('Live CursorSet item type drift')
    new=new.replace(overlay,'recvx_source_inventory_item_types[(st->pip[st->listcsr_0] >> 16) & 0xFF]')
    new=new.replace('swork.statusflg','st->statusflg')
    new=new.replace('st->color00','st->cursor_brightness').replace('st->colorcount','st->cursor_colorcount').replace('st->colorflg','st->cursor_rising')
    new=new.replace('st->itemid = (st->pip[st->listcsr_0] >> 16) & 0xFF;',
        'st->itemid = (uint16_t)((st->pip[st->listcsr_0] >> 16) & 0xFFu);')
    new=new.replace('num1 = (num1 & 0xFFFE) & 0xFFFF;', 'num1 = (uint16_t)((num1 & 0xFFFEu) & 0xFFFFu);')
    if re.search(r'\b(S_WORK|swork|itemdata)\b',new):raise ValueError('Unmapped live CursorSet dependency')
    bodies.append(new+'\n')
    ev.append({'function':'CursorSet','source_file':'sub1.c','source_scope':'complete function','source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),'adaptation':'live menu/cursor fields; indexed item type instead of six-byte struct overlay; original shared mutable atlas15; explicit narrowing'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='sub1.c:CursorSet',tofile='file_view.inc:CursorSet'))
    old=extract(sub,'MainCommand')
    new=old.replace('void MainCommand(S_WORK* st)',
        'static void fv_MainCommand(MonitorInventoryWork* st)')
    new=new.replace('swork.statusflg','st->statusflg').replace('sys->st_flg','sys->state_flags')
    new=new.replace('CallSystemSe(', 'file_sound(')
    new=checked_menu_sounds(new,'MainCommand',6,6)
    new=new.replace('StatusCancel(st);','if (!file_main_close(st)) return;')
    new=new.replace('NameChangeSet(st);','fv_NameChangeSet(st);')
    new=new.replace('bhSetMessage(1, message);','if (!file_set_message((unsigned)message)) return;')
    request='                    sitem.mw.rdid = 139;\n                    sitem.mw.flg |= 0x1;'
    if new.count(request)!=1: raise ValueError('MainCommand FILE request drift')
    new=new.replace(request,'                    if (!file_main_request()) return;')
    for row in ('st->number','0'):
        new=new.replace('parts_00b[num + 11].anim = menuanim['+row+'][num];',
                        'parts_00b[num + 11].anim = (char)menuanim['+row+'][num];')
    if re.search(r'\b(S_WORK|swork|sitem|bhSetMessage|StatusCancel|NameChangeSet)\b',new):
        raise ValueError('Unmapped MainCommand dependency')
    bodies.append(new+'\n')
    ev.append({'function':'MainCommand','source_file':'sub1.c','source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),'adaptation':'complete caller; existing menu/FV/PARTS state; checked close, message, sound and item139 request services'})
    ev[-1]['checked_failure_calls']={'file_sound':(6,6)}
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='sub1.c:MainCommand',tofile='file_view.inc:MainCommand'))
    # Contiguous StatusInit PARTS initialization and all-group visibility.
    # The 14 source sprset groups share these generated PARTS owners; group12
    # is sentinel-first empty storage, retained to preserve source indexing.
    start=init.index('    pb2 = *sprset;')
    end=init.index('    swork.flgchk &= 0x3F;',start)
    old=init[start:end].rstrip()
    replacements={
        'pb2 = *sprset;':'pb2 = parts_00b;',
        'pb = sprset[10];':'pb = parts_10b;',
        'pb->anim = num1;':'pb->anim = (char)num1;',
        'pb[0].anim = test;':'pb[0].anim = (char)test;',
        'pb[1].anim = test + 4;':'pb[1].anim = (char)(test + 4);',
        'pb[2].anim = test + 8;':'pb[2].anim = (char)(test + 8);',
        'pb[3].anim = test + 12;':'pb[3].anim = (char)(test + 12);',
        'pb[4].anim = test + 16;':'pb[4].anim = (char)(test + 16);',
        'pb = sprset[num1];':'pb = fv_status_sprset[num1];',
    }
    new=old
    for before,after in replacements.items():
        expected=2 if before=='pb2 = *sprset;' else 1
        if new.count(before)!=expected:raise ValueError('StatusInit menu PARTS source drift: '+before)
        new=new.replace(before,after)
    body='static void fv_StatusPartsMenuInit(void)\n{\n    RecvxFilePart *pb,*pb2;\n    static RecvxFilePart *const fv_status_sprset[14]={parts_00b,parts_01b,parts_02b,parts_03b,parts_04b,parts_05b,parts_06b,parts_07b,parts_08b,parts_09b,parts_10b,parts_11b,parts_12b,parts_14b};\n    unsigned num1;\n    short test;\n'+new+'\n}'
    bodies.append(body+'\n')
    ev.append({'function':'StatusInit.menu-visibility','source_file':'sub1.c',
        'source_scope':'contiguous StatusInit sprset labels plus all-group visibility loop; fog/resource/Ninja/tail remain separate',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':list(replacements.items()),
        'adaptation':'all 14 source sprset groups mapped to live PARTS owners; source player selection and anim sentinel loop preserved; group12 sentinel-first empty table retained; no duplicate PARTS'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile='sub1.c:StatusInit.menu-visibility',tofile='file_view.inc:StatusPartsMenuInit'))
    # The original pointer-free pulse object is the menu's authoritative state.
    pulse_header=source('include/ps2/veronica/prog/sub1.h')
    pulse_type=re.search(r'typedef struct PULSE_WORK\s*\{.*?\} PULSE_WORK;',pulse_header,re.S)
    if not pulse_type:raise ValueError('Missing source pulse work')
    pulse_host=pulse_type[0].replace('PULSE_WORK','RecvxPulseWork').replace('NJS_POINT2','RecvxFilePoint2').replace('NJS_COLOR','RecvxFilePackedColor')
    table_evidence.append({'declaration':'PULSE_WORK','sha256':hashlib.sha256(pulse_type[0].encode()).hexdigest()})
    pulse_init=extract(sub,'PulseInit')
    panel_table=re.search(r'    float panelpos\[5\]\[5\] =\s*\{.*?    \};',pulse_init,re.S)
    if not panel_table:raise ValueError('Missing source pulse targets')
    data+=panel_table[0].replace('    float panelpos','static const float fv_pulse_panelpos')+'\n'
    table_evidence.append({'declaration':'PulseInit.panelpos[5][5]','sha256':hashlib.sha256(panel_table[0].encode()).hexdigest()})
    pulse_names=('PulseInit','PulseFadeAnim','PulseAnim','PulseHealAnim','PulsePoisonHealAnim','Pulse00','PulseMain')
    for name in pulse_names:
        args='MonitorInventoryWork *st'
        if name in ('PulseHealAnim','PulsePoisonHealAnim','Pulse00'):args+=',RecvxFilePoint2 *pos,RecvxFilePackedColor *texuv'
        decl+='static void fv_'+name+'('+args+');\n'
    for name in pulse_names:
        old=extract(sub,name)
        new=old.replace('PULSE_WORK','RecvxPulseWork').replace('NJS_POINT2','RecvxFilePoint2').replace('NJS_COLOR','RecvxFilePackedColor').replace('NJS_TEXTUREH_VTX','RecvxInventoryPulseVertex')
        new=re.sub(r'void '+name+r'\([^)]*\)', 'static void fv_'+name+'(MonitorInventoryWork *st'+(',RecvxFilePoint2 *pos,RecvxFilePackedColor *texuv' if name in ('PulseHealAnim','PulsePoisonHealAnim','Pulse00') else '')+')',new,count=1)
        new=new.replace('    S_WORK* st;','').replace('    S_WORK* st = &swork;','').replace('    st = &swork;','')
        if name=='PulseInit':
            new=new.replace(panel_table[0],'').replace('panelpos[','fv_pulse_panelpos[')
            # NJS_COLOR's all-one packed word is unsigned on the host too.
            new=new.replace('.color = -1;', '.color = UINT32_MAX;')
        new=new.replace('&pulsework','&st->pulse_work').replace('pulsework.','st->pulse_work.').replace('swork.statusflg','st->statusflg').replace('st->hp','st->previous_health')
        for callee in pulse_names:
            new=new.replace(callee+'();','fv_'+callee+'(st);')
            new=new.replace(callee+'(st);','fv_'+callee+'(st);') if callee=='PulseAnim' else new
            new=new.replace(callee+'(&pos, &uv);','fv_'+callee+'(st,&pos,&uv);\n            if (file_source_failure) return;')
        new=new.replace('fv_fv_PulseAnim','fv_PulseAnim')
        if name in ('PulseHealAnim','PulsePoisonHealAnim'):
            new=new.replace('{\n','{\n    (void)texuv; /* Original parameter is not read. */\n',1)
        new=re.sub(r'(poly\[\d\])\.bcol',r'\1.base_color',new)
        new=re.sub(r'(poly\[\d\])\.ocol',r'\1.offset_color',new)
        new=new.replace('njDrawTextureH(poly, 4, 200004, 1);','if (!file_pulse_texture(st,poly,4,200004,1)) return;')
        new=new.replace('DrawPoly2D(p, col, uv_, -23.0f, 0x60, 0);','if (!file_pulse_backing(st,p,col,-23.0f,0x60u,0)) return;')
        if name=='PulseMain':
            new=new.replace('    RecvxFilePackedColor col[4], uv_[4];','    RecvxFilePackedColor col[4];')
            # Existing presentation applies center2 once to panel-local frames.
            new=new.replace(' + cen_pos[2][0]','').replace(' + cen_pos[2][1]','')
        if name=='PulseFadeAnim':
            new=new.replace('fa00[i] << 24','(uint32_t)fa00[i] << 24').replace('fa01[i] << 24','(uint32_t)fa01[i] << 24')
            new=new.replace('= pw->col00[i].color >> 24;','= (short)(pw->col00[i].color >> 24);').replace('= pw->col01[i].color >> 24;','= (short)(pw->col01[i].color >> 24);')
        # Original float targets are integral panel coordinates in [0,216].
        new=re.sub(r'(pw->uv_0[01]\[\d\]\.tex\.u = )(pw->pos_02\[\d\]\.x);',r'\1(uint16_t)\2;',new)
        if re.search(r'\b(PULSE_WORK|S_WORK|swork|pulsework|NJS_POINT2|NJS_COLOR|NJS_TEXTUREH_VTX|njDrawTextureH|DrawPoly2D)\b',new):raise ValueError('Unmapped live pulse '+name)
        bodies.append(new+'\n')
        ev.append({'function':name,'source_file':'sub1.c','source_scope':'complete function','source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),'adaptation':'live source PULSE_WORK/menu; checked derived draw capture; panel-local coordinates with existing presenter center; explicit narrow and unsigned alpha shifts'})
        patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='sub1.c:'+name,tofile='file_view.inc:live-'+name))
    # Complete menu visual controllers write their existing production owners.
    for name in ('BgColorInit','BGFadeIn','BGFadeOut','KazariAnim','MultiWindowBack'):
        old=extract(sub,name)
        new=old.replace('void '+name+'()', 'static void fv_'+name+'('+('void' if name=='BgColorInit' else 'MonitorInventoryWork *st')+')')
        new=new.replace('swork.statusflg','st->statusflg')
        if name=='KazariAnim':
            new=new.replace('.color = -1;', '.color = UINT32_MAX;')
            declaration='    static unsigned short flg00, flg01, flg03;'
            if new.count(declaration)!=1:raise ValueError('KazariAnim counter declaration drift')
            new=new.replace(declaration,'    short u_k, v_k; /* Original globals are only read by this body. */')
            for original_field,live_field in (('flg00','tick'),('flg01','frame'),('flg03','cycle')):
                new=re.sub(r'\b'+original_field+r'\b','st->decoration.'+live_field,new)
            new=new.replace('NJS_POINT2','RecvxFilePoint2').replace('NJS_COLOR','RecvxFilePackedColor')
            new=new.replace(' + cen_pos[2][0]','').replace(' + cen_pos[2][1]','')
            new=new.replace('DrawPoly2D(p, col, uv, -21.0f, 0x80000060, 2);',
                'if (!file_decoration_poly(st,p,col,uv,-21.0f,0x80000060u,2)) return;')
            new=new.replace('uv[0].tex.u = u_k;', 'uv[0].tex.u = (uint16_t)u_k;')
            new=new.replace('uv[0].tex.v = v_k + (flg02 * 2);','uv[0].tex.v = (uint16_t)(v_k + (flg02 * 2));')
            new=re.sub(r'(uv\[\d\]\.tex\.[uv] = )(uv\[\d\]\.tex\.[uv] \+ \d+);',r'\1(uint16_t)(\2);',new)
        if name=='MultiWindowBack':
            new=new.replace('static void fv_MultiWindowBack(MonitorInventoryWork *st)',
                'static int fv_MultiWindowBack(const MonitorInventoryWork *st,RecvxInventoryPulseDraw *draw)')
            new=new.replace('NJS_POINT2','RecvxFilePoint2').replace('NJS_COLOR','RecvxFilePackedColor')
            new=new.replace('col[4], uv[4]','col[4]')
            new=new.replace(' + cen_pos[2][0]','').replace(' + cen_pos[2][1]','')
            new=new.replace('DrawPoly2D(p, col, uv, -31.0f, 0x60, 0);',
                'return file_window_poly(draw,p,col,-31.0f,0x60u,0);')
        if re.search(r'\b(swork|NJS_POINT2|NJS_COLOR|DrawPoly2D|flg00|flg01|flg03)\b',new):raise ValueError('Unmapped menu visual '+name)
        bodies.append(new+'\n')
        ev.append({'function':name,'source_file':'sub1.c','source_scope':'complete function','source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),'adaptation':'live parts07 RGB and existing menu counters; checked derived decoration capture; panel-local positions; explicit UV narrowing'})
        patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='sub1.c:'+name,tofile='file_view.inc:live-'+name))
    # Complete USE family runs on the live menu/SYS/player owners. The older
    # isolated context API remains for comparison callers only.
    cure=re.search(r'const unsigned char curedata\[10\]\s*=\s*\{.*?\};',source('src/ps2/veronica/prog/item.c'),re.S)
    if not cure:raise ValueError('Missing USE cure table')
    data+='static '+cure[0].replace('curedata','fv_curedata')+'\n'
    table_evidence.append({'declaration':'const unsigned char curedata[10]','sha256':hashlib.sha256(cure[0].encode()).hexdigest()})
    for name in ('Use_00','Use_01','Use_02','Use_04','Use_05','ItemUse'):
        old=extract(sub,name)
        new=old.replace('S_WORK','MonitorInventoryWork')
        new=re.sub(r'\b'+name+r'\b','fv_'+name,new)
        new='static '+new
        new=new.replace('swork.statusflg','st->statusflg').replace('sys->st_flg','sys->state_flags')
        new=new.replace('sys->sb_id','player_interaction_item_id').replace('plp->hp','player_hp').replace('plp->stflg','player_stflg')
        new=new.replace('st->abc','st->health').replace('st->hp','st->previous_health')
        new=new.replace('itemdata[itemid].type','recvx_source_inventory_item_types[itemid]')
        new=new.replace('curedata[','fv_curedata[')
        new=re.sub(r'bhSetMessage\(1, (\d+)\);',r'if (!file_set_message(\1)) return 0;',new)
        new=new.replace('StatusCancel(st);','if (!file_use_close(st)) return 0;')
        new=new.replace('    ATR_WORK* evit;', '    const uint8_t *evit;')
        new=new.replace('        evit = &rom->flrp[sys->flr_idx];','        evit = file_use_floor();\n        if (!evit) return 0;')
        for index in range(4):new=new.replace('evit->prm'+str(index),'evit['+str(index)+']')
        if name=='Use_00':
            new=new.replace('fv_Use_00(MonitorInventoryWork* st)', 'fv_Use_00(MonitorInventoryWork* st, int return_required)')
            new=new.replace('    PULSE_WORK* pw;','').replace('    pw = &pulsework;','')
            new=new.replace('unsigned char herbuse;', 'unsigned char herbuse = 0;\n    int return_valid = 0;')
            new=new.replace('herbuse = 1;', 'herbuse = 1; return_valid = 1;')
            new=new.replace('sys->spray_ct++;','file_use_spray_increment();')
            new=new.replace('PulseInit();','if (!file_use_pulse_init(st)) return 0;')
            new=new.replace('pw->pulseflg','st->pulse_work.pulseflg')
            new=new.replace('return herbuse;', 'if (!return_valid) { if (return_required) file_source_failure="Use_00 defined return required"; return 0; }\n    return herbuse;')
            new=new.replace('itemid = player_interaction_item_id - 20;', 'itemid = (uint8_t)(player_interaction_item_id - 20u);')
        if name in ('Use_02','Use_04'):
            new=new.replace('fv_'+name+'()', 'fv_'+name+'(MonitorInventoryWork *st)')
            if name=='Use_04':new=new.replace('{\n','{\n    (void)st;\n',1)
        if name=='ItemUse':
            new=new.replace('bullet = st->pip[st->listcsr_0];','bullet = (uint16_t)st->pip[st->listcsr_0];')
            for callee in ('Use_00','Use_01','Use_02','Use_04','Use_05'):
                new=new.replace('ok = '+callee+'(st);','ok = fv_'+callee+'(st);\n        if (file_source_failure) return 0;')
            new=new.replace('fv_Use_00(st);','fv_Use_00(st,1);')
            new=new.replace('(st->itemid << 16) | bullet','((uint32_t)st->itemid << 16) | bullet')
            new=new.replace('return useon;', 'return (uint8_t)useon;')
        code=re.sub(r'"(?:\\.|[^"\\])*"','""',new)
        if re.search(r'\b(S_WORK|PULSE_WORK|swork|pulsework|sys->sb_id|plp|ATR_WORK|rom|itemdata|curedata|PulseInit|StatusCancel|bhSetMessage|Use_00|Use_01|Use_02|Use_04|Use_05)\b',code):raise ValueError('Unmapped live USE dependency '+name)
        bodies.append(new+'\n')
        ev.append({'function':name,'source_file':'sub1.c','source_scope':'complete function','source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),'adaptation':'live menu/SYS/player; checked source-time floor/message/close/PulseInit services; explicit narrow/wrap and undefined-return rejection after partial writes'})
        patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='sub1.c:'+name,tofile='file_view.inc:live-'+name))
    # Complete pickup caller shares the live USE/weapon/message/close owners.
    old=extract(sub,'GetItem')
    new=old.replace('void GetItem(S_WORK* st)', 'static void fv_GetItem(MonitorInventoryWork* st)')
    new=new.replace('swork.statusflg','st->statusflg').replace('sys->st_flg','sys->state_flags')
    new=new.replace('sys->sb_id','player_interaction_item_id').replace('sys->mes_sel','message_runtime.selection')
    new=new.replace('plp->mode3','player_actor.mode[3]').replace('plp->wpnr_no','player_weapon')
    new=new.replace('*(int*)&sys->mn_mode0 = 3;', 'if (!monitor_queue_publish(3u, \"queue.get-item\")) { file_source_failure = monitor_failure; return; }')
    new=new.replace('getbulletmax','recvx_source_getbulletmax').replace('(unsigned int*)&recvx_source_getbulletmax','&recvx_source_getbulletmax')
    new=re.sub(r'itemdata\[([^\]]+)\]\.type',r'recvx_source_inventory_item_types[\1]',new)
    new=re.sub(r'bhSetMessage\(1, (\d+)\);',r'if (!file_set_message(\1)) return;',new)
    new=new.replace('StatusCancel(st);','if (!file_use_close(st)) return;')
    new=new.replace('Use_00(st);','if (!file_pickup_heal(st)) return;\n                (void)fv_Use_00(st,0);\n                if (file_source_failure) return;')
    new=new.replace('WeaponSet(amari + 1, amari + 1);','if (!file_pickup_weapon(st,(unsigned)amari+1u)) return;')
    new=new.replace('CallSystemSe(0, 3);','file_sound(0,3);\n            if (file_source_failure) return;')
    # Check source dereferences, not a copied prospective gameplay state.
    new=new.replace('            itemid1 = (st->pip[num1 + 2]',
        '            if (!file_pickup_slot(st,(unsigned)num1+2u)) return;\n            itemid1 = (st->pip[num1 + 2]',1)
    new=new.replace('            itemid1 = (st->pip[amari + 1]',
        '            if (!file_pickup_slot(st,(unsigned)amari+1u)) return;\n            itemid1 = (st->pip[amari + 1]',1)
    new=new.replace('                    itemid2 = (st->pip[*st->pip]',
        '                    if (!file_pickup_slot(st,*st->pip)) return;\n                    itemid2 = (st->pip[*st->pip]',1)
    new=new.replace('            else if ((num2 == max) || (itemid1 == 0)) \n            {',
        '            else if ((num2 == max) || (itemid1 == 0)) \n            {\n                if (!file_pickup_insert(st,amari,itemid1,max)) return;')
    special='    else if (((sys->cb_flg & 0x800)) && (!(st->statusflg & 0x100)) && ((sys->cb_flg & 0x1000000))) \n    {'
    if special not in new:raise ValueError('GetItem fixed-slot guard drift')
    new=new.replace(special,special+'\n        if (!file_pickup_special(st)) return;')
    # Protect the two separate assignments in the for initializer from regex.
    loop='num1 = 0, num2 = max;'
    if new.count(loop)!=1:raise ValueError('GetItem initializer drift')
    new=new.replace(loop,'GETITEM_FOR_INIT;')
    for variable in ('bullet1','amari','num1','num2'):
        new=re.sub(r'\b'+variable+r'(\s*=\s*)([^;\n]+);',lambda m:variable+' = (uint16_t)('+m[2]+');',new)
    new=new.replace('GETITEM_FOR_INIT;',loop)
    new=re.sub(r'bullet1 \+= ([^;\n]+);',r'bullet1 = (uint16_t)(bullet1 + \1);',new)
    new=new.replace('num2 -= 2;', 'num2 = (uint16_t)(num2 - 2u);')
    new=new.replace('(player_interaction_item_id << 16)','((uint32_t)player_interaction_item_id << 16)')
    new=new.replace('st->pip[amari + 1] = ((uint32_t)player_interaction_item_id << 16)',
                    'st->pip[amari + 1] = ((axe_pickup && player_interaction_item_id==8u ? RECVX_AXE_TYPE : (uint32_t)player_interaction_item_id) << 16)')
    if re.search(r'\b(S_WORK|swork|sys->sb_id|plp|itemdata|getbulletmax|Use_00|WeaponSet|bhSetMessage|StatusCancel|CallSystemSe)\b',new):raise ValueError('Unmapped live GetItem dependency')
    if new.count('file_pickup_slot(')!=3 or new.count('file_pickup_insert(')!=1:raise ValueError('GetItem source access guard drift')
    bodies.append(new+'\n')
    ev.append({'function':'GetItem','source_file':'sub1.c','source_scope':'complete function','source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),'adaptation':'live menu/SYS/player; source-time checked services/scans/insertion; same Use_00 with discarded return; explicit ushort narrowing'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='sub1.c:GetItem',tofile='file_view.inc:live-GetItem'))
    # Full ItemCommand replaces decision/input/entry/highlight slices.
    old=extract(sub,'ItemCommand')
    new=old.replace('void ItemCommand(S_WORK* st)', 'static void fv_ItemCommand(MonitorInventoryWork* st)')
    new=new.replace('    unsigned char x;', '    int use_result;\n    unsigned char x;')
    new=new.replace('itemdata[st->itemid].type','recvx_source_inventory_item_types[st->itemid]')
    new=new.replace('TrigerSet(st);','fv_TrigerSet(st,recvx_source_inventory_item_types[st->itemid]);')
    new=new.replace('NameChangeSet(st);','fv_NameChangeSet(st);')
    new=new.replace('swork.statusflg','st->statusflg').replace('sys->st_flg','sys->state_flags')
    new=new.replace('*(int*)&sys->mn_md0','active_mode')
    new=new.replace('void fv_ItemCommand(MonitorInventoryWork* st)', 'void fv_ItemCommand(MonitorInventoryWork* st, uint32_t active_mode)')
    new=new.replace('WeaponSet(st->listcsr_0, st->listcsr_0);','if (!file_combination_weapon(st,st->listcsr_0)) return;')
    new=re.sub(r'(?m)^([ \t]*)switch \(ItemUse\(st\)\)',lambda m:m[1]+'use_result=file_command_use(st);\n'+m[1]+'if (file_source_failure) return;\n'+m[1]+'switch (use_result)',new)
    new=new.replace('ItemCombination(st);','if (!monitor_inventory_combination_tick()) {file_source_failure=monitor_failure?monitor_failure:"ItemCommand combination owner required"; return;}')
    new=new.replace('dispitem = itemidtbl[itemflg[(unsigned short)dsptbl[st->itemid].hide][6]];',
        'if (!file_command_display_id(st,&dispitem)) return;')
    new=new.replace('dispitem = *(unsigned short*)&st->itemid;', 'dispitem = st->itemid;')
    manual='                        sitem.mw.rdid = 139;\n                        \n                        sitem.mw.flg |= 0x1;'
    if new.count(manual)!=1:raise ValueError('ItemCommand manual request drift')
    new=new.replace(manual,'                        if (!file_command_request(st,139)) return;')
    start=new.index('                        sitem.mw.rdid = dispitem;')
    end=new.index('                        st->mode = 8;',start)
    new=new[:start]+'                        if (!file_command_request(st,dispitem)) return;\n                        \n'+new[end:]
    new=new.replace('bhCkFlg(sys->ev_flg, 74)', 'file_check_flag(sys->event_flags, 74)')
    if (new.count('st->itemid != 10'),new.count('st->itemid == 10'),new.count('switch (st->maincsr)'))!=(1,2,1):
        raise ValueError('ItemCommand fire mode rows drift')
    new=new.replace('st->itemid != 10','!fire_mode_item(st->itemid)').replace('st->itemid == 10','fire_mode_item(st->itemid)')
    new=new.replace('switch (st->maincsr)','switch (file_command_index(st))')
    start=new.index('                        if (file_check_flag(sys->event_flags, 74)')
    end=new.index('                        break;',start)
    if new[start:end].count('Flg(sys->ev_flg, 74);')!=2:raise ValueError('ItemCommand fire mode flags drift')
    new=new[:start]+"""                        fire_mode_toggle(st->itemid);
                        parts_06b[13u + st->maincsr].anim = fire_mode_tile(st->itemid);
"""+new[end:]
    new=re.sub(r'(?m)^([ \t]*)CallSystemSe\(([^;]+)\);',lambda m:m[1]+'file_sound('+m[2]+');\n'+m[1]+'if (file_source_failure) return;',new)
    if new.count('file_command_use(')!=2 or re.search(r'\b(S_WORK|swork|sitem|itemdata|itemidtbl|itemflg|dsptbl|ItemUse|WeaponSet|ItemCombination|CallSystemSe|bhCkFlg|bhStFlg|bhCrFlg)\b',new):raise ValueError('Unmapped full ItemCommand dependency')
    bodies.append(new+'\n')
    ev.append({'function':'ItemCommand','source_file':'sub1.c','source_scope':'complete function','source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),'adaptation':'live menu/PARTS; checked ItemUse return bridge and model request/id services; existing complete combination/weapon; active Monitor ABI; bow row 4 and handgun row 5 share fire mode helpers'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='sub1.c:ItemCommand',tofile='file_view.inc:ItemCommand'))
    # Complete contiguous StatusInit tail after persistent Ninja setup.
    # Earlier visibility/Ninja/arena initialization remains explicitly partial.
    start=init.index('    parts_10b[15].anim = 5;')
    old=init[start:init.rfind('}')].rstrip()
    replacements={'PulseInit();':'if (!file_use_pulse_init(st)) return 0;'}
    new=old
    for before,after in replacements.items():
        if new.count(before)!=1:raise ValueError('StatusInit tail source drift: '+before)
        new=new.replace(before,after)
    body='static int fv_StatusInitTail(MonitorInventoryWork *st)\n{\n    RecvxFilePart *pb;\n    unsigned num1;\n'+new+'\n    return 1;\n}'
    bodies.append(body+'\n')
    ev.append({'function':'StatusInit.tail','source_file':'sub1.c',
        'source_scope':'complete contiguous post-Ninja tail only; not complete StatusInit',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':list(replacements.items()),
        'adaptation':'existing parts10b/06b, checked live PulseInit, borrowed SYS.itm slices64/192/224; source order/partial writes retained; no private box storage'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile='sub1.c:StatusInit.tail',tofile='file_view.inc:StatusInitTail'))
    # Contiguous resource transition between menu visibility and Ninja setup.
    # Allocation remains the existing checked title-arena service.
    start=init.index('    swork.flgchk &= 0x3F;')
    stop=init.index('    njControl3D(0x900);',start)
    old=init[start:stop].rstrip()
    arena_start=old.index('    if (!(swork.statusflg & 0x200))')
    arena_stop=old.index('    num1 = 0;',arena_start)
    replacements={
        old[arena_start:arena_stop]:'    if (!item_load_initialize()) {file_source_failure=monitor_failure;return 0;}\n    \n',
        'njSetTexture(&st->subtx_list);':'if (!file_status_bind_inventory()) return 0;',
        'swork.flgchk &=':'st->flgchk &=',
        'st->itemid = (st->pip[st->listcsr_0] >> 16) & 0xFF;':'st->itemid = (uint16_t)((st->pip[st->listcsr_0] >> 16) & 0xFF);',
    }
    new=old
    for before,after in replacements.items():
        expected=2 if before=='swork.flgchk &=' else 1
        if new.count(before)!=expected:raise ValueError('StatusInit resource block source drift: '+before)
        new=new.replace(before,after)
    body='static int fv_StatusResourceInit(MonitorInventoryWork *st)\n{\n    RecvxFilePart *pb;\n    unsigned num1;\n'+new+'\n    return 1;\n}'
    bodies.append(body+'\n')
    ev.append({'function':'StatusInit.resource-block','source_file':'sub1.c',
        'source_scope':'contiguous flgchk/texture/itemid/arena/side-PARTS block; checked original arena service; not full StatusInit',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':list(replacements.items()),
        'adaptation':'existing menu/texture owner; checked original arena helper via item_load_initialize; explicit bounded itemid narrowing; original check2/return40 gate and partial writes; source centers restored; no additional storage'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile='sub1.c:StatusInit.resource-block',tofile='file_view.inc:StatusResourceInit'))
    # Keep the source interval between the resource block and the post-Ninja
    # tail visible in the manifest. It is intentionally not generated as a
    # setter: SITEM.mw.flg and the process-wide Ninja writers require a shared
    # owner with Map/effect writers, strip/material/VU consumers, and retirement.
    ninja_start=init.index('    sitem.mw.flg = 0;')
    ninja_end=init.index('    parts_10b[15].anim = 5;',ninja_start)
    ninja_gap=init[ninja_start:ninja_end].rstrip()
    ev.append({'function':'StatusInit.ninja-gap','source_file':'sub1.c',
        'source_scope':'contiguous SITEM flag plus Control3D/ConstantAttr writers; required gap, not generated production code',
        'source_sha256':hashlib.sha256(ninja_gap.encode()).hexdigest(),
        'source_lines':{'start':init[:ninja_start].count(chr(10))+1,'end':init[:ninja_end].count(chr(10))+1},
        'writers':['sitem.mw.flg = 0;','njControl3D(0x900);','njSetConstantAttr(-1, 0x1800);'],
        'required_owner':['SITEM.Model_Read_Start/Set transport state','MapCodeProcess and bhDraw136 analogous writers','strip/material/VU consumers','model-clip child traversal','ItemTaskCheck and GPU/decoded/arena/room/save retirement'],
        'adaptation':'manifest-only evidence; no setter-only native state or success stub'})
    # Adopt the complete CHECK controller over the existing menu/resource
    # owners. Angles are read-only projections; persistent camera/action fields
    # live only on the existing item-display resource and menu work.
    itemview=source('src/ps2/veronica/prog/itemview.c')
    for name in ('MdlDirChk','ItemModelCheck'):
        old=extract(itemview,name)
        new=old
        if name=='MdlDirChk':
            new=new.replace('unsigned char MdlDirChk(short* dirang, short mdlang)',
                'static unsigned char fv_MdlDirChk(const int16_t* dirang, short mdlang)')
            new=new.replace('mdlang = (mdlang + dirang[0]) & 0xFFFF;',
                'mdlang = (short)((mdlang + dirang[0]) & 0xFFFF);')
        else:
            new=new.replace('void ItemModelCheck()',
                'static void fv_ItemModelCheck(MonitorInventoryWork *st, RecvxItemDisplayResource *r, const int model_angles[3])')
            for local in ('S_WORK* st;', 'SITEM* si;', 'STCAM_WRK* sc;', 'static short at_ang;'):
                new=re.sub(r'^[ \t]*'+re.escape(local)+r'[^\n]*\n','',new,flags=re.M)
            for assignment in ('st = &swork;', 'si = &sitem;', 'sc = &st_cam;'):
                new=new.replace(assignment,'')
            new=new.replace('DSP_WORK* dw;', 'const RecvxItemDisplayProfile* dw;')
            new=new.replace('(DSP_WORK*)&dsptbl[st->itemid]', '&recvx_source_dsptbl[st->itemid]')
            new=new.replace('short* d_a;', 'const int16_t* d_a;')
            new=new.replace('(short*)c_a[c00 + x]', 'recvx_source_item_check_angles[c00 + x]')
            new=new.replace('MdlDirChk(d_a, si->mw.ang[y])', 'fv_MdlDirChk(d_a, (short)model_angles[y])')
            new=new.replace('chkcode += fv_MdlDirChk(d_a, (short)model_angles[y]);',
                'chkcode = (unsigned char)(chkcode + fv_MdlDirChk(d_a, (short)model_angles[y]));')
            new=new.replace('mestbl[', 'recvx_source_item_check_messages[')
            new=new.replace('itemflg[', 'recvx_source_itemflg[')
            new=new.replace('swork.statusflg', 'st->statusflg').replace('sys->st_flg','sys->state_flags')
            # S_WORK.itemid is unsigned int on PS2. Native menu itemid is
            # uint16_t: preserve unsigned subtraction before integer promotion.
            new=new.replace('((st->itemid - 33) <= 1)', '(((unsigned int)st->itemid - 33u) <= 1u)')
            new=new.replace('flg[2]', 'st->inspect_action_flags[2]').replace('flg[1]', 'st->inspect_action_flags[1]').replace('flg[0]', 'st->inspect_action_flags[0]')
            new=new.replace('at_ang =', 'st->inspect_at_angle =')
            for axis,index in (('x',0),('y',1),('z',2)):
                new=new.replace('sc->ca'+axis, 'r->camera.ca'+axis)
            new=new.replace('sc->pos_1.z','r->camera.pos_1[2]')
            new=new.replace('NameChangeSet(st);','fv_NameChangeSet(st);')
            new=new.replace('ItemSearch(', 'file_find_item(')
            new=new.replace('itemdata[st->itemid].max','recvx_source_inventory_item_max[st->itemid]')
            new=new.replace('st->itemid = 13;', 'st->itemid = 13;\n                        if (!wp) { file_source_failure="ItemModelCheck item30 source slot required"; return; }')
            new=re.sub(r'bhSetMessage\(1, ([^;]+)\);',r'if (!file_set_message(\1)) return;',new)
        bodies.append(new+'\n')
        ev.append({'function':name,'source_file':'itemview.c','source_sha256':hashlib.sha256(old.encode()).hexdigest(),
            'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),
            'adaptation':'borrowed menu/display owner, read-only angle projection, checked message/search services; unsigned PS2 itemid arithmetic'})
        patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='itemview.c:'+name,tofile='file_view.inc:'+name))
    # Complete CHECK action/transform/selection lifecycle. Original code
    # remains C; graph indices replace NJS pointer chains at the service seam.
    for name in ('MdlAction00','MdlAction01','MdlAction02'):
        old=extract(itemview,name)
        new=old.replace('unsigned char '+name+'(SITEM* si)',
            'static unsigned char fv_'+name+'(MonitorInventoryWork *st, RecvxItemDisplayResource *r, const unsigned nodes[6])')
        new=new.replace('swork.','st->').replace('si->mw.pos.y','r->display_position[1]')
        for depth in range(5,0,-1):
            new=new.replace('si->mdl.objP'+'->child'*depth+'->ang[', 'r->pose[nodes['+str(depth)+']].angles[')
        bodies.append(new+'\n')
        ev.append({'function':name,'source_file':'itemview.c','source_sha256':hashlib.sha256(old.encode()).hexdigest(),
            'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),
            'adaptation':'borrowed menu/resource owner; checked host child indices instead of NJS pointers'})
        patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='itemview.c:'+name,tofile='file_view.inc:'+name))
    bodies.append('''static unsigned char fv_RunItemModelAction(unsigned action, MonitorInventoryWork *st,
    RecvxItemDisplayResource *r)
{
    if (action<1u || action>3u || !r || !r->pose || !r->model.object_count) {
        file_source_failure="ItemModelActionSet action table malformed";return 0;
    }
    if(st->maincsr>(action==1u ? 3u : 2u)) {
        file_source_failure="ItemModelActionSet source phase malformed";return 0;
    }
    unsigned nodes[6]={0};
    const unsigned depth=action==2u && st->itemid==128u ? 5u :
        action==2u && st->itemid==63u ? 4u : 3u;
    for(unsigned i=1;i<=depth;++i) {
        nodes[i]=r->pose[nodes[i-1u]].child;
        if(nodes[i]>=r->model.object_count) {
            file_source_failure="ItemModelActionSet source child hierarchy required";return 0;
        }
    }
    typedef unsigned char (*Action)(MonitorInventoryWork *,RecvxItemDisplayResource *,const unsigned *);
    static Action actions[3]={fv_MdlAction00,fv_MdlAction01,fv_MdlAction02};
    return actions[action-1u](st,r,nodes);
}
static int fv_ItemModelResetChild(RecvxItemDisplayResource *r)
{
    if(!r || !r->pose || !r->model.object_count || r->pose[0].child>=r->model.object_count) {
        file_source_failure="ItemModelChangeZoomOut source child required";return 0;
    }
    r->pose[r->pose[0].child].angles[0]=0;return 1;
}
''')
    for name in ('ItemModelActionSet','ItemModelChangeZoomOut','ItemModelChangeZoomIn','ItemModelMessageWait','ItemView'):
        old=extract(itemview,name)
        arguments='MonitorInventoryWork *st, RecvxItemDisplayResource *r'
        if name in ('ItemModelMessageWait','ItemView'):arguments+=', unsigned selection'
        if name=='ItemView':arguments+=', const int model_angles[3]'
        new=old.replace('void '+name+'()', 'static void fv_'+name+'('+arguments+')')
        for local in ('S_WORK* st;', 'SITEM* si;', 'STCAM_WRK* sc;'):
            new=re.sub(r'^[ \t]*'+re.escape(local)+r'[^\n]*\n','',new,flags=re.M)
        for assignment in ('st = &swork;', 'si = &sitem;', 'sc = &st_cam;'):
            new=new.replace(assignment,'')
        new=new.replace('DSP_WORK* dw;', 'const RecvxItemDisplayProfile* dw;')
        new=new.replace('(DSP_WORK*)&dsptbl[st->itemid]', '&recvx_source_dsptbl[st->itemid]')
        new=new.replace('dw = &dsptbl[st->itemid];','dw = &recvx_source_dsptbl[st->itemid];')
        new=new.replace('dsptbl[st->mesid]', 'recvx_source_dsptbl[st->mesid]')
        new=new.replace('itemflg[','recvx_source_itemflg[').replace('idsettbl[','recvx_source_idsettbl[')
        new=new.replace('getmestbl[','recvx_source_getmestbl[')
        new=new.replace('swork.statusflg','st->statusflg').replace('swork.testmode','st->testmode')
        new=new.replace('sys->st_flg','sys->state_flags').replace('sys->mes_sel','selection')
        new=new.replace('sitem.mw.rdid','r->display_resource_id')
        new=new.replace('(actionprg - 1)[recvx_source_itemflg[dw->hide][1]](&sitem)',
            'fv_RunItemModelAction(recvx_source_itemflg[dw->hide][1],st,r)')
        new=new.replace('sc->pos_0.z','r->camera.pos_0[2]').replace('sc->pos_1.z','r->camera.pos_1[2]')
        for axis,index in (('x',0),('y',1),('z',2)):
            new=new.replace('sc->ca'+axis, 'r->camera.ca'+axis)
            new=new.replace('si->mw.a'+axis+'1','r->display_angles['+str(index)+']')
            new=new.replace('sitem.mw.a'+axis+'1','r->display_angles['+str(index)+']')
            new=new.replace('si->mw.pos.'+axis,'r->display_position['+str(index)+']')
            new=new.replace('hoseipos[recvx_source_itemflg[dw->hide][2]].'+axis,
                'recvx_source_hoseipos[recvx_source_itemflg[dw->hide][2]]['+str(index)+']')
        new=new.replace('wp_ = &st->pip[st->listcsr_0];','st->inspect_slot = st->listcsr_0;')
        new=new.replace('st->ips1 = st->itemid = recvx_source_idsettbl[st->mesid = recvx_source_itemflg[recvx_source_dsptbl[st->mesid].hide][6]];',
            'st->itemid = recvx_source_idsettbl[st->mesid = recvx_source_itemflg[recvx_source_dsptbl[st->mesid].hide][6]]; st->ips1 = (int16_t)st->itemid;')
        new=new.replace('*wp_ = (st->ips1 << 16) | itemdata[st->ips1].max;',
            'st->pip[st->inspect_slot] = ((uint32_t)st->ips1 << 16) | recvx_source_inventory_item_max[st->ips1];')
        # One realized resource is reprofiled in place, retaining the opened
        # child pose and its authored resource identity across the transform.
        new=new.replace('            MdlEvalflagsSet(dw->hide);','            /* Reprofile below applies the original hide mask before measuring. */')
        new=new.replace('testf = ModelScaleSet(si, recvx_source_itemflg[dw->hide][3]);',
            'if (recvx_item_display_reprofile(r,st->itemid)) { file_source_failure="ItemModelChangeZoomOut profile required"; return; }')
        new=new.replace('njUnitMatrix(&sc->rotmat);',
            'memset(r->camera.rotmat,0,sizeof(r->camera.rotmat));\n        r->camera.rotmat[0]=r->camera.rotmat[5]=r->camera.rotmat[10]=r->camera.rotmat[15]=1;')
        new=new.replace('njUnitMatrix(NULL);','/* Call-scoped Ninja scratch is identity; no persistent owner. */')
        new=new.replace('si->mdl.objP->child->ang[0] = 0;','if (!fv_ItemModelResetChild(r)) return;')
        new=new.replace('st->subcsr = chkang;','st->subcsr = (uint16_t)chkang;')
        new=re.sub(r'bhSetMessage\(1, ([^;]+)\);',r'if (!file_set_message(\1)) return;',new)
        if name=='ItemModelMessageWait':new=new.replace('{\n','{\n    (void)r; /* The original message caller mutates menu/SYS only. */\n',1)
        if name=='ItemView':
            for function,args in (
                ('ItemModelChangeZoomIn','st,r'),('ItemModelCheck','st,r,model_angles'),
                ('ItemModelActionSet','st,r'),('ItemModelChangeZoomOut','st,r'),
                ('ItemModelMessageWait','st,r,selection')):
                new=new.replace(function+'();','fv_'+function+'('+args+');')
            for function in ('FileFlagInit','StatusToFileView','GetFile','SelectFile','SelectTag'):
                new=new.replace(function+'();','fv_'+function+('(r);' if function in ('SelectFile','SelectTag') else '();'))
        # Do not allow residual PS2 pointer/global services to compile by accident.
        if re.search(r'\b(SITEM|STCAM_WRK|DSP_WORK|sitem|swork|wp_|itemdata|njUnitMatrix|bhSetMessage)\b',new):
            raise ValueError('Unmapped ItemView dependency: '+name)
        bodies.append(new+'\n')
        ev.append({'function':name,'source_file':'itemview.c','source_sha256':hashlib.sha256(old.encode()).hexdigest(),
            'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),
            'adaptation':'borrowed menu/display owner, source action dispatch, message selection, realized model reprofile, native slot instead of retained PS2 pointer'})
        patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='itemview.c:'+name,tofile='file_view.inc:'+name))
    # Complete njUserClipping control/conversion with a packet replacement:
    # source arithmetic/branches publish one concrete GS scissor register;
    # DMA/GIF synchronization is replaced by ordered per-draw native capture.
    clipping=source('src/ps2/veronica/prog/ps2_NaSystem.c')
    old=extract(clipping,'njUserClipping')
    new=re.sub(r'void\s+njUserClipping\(Int mode ,NJS_POINT2 \*p\)',
        'static int fv_UserClipping(ItemDrawContext *ctx,int mode,const RecvxFilePoint2 *p)',old)
    for statement in ('    unsigned long* np; // changed the original var name from the DWARF \n',
        '    np = (unsigned long*)WORKBASE;\n', '    D2_SyncTag(); \n',
        '    *np++ = DMAend | 0x2; \n', '    *np++ = 0; \n',
        '    *np++ = SCE_GIF_SET_TAG(1, SCE_GS_TRUE, SCE_GS_FALSE, 0, SCE_GIF_PACKED, 1); \n',
        '    *np++ = SCE_GIF_PACKED_AD; \n', '    *np++ = SCE_GS_SCISSOR_1; \n',
        '    loadImage((void*)0xF0000000); \n'):
        if statement not in new:raise ValueError('User clipping packet source drift: '+statement)
        new=new.replace(statement,'')
    new=new.replace('sceVu0FVECTOR posf;', 'float posf[4];').replace('sceVu0IVECTOR posi;', 'int32_t posi[4];')
    new=new.replace('sceVu0FTOI0Vector(posi, posf);', 'if (!file_clip_ftoi(ctx,posi,posf)) return 0;')
    new=new.replace('*np++ = Ps2_gs_save.SCISSOR = SCE_GS_SET_SCISSOR(',
        'if (!file_clip_commit(ctx,file_clip_pack(')
    new=new.replace('posi[1], posi[3] + 32);', 'posi[1], posi[3] + 32))) return 0;')
    new=new.replace('0, DISP_WIDTH, 0, DISP_HEIGHT);', '0, 640, 0, 480))) return 0;')
    new=new.replace('printf("njUserClipping ERROR!\\n");', 'ctx->failure=RECVX_ROOM_REQUIRED;')
    new=new.replace('exit(0);', 'return 0;')
    new=new[:new.rfind('}')]+ '    return 1;\n}'
    if re.search(r'\b(sce\w+|np|Ps2_gs_save|WORKBASE|SCE_\w+|loadImage|D2_SyncTag|exit)\b',new):
        raise ValueError('Unmapped UserClipping service')
    bodies.append(new+'\n')
    ev.append({'function':'njUserClipping','source_file':'ps2_NaSystem.c',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'adaptation':'complete mode/conversion/register branches; ordered native register capture replaces DMA/GIF packet; checked VU truncation; invalid mode remains required'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='ps2_NaSystem.c:njUserClipping',tofile='file_view.inc:UserClipping'))
    # This is a StatusMain screen/clip preparation slice, NOT the full caller.
    status=extract(sub,'StatusMain')
    start=status.index('        st->scr.dist = 500.0f;')
    end=status.index('        SyncPath();',start)
    old=status[start:end].rstrip()
    new=old.replace('st->scr','st->screen')
    new=new.replace('st->clip[0].x','st->clip[0][0]').replace('st->clip[0].y','st->clip[0][1]')
    new=new.replace('st->clip[1].x','st->clip[1][0]').replace('st->clip[1].y','st->clip[1][1]')
    bodies.append('static void fv_ItemScreenClip(MonitorInventoryWork *st,RecvxFilePoint2 clip[2])\n{\n'+new+'\n}\n')
    ev.append({'function':'StatusMain.screen-clip','source_scope':'screen and clip coordinate preparation slice only',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'adaptation':'live menu screen/clip and existing center2; original njSetScreen; call-local clip points; source origin clamp'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='sub1.c:StatusMain.screen-clip',tofile='file_view.inc:ItemScreenClip'))
    # Source arena slices retain allocation/reset order; full StatusInit remains open.
    start=init.index('    if (!(swork.statusflg & 0x200))')
    end=init.index('    num1 = 0;',start)
    old=init[start:end].rstrip()
    new=old.replace('swork.statusflg','st->statusflg')
    new=new.replace('sitem.keepbackup = sitem.keep;', 'load->keep = 0;')
    new=new.replace('sitem.keep = bhGetFreeMemory(0x20000, 32);',
        'load->arena = bhGetFreeMemory((int)ITEM_DISPLAY_ARENA_BYTES, 32);')
    new=new.replace('sitem.mw.flg', 'load->flags')
    bodies.append('static void fv_ItemArenaInit(MonitorInventoryWork *st,ItemDisplayLoadWork *load)\n{\n'+new+'\n}\n')
    ev.append({'function':'StatusInit.item-arena','source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),'adaptation':'original allocation/flag order; bounded host capacity for mounted packages; arena base is keepbackup, size_t keep offset'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='sub1.c:StatusInit.item-arena',tofile='file_view.inc:ItemArenaInit'))
    status=extract(sub,'StatusMain')
    start=status.index('        sitem.keep = sitem.keepbackup;')
    end=status.index('        swork.statusflg &= ~0x400000;',start)+len('        swork.statusflg &= ~0x400000;')
    old=status[start:end]
    new=old.replace('sitem.keep = sitem.keepbackup;', 'load->keep = 0;')
    new=new.replace('memset(sitem.keep, NULL, 0x20000);','memset(load->arena, 0, ITEM_DISPLAY_ARENA_BYTES);')
    new=new.replace('swork.statusflg','st->statusflg')
    bodies.append('static void fv_ItemArenaReset(MonitorInventoryWork *st,ItemDisplayLoadWork *load)\n{\n'+new+'\n}\n')
    ev.append({'function':'StatusMain.item-arena-reset','source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),'adaptation':'after accepted texture/resource retirement; preserve arena allocation until session rewind'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='sub1.c:StatusMain.item-arena-reset',tofile='file_view.inc:ItemArenaReset'))
    dread=source('src/ps2/veronica/prog/dread.c')
    old=extract(dread,'bhKeepObjWork')
    new=old.replace('unsigned char* bhKeepObjWork(ML_WORK* mp, unsigned char* sp)',
        'static unsigned char* fv_bhKeepObjWork(void *owner, unsigned object_count, unsigned char* sp, void (*publish)(void *, unsigned char *))')
    new=new.replace('((int)sp + 15) & ~0xF', '((uintptr_t)sp + 15u) & ~(uintptr_t)0xFu')
    new=new.replace('mp->owP = (O_WORK*)sp;', 'publish(owner, sp);')
    new=new.replace('mp->obj_num','object_count')
    inverse=new.replace('static unsigned char* fv_bhKeepObjWork(void *owner, unsigned object_count, unsigned char* sp, void (*publish)(void *, unsigned char *))',
        'unsigned char* bhKeepObjWork(ML_WORK* mp, unsigned char* sp)')
    inverse=inverse.replace('((uintptr_t)sp + 15u) & ~(uintptr_t)0xFu','((int)sp + 15) & ~0xF')
    inverse=inverse.replace('publish(owner, sp);','mp->owP = (O_WORK*)sp;').replace('object_count','mp->obj_num')
    if inverse!=old:raise ValueError('Shared bhKeepObjWork exact inverse drift')
    bodies.append(new+'\n')
    ev.append({'function':'bhKeepObjWork','source_file':'dread.c','source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),'adaptation':'complete existing body; uintptr_t alignment, actual item/effect work publication at source assignment, source O_WORK80 in shared arena; checked caller admission; no new census identity'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='dread.c:bhKeepObjWork',tofile='file_view.inc:bhKeepObjWork'))
    # Complete request/completion caller and Monitor's whole mode6 branch.
    old=extract(itemview,'Model_Read_Start')
    new=old.replace('void Model_Read_Start()',
        'static void fv_Model_Read_Start(MonitorInventoryWork *st,ItemDisplayLoadWork *load)')
    new=new.replace('SITEM* si;', '').replace('si = &sitem;', '')
    for a,b in (('si->mw.flg','load->flags'),('si->mw.rdid','load->resource_id'),
                ('si->keep','load->keep'),('sys->sb_rdp','load->read_offset'),
                ('sys->sb_rdid','load->read_id'),('sys->sb_ppp','load->read_texture'),
                ('sys->sb_mlb','load->read_model'),('si->mw.mdl_p','load->model'),
                ('si->mw.tex_p','load->texture'),('swork.statusflg','st->statusflg')):
        new=new.replace(a,b)
    new=new.replace('*(int*)&sys->mn_mode0 = 6;',
        'if (!monitor_queue_publish(6u, \"queue.model-read\")) { file_source_failure = monitor_failure; return; }')
    new=new.replace('load->keep += sys->sb_rdsz;',
        'if (!item_load_advance(load)) return;')
    if re.search(r'\b(si|SITEM|sitem|swork)\b|sys->sb_',new):raise ValueError('Unmapped Model_Read_Start')
    bodies.append(new+'\n')
    ev.append({'function':'Model_Read_Start','source_file':'itemview.c','source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),'adaptation':'one SITEM/SYS transport view; checked cursor offset; explicit packed menu bytes'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='itemview.c:Model_Read_Start',tofile='file_view.inc:Model_Read_Start'))
    system=source('src/ps2/veronica/prog/system.c')
    # Production uses the original queue at its SYS owner, not a copied FIFO.
    monitor=extract(system,'bhSysCallMonitor')
    slices=(('queue-begin',monitor[monitor.index('    if ((sys->mn_mode0'):monitor.index('    switch (sys->mn_md0)')].rstrip()),
            ('queue-finish',monitor[monitor.index('    sys->mn_stack[0] ='):monitor.index('    if ((sys->ef_flg')].rstrip()))
    for label,old in slices:
        replacements=[('*(int*)&sys->mn_mode0','monitor_pending_word()'),
                      ('*(int*)&sys->mn_md0','sys->mn_md'),
                      ('SET_SYS_MN_MODE(0, 0, 0, 0)','sys->mn_mode0=sys->mn_mode1=sys->mn_mode2=sys->mn_mode3=0'),
                      ('sys->mn_md0','(sys->mn_md & 255u)')]
        new=old
        used=[]
        for before,after in replacements:
            if before in new:
                new=new.replace(before,after);used.append((before,after))
        name='fv_MonitorQueueBegin' if label=='queue-begin' else 'fv_MonitorQueueFinish'
        body='static void '+name+'(void)\n{\n'+('    int i;\n' if label=='queue-finish' else '')+new+'\n}'
        bodies.append(body+'\n')
        ev.append({'function':'bhSysCallMonitor.'+label,'source_file':'system.c',
            'source_scope':'contiguous original queue slice; not complete bhSysCallMonitor',
            'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
            'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
            'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
            'replacements':used,'adaptation':'single live SYS mn_stack/mn_setct/mn_md owner; explicit pending pack; guarded native dispatch; source pop order retained'})
        patch.extend(difflib.unified_diff(old.splitlines(True),body.splitlines(True),fromfile='system.c:bhSysCallMonitor.'+label,tofile='file_view.inc:'+name))
    # Preserve the source control text; replace platform calls at checked
    # service positions. Both slices carry reversible replacement evidence.
    # Startup request/publication prefix. Transport owns only a bounded ADXF
    # request; SYS execution remains the sole state-machine owner.
    startup_start=monitor.index('        case 0:',monitor.index('    case 1:'))
    startup_end=monitor.index('        case 4:',startup_start)
    old=monitor[startup_start:startup_end].rstrip()
    split_start=old.index('                datp = (unsigned char*)sys->mes_ip;')
    split_end=old.index('                sys->mn_md1 = 3;',split_start)
    split=old[split_start:split_end].rstrip()
    replacements=[
        ('sys->memp = (unsigned char*)ALIGN_UP((int)sys->memp, 64);',
         'sys->memp = (unsigned char*)(((uintptr_t)sys->memp + 63u) & ~(uintptr_t)63u);'),
        ('sz = GetIsoFileSize("sysmes.ald");','sz = monitor_startup_size(0);'),
        ('RequestReadIsoFile("sysmes.ald", sys->memp);',
         'if (!monitor_startup_submit(0)) return 0;'),
        ('sys->mes_ip = (unsigned int*)sys->memp;',
         'sys->mes_ip = startup_read_data;'),
        ('sys->memp += sz;',
         '/* Sector-sized transport allocation already advanced the host arena. */'),
        ('sys->doordp = bhGetFreeMemory(172032, 32);',
         'if (!sys->doordp) sys->doordp = bhGetFreeMemory(172032, 32);'),
        (split,'                if (!monitor_startup_split()) return 0;'),
        ('GetReadFileStatus()', 'monitor_startup_status()'),
        ('GetInsideFileSize(sys->sys_partid, 1)', 'monitor_startup_size(1)'),
        ('RequestReadInsideFile(sys->sys_partid, 1, sys->memp);',
         'if (!monitor_startup_submit(1)) return 0;'),
    ]
    for value in (1,2,3,4,20):
        replacements.append(('sys->mn_md1 = '+str(value)+';',
            '*mode = (*mode & ~0xff00u) | '+hex(value<<8)+'u;'))
    new=old
    for before,after in replacements:
        if before not in new:raise ValueError('Monitor startup source drift: '+before)
        new=new.replace(before,after)
    prefix='static int fv_MonitorStartup(uint32_t *mode)\n{\n    size_t sz;\n    switch ((*mode >> 8) & 255u)\n    {\n'
    suffix='\n    }\n    return monitor_failure == NULL;\n}'
    body=prefix+new+suffix
    bodies.append(body+'\n')
    ev.append({'function':'bhSysCallMonitor.startup-0-3','source_file':'system.c',
        'source_scope':'contiguous mode1 cases0-3 only; not complete Monitor or initialization',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':replacements,'wrapper_prefix':prefix,'wrapper_suffix':suffix,
        'adaptation':'SYS execution shared by production and explicit kind0 startup; persistent disc/range/generation/selector transport and completed-prefix receipt; failure before QueueBegin prevents initialization replay; shared file service only; title-return remains separate'})
    patch.extend(difflib.unified_diff(old.splitlines(True),body.splitlines(True),
        fromfile='system.c:bhSysCallMonitor.startup-0-3',tofile='file_view.inc:fv_MonitorStartup'))
    # Original title-return request/wait/copy switch over the live mode word.
    title_start=monitor.index('        case 20:',monitor.index('    case 1:'))
    title_end=monitor.index('\n        }',monitor.index('        case 21:',title_start))
    old=monitor[title_start:title_end].rstrip()
    replacements=[
        ('GetInsideFileSize(sys->sys_partid, i)', 'monitor_title_return_size((unsigned)i)'),
        ('RequestReadInsideFile(sys->sys_partid, i, sys->memp);',
         'if (!monitor_title_return_submit((unsigned)i, sz)) return 0;'),
        ('sys->pdm_dp = sys->memp;', 'sys->pdm_dp = title_return_owner.pdm_dp;'),
        ('sys->memp += sz;', '/* Sector-sized checked arena allocation already advanced memp. */'),
        ('GetReadFileStatus()', 'monitor_title_return_status()'),
        ('sz = (int)&sys->save_end - (int)&sys->version;', 'sz = MONITOR_TITLE_RETURN_COPY_BYTES;'),
        ('njMemCopy(&sys->version, sys->pdm_dp, sz);', 'if (!monitor_title_return_copy(sz)) return 0;'),
        ('sys->mn_md1 = 21;', '*mode = (*mode & ~0xff00u) | 0x1500u;'),
        ('sys->mn_md1 = 1;', '*mode = (*mode & ~0xff00u) | 0x100u;\n                monitor_title_return_complete();'),
    ]
    new=old
    for before,after in replacements:
        if new.count(before)!=1:raise ValueError('Title-return source drift: '+before)
        new=new.replace(before,after,1)
    inverse=new
    for before,after in reversed(replacements):
        if inverse.count(after)!=1:raise ValueError('Title-return inverse adaptation drift')
        inverse=inverse.replace(after,before,1)
    if inverse!=old:raise ValueError('Title-return exact inverse drift')
    prefix='static int fv_MonitorTitleReturn(uint32_t *mode)\n{\n    size_t sz;\n    int i;\n    switch ((*mode >> 8) & 255u)\n    {\n'
    suffix='\n    }\n    return monitor_failure == NULL;\n}'
    body=prefix+new+suffix;bodies.append(body+'\n')
    ev.append({'function':'bhSysCallMonitor.title-return-20-21','source_file':'system.c',
        'source_scope':'complete contiguous mode1 cases20/21 only; existing Monitor partial, no complete body claim',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':replacements,'wrapper_prefix':prefix,'wrapper_suffix':suffix,'exact_inverse':True,
        'caller':'task20 monitor_initialization_tick title timeout/return; same live SYS mode',
        'owner':'Monitor title-return arena operand/ADXF handle and shared explicit 0x834-byte live SYS save-span projection; no host SYS overlay',
        'adaptation':'request publishes pdm_dp before mode21; shared file service alone advances read; READEND then shared live SYS save-span projection then pdm_pd then mode1; identity/failure receipt survives until cold retirement; full demo gameplay/stream/return services still partial'})
    patch.extend(difflib.unified_diff(old.splitlines(True),body.splitlines(True),
        fromfile='system.c:bhSysCallMonitor.title-return-20-21',tofile='file_view.inc:fv_MonitorTitleReturn'))
    init_start=monitor.index('        case 4:',monitor.index('    case 1:'))
    init_end=monitor.index('        case 6:',init_start)
    old=monitor[init_start:init_end].rstrip()
    replacements=[
        ('GetReadFileStatus()', 'monitor_startup_status()'),
        ('bhInitObjItm();', 'if (!recvx_monitor_initialize_object_pool()) { monitor_failure = "Monitor object initialization"; return 0; }'),
        ('bhInitEffect();', 'if (!recvx_monitor_validate_effect_resource() || !recvx_monitor_initialize_effect()) { monitor_failure = "Monitor effect initialization"; return 0; }'),
        ('bhInitCamera();', 'if (!recvx_camera_initialize_production()) { monitor_failure = "Monitor camera initialization"; return 0; }'),
        ('bhInitPlayer();', 'if (!monitor_initialize_player()) return 0;'),
        ('bhInitEnemy();', 'if (!monitor_initialize_enemy()) return 0;'),
        ('NowLoadDisp = 1;', 'sys->now_load_display = 1;'),
        ('AllItemInit(0);', 'if (!monitor_initialize_items()) return 0;'),
        ('sys->mn_md1 = 5;', '*mode = (*mode & ~0xff00u) | 0x500u;'),
        ('sys->mn_md1 = 6;', '*mode = (*mode & ~0xff00u) | 0x600u;'),
    ]
    new=old
    for before,after in replacements:
        if before not in new:raise ValueError('Monitor initializer source drift: '+before)
        new=new.replace(before,after)
    prefix='static int fv_MonitorInitialize(uint32_t *mode)\n{\n    switch ((*mode >> 8) & 255u)\n    {\n'
    suffix='\n    }\n    return monitor_failure == NULL;\n}'
    body=prefix+new+suffix
    bodies.append(body+'\n')
    ev.append({'function':'bhSysCallMonitor.initializers-4-5','source_file':'system.c',
        'source_scope':'contiguous mode1 cases4-5 only; original callee adapters remain partial',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':replacements,'wrapper_prefix':prefix,'wrapper_suffix':suffix,
        'adaptation':'source ordered checked initialization services on live SYS; retain load gate and AllItemInit branch; no duplicated production phase1-3 controller'})
    patch.extend(difflib.unified_diff(old.splitlines(True),body.splitlines(True),
        fromfile='system.c:bhSysCallMonitor.initializers-4-5',tofile='file_view.inc:fv_MonitorInitialize'))
    player_start=monitor.index('        case 6:',monitor.index('    case 1:'))
    player_end=monitor.index('        case 8:',player_start)
    old=monitor[player_start:player_end].rstrip()
    expression='sys->ply_id + 10 + (sys->costume * 4)'
    replacements=[
        ('GetReadFileStatus()', 'monitor_player_read_status()'),
        ('GetInsideFileSize(sys->sys_partid, '+expression+')', 'monitor_player_read_size()'),
        ('sys->memp = (unsigned char*)ALIGN_UP((int)sys->memp, 64);',
         'sys->memp = (unsigned char*)(((uintptr_t)sys->memp + 63u) & ~(uintptr_t)63u);'),
        ('RequestReadInsideFile(sys->sys_partid, '+expression+', sys->memp);',
         'if (!monitor_player_read_submit()) return 0;'),
        ('bhReadPlayerData();', 'if (!monitor_player_read_install()) return 0;'),
        ('sys->mn_md1 = 7;', '*mode = (*mode & ~0xff00u) | 0x700u;'),
        ('sys->mn_md1 = 8;', '*mode = (*mode & ~0xff00u) | 0x800u;'),
    ]
    new=old
    for before,after in replacements:
        if before not in new:raise ValueError('Monitor player request source drift: '+before)
        new=new.replace(before,after)
    prefix='static int fv_MonitorPlayerRead(uint32_t *mode)\n{\n    switch ((*mode >> 8) & 255u)\n    {\n'
    suffix='\n    }\n    return monitor_failure == NULL;\n}'
    body=prefix+new+suffix
    bodies.append(body+'\n')
    ev.append({'function':'bhSysCallMonitor.player-6-7','source_file':'system.c',
        'source_scope':'contiguous mode1 cases6-7 only; no complete Monitor/player family claim',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':replacements,'wrapper_prefix':prefix,'wrapper_suffix':suffix,
        'adaptation':'source request/status/install order on SYS; persistent disc/entry/range/generation/player/costume/selector transport identity; actual READEND and one install; sticky failure before queue admission retains arena/raw prefix until checked cold retirement; reviewed Claire/default parser scope unchanged'})
    patch.extend(difflib.unified_diff(old.splitlines(True),body.splitlines(True),
        fromfile='system.c:bhSysCallMonitor.player-6-7',tofile='file_view.inc:fv_MonitorPlayerRead'))
    # Source mode4 consumes the request only after the complete old-player FinishRoom.
    change_start = monitor.index('                    if ((sys->cb_flg & 0x80))', monitor.index('    case 4:', monitor.index('    case 3:\n        switch (sys->mn_md1)')))
    change_end = monitor.index('            case 4:', change_start)
    old = monitor[change_start:change_end].rstrip()
    ending = '                }\n                \n                break;'
    if not old.endswith(ending): raise ValueError('Monitor change case3 tail drift')
    old = old[:-len(ending)].rstrip()
    release_start = old.index('                        for (i = 0;')
    release_end = old.index('                        sys->ply_wno', release_start)
    release = old[release_start:release_end].rstrip()
    replacements = [
        (release, '                        if (!monitor_player_change_retire()) return 0;'),
        ('sys->ply_hp[sys->ply_id] = plp->hp;', 'sys->ply_hp[sys->ply_id] = (short)player_hp;'),
        ('plp->stflg', 'player_stflg'), ('plp->wpnr_no', 'player_weapon'),
        ('sys->ply_id = sys->cng_pid;', 'sys->ply_id = (char)sys->cng_pid;'),
        ('sys->mn_md1 = 4;', '*mode = (*mode & ~0xff00u) | 0x400u;'),
        ('sys->mn_md1 = 10;', '*mode = (*mode & ~0xff00u) | 0xa00u;'),
    ]
    new = old
    for before, after in replacements:
        if before not in new: raise ValueError('Monitor change tail drift: ' + before)
        new = new.replace(before, after)
    prefix = 'static int fv_MonitorPlayerChangeBegin(uint32_t *mode)\n{\n'
    suffix = '\n    return monitor_failure == NULL;\n}'
    body = prefix + new + suffix
    inverse = new
    for before, after in reversed(replacements): inverse = inverse.replace(after, before)
    if inverse != old: raise ValueError('Monitor player-change source inverse drift')
    bodies.append(body+'\n')
    ev.append({'function':'bhSysCallMonitor.player-change-case3-tail','source_file':'system.c',
        'source_scope':'contiguous mode4 case3 branch after bhFinishRoom; checked texture/equipment retirement service',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':replacements,'wrapper_prefix':prefix,'wrapper_suffix':suffix,
        'inverse_matches_source':True,'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'owner':'live SYS/profile banks and player; original mask/save/retire/weapon/hp/profile order; failure refuses replay'})
    patch.extend(difflib.unified_diff(old.splitlines(True),body.splitlines(True),
        fromfile='system.c:mode4-change-case3',tofile='file_view.inc:fv_MonitorPlayerChangeBegin'))
    old = monitor[change_end:monitor.index('            case 10:',change_end)].rstrip()
    replacements = [
        ('GetReadFileStatus()', 'monitor_player_change_read_status()'),
        ('GetInsideFileSize(sys->sys_partid, sys->ply_id + 10 + (sys->costume * 4))', 'monitor_player_read_size()'),
        ('GetInsideFileSize(sys->sys_partid, plp->wpnr_no + ((sys->ply_id * 30) + 20))', 'monitor_weapon_read_size()'),
        ('sys->memp = (unsigned char*)ALIGN_UP((int)sys->memp, 64);', '/* Shared bounded loader owns host raw destination alignment. */'),
        ('RequestReadInsideFile(sys->sys_partid, sys->ply_id + 10 + (sys->costume * 4), sys->memp);', 'if (!monitor_player_read_submit()) return 0;'),
        ('RequestReadInsideFile(sys->sys_partid, plp->wpnr_no + ((sys->ply_id * 30) + 20), sys->memp);', 'if (!monitor_weapon_read_submit()) return 0;'),
        ('bhReadPlayerData();', 'if (!monitor_player_read_install()) return 0;'),
        ('bhResetPlayer();', 'if (!monitor_player_change_reset()) return 0;'),
        ('bhStandPlayerMotion();', 'if (!monitor_player_change_stand()) return 0;'),
        ('bhReadWeaponData();', 'if (!monitor_weapon_read_install()) return 0;'),
        ('plp->wpnr_no', 'player_weapon'),
    ]
    for value in (5,6,7,10): replacements.append(('sys->mn_md1 = '+str(value)+';', '*mode = (*mode & ~0xff00u) | '+hex(value<<8)+'u;'))
    new = old
    for before, after in replacements:
        if before not in new: raise ValueError('Monitor change read source drift: ' + before)
        new = new.replace(before, after)
    prefix = 'static int fv_MonitorPlayerChangeRead(uint32_t *mode)\n{\n    switch ((*mode >> 8) & 255u)\n    {\n'
    suffix = '\n    }\n    return monitor_failure == NULL;\n}'
    body = prefix + new + suffix
    inverse = new
    for before, after in reversed(replacements): inverse = inverse.replace(after, before)
    if inverse != old: raise ValueError('Monitor player-change source inverse drift')
    bodies.append(body+'\n')
    ev.append({'function':'bhSysCallMonitor.player-change-4-7','source_file':'system.c',
        'source_scope':'contiguous mode4 cases4-7; player READEND/reset/stand then saved weapon/read/install',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':replacements,'wrapper_prefix':prefix,'wrapper_suffix':suffix,
        'inverse_matches_source':True,'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'owner':'live SYS mn_md, single player and existing ADXF transport, prepared destination source graph'})
    patch.extend(difflib.unified_diff(old.splitlines(True),body.splitlines(True),
        fromfile='system.c:mode4-change-4-7',tofile='file_view.inc:fv_MonitorPlayerChangeRead'))
    # Original mode4 preamble resets current wind only in the authored room.
    wind_start=monitor.index('            if ((sys->stg_no == 7)', monitor.index('    case 4:',monitor.index('    case 3:\n        switch (sys->mn_md1)')))
    old=monitor[wind_start:monitor.index('            switch (sys->mn_md1)',wind_start)].rstrip()
    replacements=[('sys->stg_no','stage'),('sys->rom_no','room'),
        ('sys->windr','sys->wind.angle'),('sys->winds','sys->wind.strength')]
    new=old
    for before,after in replacements:
        if before not in new:raise ValueError('Monitor wind reset source drift')
        new=new.replace(before,after)
    prefix='static void fv_MonitorRoomWindReset(unsigned stage, unsigned room)\n{\n'
    suffix='\n}'
    body=prefix+new+suffix;bodies.append(body+'\n')
    ev.append({'function':'bhSysCallMonitor.room-wind-reset','source_file':'system.c',
        'source_scope':'complete mode4 non-cross-disc wind preamble only; no full Monitor claim',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':replacements,'wrapper_prefix':prefix,'wrapper_suffix':suffix,
        'adaptation':'same live SYS wind owner; immutable pending door target projects source stage/room; no reset of backup fields or other rooms'})
    patch.extend(difflib.unified_diff(old.splitlines(True),body.splitlines(True),
        fromfile='system.c:bhSysCallMonitor.room-wind-reset',tofile='file_view.inc:fv_MonitorRoomWindReset'))
    # Original case10 seeds the shared stream immediately before bhInitEvent.
    start=monitor.index('            case 10:',monitor.index('    case 4:'))
    a=monitor.index('                if (((sys->cb_flg & 0x80000000))',start)
    old=monitor[a:monitor.index('                bhInitEvent();',a)].rstrip()
    replacements=[('srand(1);','sys->random_state = 1u;')]
    new=old.replace(*replacements[0])
    if new==old:raise ValueError('Monitor event seed source drift')
    prefix='static void fv_MonitorRoomEventSeed(void)\n{\n'
    suffix='\n}'
    body=prefix+new+suffix;bodies.append(body+'\n')
    ev.append({'function':'bhSysCallMonitor.room-event-seed','source_file':'system.c',
        'source_scope':'complete case10 conditional srand preamble only; no full Monitor claim',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':replacements,'wrapper_prefix':prefix,'wrapper_suffix':suffix,
        'adaptation':'same live SYS random stream used by Event and actor control; after initializer admission and before source bhInitEvent; rejection keeps consumed values and refuses replay'})
    patch.extend(difflib.unified_diff(old.splitlines(True),body.splitlines(True),
        fromfile='system.c:case10.event-seed',tofile='file_view.inc:fv_MonitorRoomEventSeed'))
    # Derive the adopted initializer from one original body. Preserve the
    # existing partial scope: no new raw table/reset owner is fabricated.
    change=extract(system,'bhInitRoomChangeSystem')
    room_change_operations=[]
    room_change_exclusions=[]
    new=change

    def adapt_room_change(before,after):
        nonlocal new
        if new.count(before)!=1:raise ValueError('Room initializer source drift: '+before)
        offset=new.index(before)
        new=new[:offset]+after+new[offset+len(before):]
        room_change_operations.append([offset,before,after])

    def exclude_room_change(label,start,end,reason):
        a=change.index(start)
        old=change[a:change.index(end,a)].rstrip()
        room_change_exclusions.append({'scope':label,'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
            'source_text':old,'reason':reason,'newly_excluded':False})
        adapt_room_change(old,'    /* Existing partial boundary: '+label+'; see provenance. */')

    adapt_room_change('void bhInitRoomChangeSystem()', 'static int fv_RoomChangeSystem(void)')
    a=change.index('    int i;')
    declarations=change[a:change.index('    sys->gm_flg',a)].rstrip()
    adapt_room_change(declarations,'')
    exclude_room_change('enemy-active flags','    sys->en_flg[3]','    for (i = 0; i < 100;',
        'Unadopted en_flg bookkeeping has no pinned production consumer in current actor/event scope; no replacement array.')
    exclude_room_change('enemy texture pointer table','    for (i = 0; i < 100;','    for (i = 0; i < 1300;',
        'Raw et_lp address table is outside the existing partial initializer; native model/texture borrowers retire before entry, raw owner equivalence remains open.')
    exclude_room_change('object texture pointer table','    for (i = 0; i < 1300;','    for (i = 0; i < 200;',
        'Raw ot_lp address table is outside the existing partial initializer; do not create unused pointers or a second texture owner.')
    exclude_room_change('item texture pointer table','    for (i = 0; i < 200;','    for (i = sys->ef_ctb;',
        'Raw it_lp address table is outside the existing partial initializer; checked item borrower retirement stays at accepted replacement.')
    exclude_room_change('raw effect model texture flags','    for (i = sys->ef_ctb;','    sys->mflr_n',
        'Raw efm bit0x200 sweep remains unadopted here; current per-room effect_texture_stream/registry projection is not promoted to a complete raw owner claim.')
    exclude_room_change('draw packet counters','    sys->gat_ct = 0;','    sys->loop_ct',
        'gat_ct/ght_ct raw packet consumers are outside current native admission; existing native draw owners retain their independent retirement contract.')
    exclude_room_change('raw texture bank and render target cursors','    sys->txb_ct = 0;','    sys->ren_n',
        'txb_ct/txb_n/ren_gid raw texture/render-target owners remain outside the existing partial; bhEff111 small allocation uses the adopted ren_n projection only.')
    for before,after in [
        ('sys->st_flg','sys->state_flags'),
        ('sys->rm_flg','sys->room_flags'),
        ('sys->ef_flg','sys->effect_flags'),
        ('0x9B8C00CB','0x9B8C00CBu'),
        ('0xAF8000BB','0xAF8000BBu'),
        ('~0x0','~0u'),
        ('sys->ren_n','screen_effects.small_allocated'),
        ('sys->ef_extn','sys->effect_textures.ef_extn'),
        ('sys->yk_ct','effect_instances.casing_cursor'),
    ]:adapt_room_change(before,after)
    a=change.index('    sys->mflr_n = 0;')
    old=change[a:change.index('    sys->pad_old',a)].rstrip()
    adapt_room_change(old,'    if (!monitor_room_dynamic_collision_reset()) {\n'
        '        monitor_failure = "RoomChangeSystem dynamic collision owner required";\n'
        '        return 0;\n    }')
    adapt_room_change('    sys->bl_ct = 0;',
        '    if (!monitor_room_blood_cursor_reset()) {\n'
        '        monitor_failure = "RoomChangeSystem blood cursor owner required";\n'
        '        return 0;\n    }')
    offset=new.rindex('}')
    new=new[:offset]+'    return 1;\n}'+new[offset+1:]
    room_change_operations.append([offset,'}','    return 1;\n}'])
    inverse=new
    for offset,before,after in reversed(room_change_operations):
        if inverse[offset:offset+len(after)]!=after:raise ValueError('Room initializer inverse offset')
        inverse=inverse[:offset]+before+inverse[offset+len(after):]
    if inverse!=change:raise ValueError('Room initializer partial inverse drift')
    bodies.append(new+'\n')
    ev.append({'function':'bhInitRoomChangeSystem','source_file':'system.c',
        'source_scope':'one original body with explicitly retained pre-existing raw table/packet exclusions; partial, not a complete original body',
        'generated_symbol':'fv_RoomChangeSystem','complete':False,'classification':'partial-source-production-wired',
        'source_sha256':hashlib.sha256(change.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'replacement_operations':room_change_operations,'exact_inverse':True,
        'excluded_source_ranges':room_change_exclusions,
        'caller':'accepted initial/native-save/door/return -> complete bhInitReadRDT -> monitor_room_system_initialize',
        'owner':'same live TitleSYS, screen_effects.small_allocated, effect_instances.casing_cursor and checked actor SYS collision/blood owners',
        'retired':'twelve generated slice wrappers and handwritten monitor_room_system_initialize call-order controller; frozen D unchanged',
        'failure':'same two checked collision/blood gates at source positions; accepted writes survive rejection; graph request_init and room_initializer_prefix forbid replay',
        'remaining':'excluded raw table/flag/packet/texture-bank owners, request-time admission policy, global ExitGame/reset/checkpoint and natural route remain open',
        'adaptation':'source text owns adopted statement/branch order; retain all prior mappings and partial scope, accepted replacement and retirement unchanged; no new source body count'})
    patch.extend(difflib.unified_diff(change.splitlines(True),new.splitlines(True),
        fromfile='system.c:bhInitRoomChangeSystem',tofile='file_view.inc:fv_RoomChangeSystem.partial'))
    # Complete case16 continuation after the adopted common flags. Checkpoint
    # copying is still a required service at its original source call site.
    arrival_start=monitor.index('                if ((sys->ss_flg & 0x400))',monitor.index('            case 16:',monitor.index('    case 4:')))
    arrival_end=monitor.index('                break;',arrival_start)
    old=monitor[arrival_start:arrival_end].rstrip()
    replacements=[
        ('bhPushGameData();', 'if (!monitor_room_checkpoint()) return 0;'),
        ('NowLoadDisp = 0;', 'sys->now_load_display = 0;'),
        ('SET_SYS_MN_MD(0, 0, 0, 0);', '*mode = 0;'),
    ]
    new=old
    for before,after in replacements:
        if new.count(before)!=1:raise ValueError('Monitor arrival tail source drift: '+before)
        new=new.replace(before,after,1)
    inverse=new
    for before,after in reversed(replacements):inverse=inverse.replace(after,before,1)
    if inverse!=old:raise ValueError('Monitor arrival tail inverse drift')
    prefix='static int fv_MonitorRoomArrivalTail(uint32_t *mode)\n{\n'
    suffix='\n    return 1;\n}'
    body=prefix+new+suffix;bodies.append(body+'\n')
    ev.append({'function':'bhSysCallMonitor.room-arrival-16-tail','source_file':'system.c',
        'source_scope':'complete contiguous case16 checkpoint/PDM-task/display/mode continuation after common flags; not complete Monitor',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':replacements,'wrapper_prefix':prefix,'wrapper_suffix':suffix,'exact_inverse':True,
        'owner':'same live SYS ss_flg/ts_flg/mode and room_sound_resume attempted/failure receipt',
        'adaptation':'source clear0x400 then checked checkpoint; absent snapshot/restore owner remains required and retains prefix; PDM clears task6 suppression before display/mode completion; no arrival replay'})
    patch.extend(difflib.unified_diff(old.splitlines(True),body.splitlines(True),
        fromfile='system.c:bhSysCallMonitor.case16-tail',tofile='file_view.inc:fv_MonitorRoomArrivalTail'))
    handoff_start=monitor.index('        case 10:',monitor.index('    case 1:'))
    handoff_end=monitor.index('        case 20:',handoff_start)
    old=monitor[handoff_start:handoff_end].rstrip()
    special_start=old.index('            else\n')
    special_end=old.index('            SET_SYS_MN_MD',special_start)
    special=old[special_start:special_end].rstrip()
    replacements=[
        ('SET_SYS_MN_MODE(4, 0, 0, 0);',
         'if (!monitor_room_request_publish()) return 0;'),
        (special,'            else\n            {\n                monitor_failure = "Monitor mode1 case10 sdm/reset consumer required";\n                return 0;\n            }'),
        ('SET_SYS_MN_MD(0, 0, 0, 0);', '*mode = 0;'),
    ]
    new=old
    for before,after in replacements:
        if before not in new:raise ValueError('Monitor room handoff source drift')
        new=new.replace(before,after)
    prefix='static int fv_MonitorRoomHandoff(uint32_t *mode)\n{\n    switch ((*mode >> 8) & 255u)\n    {\n'
    suffix='\n    }\n    return monitor_failure == NULL;\n}'
    body=prefix+new+suffix
    bodies.append(body+'\n')
    ev.append({'function':'bhSysCallMonitor.room-handoff-10','source_file':'system.c',
        'source_scope':'mode1 case10 ordinary handoff only; special reset explicitly required',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':replacements,'wrapper_prefix':prefix,'wrapper_suffix':suffix,
        'adaptation':'source ss load-bit retirement then pending mode4 publication then mode1 completion; checked pending ownership; special branch fails after source prefix instead of fabricating sound/reset'})
    patch.extend(difflib.unified_diff(old.splitlines(True),body.splitlines(True),
        fromfile='system.c:bhSysCallMonitor.room-handoff-10',tofile='file_view.inc:fv_MonitorRoomHandoff'))
    # Original outer Monitor kind2, not SoundMonitor's separate mode2.
    door_start=monitor.index('    case 2:\n        switch (sys->mn_md1)')
    door_end=monitor.index('    case 3:\n        switch (sys->mn_md1)',door_start)
    old=monitor[door_start:door_end].rstrip()
    replacements=[
        ('sys->memp = sys->mempb;',
         'if (!monitor_door_arena_defer()) return monitor_failure == NULL;'),
        ('SET_SYS_MN_MODE(4, 0, 0, 0);',
         'if (!monitor_door_room_publish()) return 0;'),
        ('SendSoundCommand(1);',
         'if (!monitor_door_no_rdt_required()) return 0;'),
        # Keep the no-RDT source prefix before the explicit native boundary.
        ('sys->mn_md1 = 3;',
         'sys->mn_md1 = 3;\n                if (!monitor_door_no_rdt_required()) return 0;'),
        ('sys->mn_md1 = 1;', '*mode = (*mode & ~0xff00u) | 0x100u;'),
        ('sys->mn_md1 = 2;', '*mode = (*mode & ~0xff00u) | 0x200u;'),
        ('sys->mn_md1 = 3;', '*mode = (*mode & ~0xff00u) | 0x300u;'),
        ('sys->mn_md1', '((*mode >> 8) & 255u)'),
        ('SET_SYS_MN_MD(0, 0, 0, 0);', '*mode = 0;'),
    ]
    new=old
    for before,after in replacements:
        if before not in new:raise ValueError('Monitor kind2 source drift: '+before)
        new=new.replace(before,after)
    inverse=new
    for before,after in reversed(replacements):inverse=inverse.replace(after,before)
    if inverse!=old:raise ValueError('Monitor kind2 inverse drift')
    prefix='static int fv_MonitorDoorMode(uint32_t *mode)\n{\n    switch (*mode & 255u)\n    {\n'
    suffix='\n    }\n    return monitor_failure == NULL;\n}'
    body=prefix+new+suffix;bodies.append(body+'\n')
    ev.append({'function':'bhSysCallMonitor.mode2','source_file':'system.c',
        'source_scope':'outer kind2 cases0-3; native no-RDT consumer remains explicit required, not full bhSysCallMonitor',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':replacements,'wrapper_prefix':prefix,'wrapper_suffix':suffix,
        'inverse_matches_source':True,
        'adaptation':'single live SYS queue/mode/sdm owner; case0 records checked delayed arena operand, consumed after existing borrower/GPU retirement; gm2 branch publishes checked mode4; no-RDT source flags/submode prefix retained then latched required before task21 can submit departure-room sound'})
    patch.extend(difflib.unified_diff(old.splitlines(True),body.splitlines(True),
        fromfile='system.c:bhSysCallMonitor.mode2',tofile='file_view.inc:fv_MonitorDoorMode'))
    room_start=monitor.index('    case 4:',monitor.index('    case 3:\n        switch (sys->mn_md1)'))
    # Only these two original tail writers have concrete native consumers.
    ice_start=monitor.index('                        if (((sys->stg_no == 9)',room_start)
    ice_end=monitor.index('                        if ((sys->stg_no == 7)',ice_start)
    old=monitor[ice_start:ice_end].rstrip()+'\n\n                        BackColorFlag = 0;'
    replacements=[('sys->stg_no','stage'),('sys->rom_no','room'),
        ('Ps2_ice_flag','sys->room_ice'),('BackColorFlag','sys->back_color_enabled')]
    new=old
    for before,after in replacements:new=new.replace(before,after)
    prefix='static void fv_MonitorRoomVisualFlags(unsigned stage, unsigned room)\n{\n'
    suffix='\n}'
    body=prefix+new+suffix;bodies.append(body+'\n')
    ev.append({'function':'bhSysCallMonitor.room-request-visual-writers','source_file':'system.c',
        'source_scope':'ice branch plus final BackColorFlag write; intervening albinoid/rendertex blocks excluded',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':replacements,'wrapper_prefix':prefix,'wrapper_suffix':suffix,
        'adaptation':'source current-room ice/background owner after accepted request/submode; pending native door target supplies identity; unsupported ice drawing still required'})
    patch.extend(difflib.unified_diff(old.splitlines(True),body.splitlines(True),
        fromfile='system.c:case0.visual-writers',tofile='file_view.inc:fv_MonitorRoomVisualFlags'))
    a=monitor.index('            case 0:',room_start)
    start=monitor.index('                if ((GetReadFileStatus()',a)
    stop=monitor.index('                        if (((sys->stg_no == 9)',start)
    old=monitor[start:stop].rstrip()
    name_start=old.index('                    sprintf(')
    name_end=old.index('                    if (sz != 0)',name_start)
    init_start=old.index('                        bhInitReadRDT();')
    init_end=old.index('                        RequestReadIsoFile(',init_start)
    replacements=[
        (old[name_start:name_end].rstrip(),'                    if (!monitor_room_request_resolve(&sz)) return 0;'),
        (old[init_start:init_end].rstrip(),'                        if (!monitor_room_request_preflight()) return 0;'),
        ('RequestReadIsoFile(sys->mes, sys->rdtp);','if (!monitor_room_demand_request()) return 0;'),
        ('sys->mn_md1 = 1;','*mode = (*mode & ~0xff00u) | 0x100u;\n                        fv_MonitorRoomVisualFlags(room_request_operand.stage, room_request_operand.room);'),
    ]
    new=old
    for before,after in replacements:
        if new.count(before)!=1:raise ValueError('Monitor room request source drift')
        new=new.replace(before,after)
    prefix='static int fv_MonitorRoomRequest(uint32_t *mode)\n{\n    unsigned sz = 0;\n'
    # Complete only the lexical braces around this contiguous source prefix.
    # Platform-specific flag writers and complete bhInitReadRDT are not claimed.
    suffix='\n                    }\n                }\n    return monitor_failure == NULL;\n}'
    body=prefix+new+suffix;bodies.append(body+'\n')
    ev.append({'function':'bhSysCallMonitor.room-request-0-prefix','source_file':'system.c',
        'source_scope':'contiguous mode4 case0 gate/lookup/init-preflight/read/submode prefix only; platform flag tail excluded',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':replacements,'wrapper_prefix':prefix,'wrapper_suffix':suffix,
        'adaptation':'canonical AFS extent/catalog identity and native heap demand; checked non-destructive checkpoint admission replaces init/alignment prefix; destructive initializer explicitly deferred until validated accepted replacement; SYS mode advances only after actual request acceptance'})
    patch.extend(difflib.unified_diff(old.splitlines(True),body.splitlines(True),
        fromfile='system.c:bhSysCallMonitor.room-request-0-prefix',tofile='file_view.inc:fv_MonitorRoomRequest'))
    a=monitor.index('            case 1:',room_start)
    old=monitor[a:monitor.index('            case 2:',a)].rstrip()
    expand_start=old.index('                    FlushCache(0);')
    expand_end=old.index('                    sys->mn_md1 = 2;',expand_start)
    replacements=[
        ('Pad_act[i].be_flag','recvx_title_vibration_active((unsigned)i)'),
        ('--VibWait','--monitor_room_vibration_wait'),
        ('GetReadFileStatus()', 'monitor_room_demand_status()'),
        (old[expand_start:expand_end].rstrip(),'                    if (!monitor_room_demand_expand()) return 0;'),
        ('sys->mn_md1 = 1;','*mode = (*mode & ~0xff00u) | 0x100u;'),
        ('sys->mn_md1 = 2;','*mode = (*mode & ~0xff00u) | 0x200u;'),
    ]
    new=old
    for before,after in replacements:
        if before not in new:raise ValueError('Monitor room expand source drift')
        new=new.replace(before,after)
    prefix='static int fv_MonitorRoomExpand(uint32_t *mode)\n{\n    int i, vibflg;\n    switch ((*mode >> 8) & 255u)\n    {\n'
    suffix='\n    }\n    return monitor_failure == NULL;\n}'
    body=prefix+new+suffix;bodies.append(body+'\n')
    ev.append({'function':'bhSysCallMonitor.room-expand-1','source_file':'system.c',
        'source_scope':'mode4 case1 only; request/init/RDT publication remain checked native services',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':replacements,'wrapper_prefix':prefix,'wrapper_suffix':suffix,
        'adaptation':'source 20-slot vibration scan and byte-wrapping persistent wait before actual persistent ADXF READEND/cache completion and Expand; shared file service alone pumps demand; borrow existing actuator owner; heap demand replaces PS2 cache flush/arena overlay; no full room family claim'})
    patch.extend(difflib.unified_diff(old.splitlines(True),body.splitlines(True),
        fromfile='system.c:bhSysCallMonitor.room-expand-1',tofile='file_view.inc:fv_MonitorRoomExpand'))
    # Original case2 owns the RDT/error -> publication handoff. Heap arena
    # registration is checked independently; no PS2 byte cursor is fabricated.
    a=monitor.index('            case 2:',room_start)
    old=monitor[a:monitor.index('            case 3:',a)].rstrip()
    registration=old[old.index('                sys->memp +='):old.index('                if ((sys->error')].rstrip()
    replacements=[(registration,'                if (!monitor_room_rdt_registered(registration_status)) return 0;'),
        ('sys->mn_md1 = 20;','*mode = (*mode & ~0xff00u) | 0x1400u;'),
        ('sys->mn_md1 = 3;','*mode = (*mode & ~0xff00u) | 0x300u;')]
    new=old
    for before,after in replacements:
        if new.count(before)!=1:raise ValueError('Monitor RDT registration source drift')
        new=new.replace(before,after)
    prefix='static int fv_MonitorRoomRegister(uint32_t *mode, int registration_status)\n{\n    switch ((*mode >> 8) & 255u)\n    {\n'
    suffix='\n    }\n    return monitor_failure == NULL;\n}'
    body=prefix+new+suffix;bodies.append(body+'\n')
    ev.append({'function':'bhSysCallMonitor.room-register-2','source_file':'system.c',
        'source_scope':'mode4 case2 only; native checked RDT projection, no full bhSetRDT or per-list publication claim',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':replacements,'wrapper_prefix':prefix,'wrapper_suffix':suffix,
        'adaptation':'heap RDT receipt replaces PS2 arena increment/bhSetRDT; actual SYS error bit selects20 or3; no txr count invention; earlier host rejection/partial writes preserved'})
    patch.extend(difflib.unified_diff(old.splitlines(True),body.splitlines(True),
        fromfile='system.c:bhSysCallMonitor.room-register-2',tofile='file_view.inc:fv_MonitorRoomRegister'))
    a=monitor.index('            case 3:',room_start)
    a=monitor.index('                if (sys->txr_n > sys->txr_ct)',a)
    end=monitor.index('                else',a)
    old=monitor[a:end].rstrip()
    replacements=[('bhSetMemPvpTexture(sys->txlp[sys->txr_ct], sys->txdp[sys->txr_ct], sys->txloff[sys->txr_ct]);',
        'if (!monitor_room_model_list_publish(sys->txr_ct)) return 0;')]
    new=old
    for before,after in replacements:
        if new.count(before)!=1:raise ValueError('Monitor texture step source drift')
        new=new.replace(before,after)
    prefix='static int fv_MonitorRoomTextureStep(int *pending)\n{\n'
    suffix='\n    *pending = sys->txr_n > sys->txr_ct || published;\n    return 1;\n}'
    # Separate local observation makes the final list consume its own scan;
    # bhFinishRoom runs on the next original else scan, not the upload scan.
    wrapper=prefix+'    const int published = sys->txr_n > sys->txr_ct;\n'
    body=wrapper+new+suffix;bodies.append(body+'\n')
    ev.append({'function':'bhSysCallMonitor.room-texture-step-3','source_file':'system.c',
        'source_scope':'mode4 case3 queued model-list branch only; FinishRoom/tails and immediate effect registration remain adapted',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':replacements,'wrapper_prefix':wrapper,'wrapper_suffix':suffix,
        'adaptation':'live SYS list cursor; checked actual CPU/GPU acceptance before original increment; one list per scan including final list; enhanced fast-load excluded'})
    patch.extend(difflib.unified_diff(old.splitlines(True),body.splitlines(True),
        fromfile='system.c:bhSysCallMonitor.room-texture-step-3',tofile='file_view.inc:fv_MonitorRoomTextureStep'))
    inventory_start=monitor.index('    case 5:\n        switch (sys->mn_md1)')
    inventory_end=monitor.index('    case 6:',inventory_start)
    old=monitor[inventory_start:inventory_end].rstrip()
    branch=old[len('    case 5:\n'):-len('\n        break;')].rstrip()
    backup_start=branch.index('                sys->sbs_sp = sys->memp;')
    backup_end=branch.index('                sys->mn_md1 = 1;',backup_start)
    backup=branch[backup_start:backup_end].rstrip()
    request_start=branch.index('                sys->memp = (unsigned char*)ALIGN_UP',branch.index('        case 1:'))
    request_end=branch.index('                sys->mn_md1 = 2;',request_start)
    request=branch[request_start:request_end].rstrip()
    release_start=branch.index('                if (rom->mdl.texP != NULL)',branch.index('        case 2:'))
    release_end=branch.index('                sys->mn_md1 = 3;',release_start)
    release=branch[release_start:release_end].rstrip()
    replacements=[
        ('switch (sys->mn_md1)','switch ((*mode >> 8) & 255u)'),
        (backup,'                if (!monitor_inventory_room_backup()) return 0;'),
        ('GetReadFileStatus()', 'monitor_inventory_read_status()'),
        ('GetInsideFileSize(sys->itm_partid, 145)', 'monitor_inventory_package_size()'),
        (request,'                if (!monitor_inventory_package_prepare()) return 0;'),
        ('njSetBackColor(0x00000000, 0x00000000, 0x00000000);',
         'movie_background = 0; movie_background_valid = 1;'),
        (release,'                if (!monitor_inventory_room_release()) return 0;'),
        ('SbsTextureInit(3);','if (!monitor_inventory_sbs_initialize()) return 0;'),
        ('ItemTaskCheck();', 'if (!monitor_inventory_enter()) return 0;'),
        ('SET_SYS_MN_MD(0, 0, 0, 0);','*mode = 0;'),
    ]
    for value in (1,2,3,4):
        replacements.append(('sys->mn_md1 = '+str(value)+';',
            '*mode = (*mode & ~0xff00u) | '+hex(value<<8)+'u;'))
    new=branch
    for before,after in replacements:
        if before not in new:raise ValueError('Monitor inventory source drift')
        new=new.replace(before,after)
    prefix='static int fv_MonitorInventoryMode(uint32_t *mode)\n{\n'
    suffix='\n    return monitor_failure == NULL;\n}'
    body=prefix+new+suffix
    bodies.append(body+'\n')
    ev.append({'function':'bhSysCallMonitor.mode5','source_file':'system.c',
        'source_scope':'mode5 source control with persistent checked ITEM145 read/status and case3 publication; room backup/release remain adapted, not full Monitor/resource/GPU closure',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'source_branch_sha256':hashlib.sha256(branch.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':replacements,'wrapper_prefix':prefix,'wrapper_suffix':suffix,
        'adaptation':'SYS owns phases; case1 submits persistent ADXF ITEM145 once, case2 observes its actual READEND without pumping, case3 copies/decodes, original Sbs palette push precedes actual texture binder/GPU; failures preserve accepted prefix and common cold-session refusal; native immutable room backup/release and frame-present fade remain adapted, no full async/draw/arena parity claim'})
    patch.extend(difflib.unified_diff(old.splitlines(True),body.splitlines(True),
        fromfile='system.c:bhSysCallMonitor.mode5',tofile='file_view.inc:fv_MonitorInventoryMode'))
    computer_start=monitor.index('    case 7:\n        switch (sys->mn_md1)')
    computer_end=monitor.index('\n    }\n\n    sys->mn_stack',computer_start)
    old=monitor[computer_start:computer_end].rstrip()
    branch=old[len('    case 7:\n'):-len('\n        break;')].rstrip()
    backup_start=branch.index('            sys->sbs_sp = sys->memp;')
    backup_end=branch.index('            sys->mn_md1 = 1;',backup_start)
    backup=branch[backup_start:backup_end].rstrip()
    request_start=branch.index('                sys->memp = (unsigned char*)ALIGN_UP',branch.index('        case 1:'))
    request_end=branch.index('                sys->mn_md1 = 2;',request_start)
    request=branch[request_start:request_end].rstrip()
    replacements=[
        ('switch (sys->mn_md1)','switch ((*mode >> 8) & 255u)'),
        (backup,'            if (!sp_monitor_backup()) return 0;'),
        ('GetReadFileStatus()', 'sp_monitor_file_status()'),
        ('GetInsideFileSize(sys->sys_partid, 2)', 'sp_monitor_package_size()'),
        (request,'                if (!sp_read_submit()) return 0;'),
        ('njSetBackColor(0x00000000, 0x00000000, 0x00000000);',
         'movie_background = 0; movie_background_valid = 1;'),
        ('rom->mdl.texP != NULL','sp_monitor_has_room_texture()'),
        ('njReleaseTexture(rom->mdl.texP);','if (!sp_monitor_release_room()) return 0;'),
        ('bhGarbageTexture((NJS_TEXMEMLIST*)&tbuf, 256);','if (!sp_monitor_collect()) return 0;'),
        ('Ps2ClearOT();','sp_monitor_clear_ot();'),
        ('bhDrawScreenFade();','if (!sp_monitor_draw_fade()) return 0;'),
        ('sys->ts_flg &= ~0x20000;','sys->ts_flg &= ~0x20000u;'),
        ('SET_SYS_MN_MD(0, 0, 0, 0);','sp_monitor_ready();\n            *mode = 0;'),
    ]
    for value in (1,2,3):
        replacements.append(('sys->mn_md1 = '+str(value)+';',
            '*mode = (*mode & ~0xff00u) | '+hex(value<<8)+'u;'))
    new=branch;operations=[]
    for before,after in replacements:
        offsets=[m.start() for m in re.finditer(re.escape(before),new)]
        if not offsets:raise ValueError('Monitor computer source drift: '+before)
        for offset in reversed(offsets):
            new=new[:offset]+after+new[offset+len(before):]
            operations.append([offset,before,after])
    inverse=new
    for offset,before,after in reversed(operations):
        if inverse[offset:offset+len(after)]!=after:raise ValueError('Monitor computer inverse offset drift')
        inverse=inverse[:offset]+before+inverse[offset+len(after):]
    if inverse!=branch:raise ValueError('Monitor computer inverse differs')
    prefix='static int fv_MonitorComputerMode(uint32_t *mode)\n{\n'
    suffix='\n    return sp_monitor_healthy();\n}'
    body=prefix+new+suffix
    bodies.append(body+'\n')
    ev.append({'function':'bhSysCallMonitor.mode7','source_file':'system.c','complete':False,
        'source_scope':'complete outer mode7 switch over checked native resources; existing Monitor partial extension, not full Monitor or raw arena/device closure',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'source_branch_sha256':hashlib.sha256(branch.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':replacements,'replacement_operations':operations,'exact_inverse':True,
        'wrapper_prefix':prefix,'wrapper_suffix':suffix,
        'caller':'monitor_queue_tick -> sp_monitor_tick -> fv_MonitorComputerMode(&sys->mn_md)',
        'owner':'live SYS mn_md/flags and one room-lifetime computer read/save/frame owner',
        'adaptation':'case0 falls through case1; case2 advances only after actual ADXF READEND/shared status/fade and case3 waits next scan; actual GPU/source suspend and collection precede frame clear/fade capture and ready/queue completion; failure preserves prefix and common refusal; source allocator writes remain bounded host backing services'})
    patch.extend(difflib.unified_diff(old.splitlines(True),body.splitlines(True),
        fromfile='system.c:bhSysCallMonitor.mode7',tofile='file_view.inc:fv_MonitorComputerMode'))
    mode3_start=monitor.index('    case 3:\n        switch (sys->mn_md1)')
    mode3_end=monitor.index('    case 4:',mode3_start)
    original_mode3=monitor[mode3_start:mode3_end].rstrip()
    initial_start=monitor.index('        case 8:',monitor.index('    case 1:'))
    initial_end=monitor.index('        case 10:',initial_start)
    initial_source=monitor[initial_start:initial_end].rstrip()
    expression='plp->wpnr_no + ((sys->ply_id * 30) + 20)'
    for label,name,old in (
        ('mode3','fv_MonitorWeaponMode',original_mode3),
        ('initial-weapon-8-9','fv_MonitorInitialWeapon',initial_source),
    ):
        replacements=[]
        if label=='mode3':
            prefix='    case 3:\n'
            suffix='\n        break;'
            if not old.startswith(prefix) or not old.endswith(suffix):
                raise ValueError('Monitor mode3 arm shape drift')
            branch=old[len(prefix):-len(suffix)].rstrip()
        else:
            replacements.extend([
                ('        case 8:','    switch ((*mode >> 8) & 255u)\n    {\n        case 8:'),
            ])
            branch=old
        replacements.extend([
            ('GetInsideFileSize(sys->sys_partid, '+expression+')',
             'monitor_weapon_read_size()'),
            ('sys->memp = (unsigned char*)ALIGN_UP((int)sys->memp, 64);',
             '/* Host raw read is bounded and offset-aligned by the shared weapon loader. */'),
            ('RequestReadInsideFile(sys->sys_partid, '+expression+', sys->memp);',
             'if (!monitor_weapon_read_submit()) return 0;'),
            ('bhReadWeaponData();', 'if (!monitor_weapon_read_install()) return 0;'),
            ('RequestArmsSoundBank(WpnTab[plp->wpnr_no].snd_wpno);',
             'if (!monitor_weapon_sound_request()) return 0;'),
            ('CheckTransEndSoundBank()', 'monitor_mode3_sound_wait()'),
            ('SET_SYS_MN_MD(0, 0, 0, 0);', '*mode = 0;'),
        ])
        for value in (1,2,9,10):
            replacements.append(('sys->mn_md1 = '+str(value)+';',
                '*mode = (*mode & ~0xff00u) | '+hex(value<<8)+'u;'))
        replacements.append(('switch (sys->mn_md1)','switch ((*mode >> 8) & 255u)'))
        new=branch; used=[]
        for before,after in replacements:
            if before==after or before not in new:continue
            new=new.replace(before,after)
            used.append((before,after))
        if label=='initial-weapon-8-9':new+='\n    }'
        # Mode3 source case1 polls the file owner; a failed install retains its
        # accepted raw/resource prefix and must remain retryable on that state.
        new=new.replace('GetReadFileStatus()', 'monitor_weapon_read_status()')
        used.append(('GetReadFileStatus()', 'monitor_weapon_read_status()'))
        new=new.rstrip()
        body='static int '+name+'(uint32_t *mode)\n{\n'+new+'\n    return monitor_failure == NULL;\n}'
        bodies.append(body+'\n')
        ev.append({'function':'bhSysCallMonitor.'+label,'source_file':'system.c',
            'source_scope':'original bounded switch slice; not complete bhSysCallMonitor',
            'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
            'source_branch_sha256':hashlib.sha256(branch.encode()).hexdigest(),
            'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
            'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
            'replacements':used,'slice_suffix':'\n    }' if label=='initial-weapon-8-9' else '',
            'adaptation':'source order and state writes; mode1/mode3 share persistent ADXF weapon transport, common file service pump and actual READEND; decode/GPU install follows completion; checked failures retain prefix and cold-session refusal; case10 remains native room/reset boundary'})
        patch.extend(difflib.unified_diff(old.splitlines(True),body.splitlines(True),
            fromfile='system.c:bhSysCallMonitor.'+label,tofile='file_view.inc:'+name))
    at=system.index('sz = GetInsideFileSize(sys->itm_partid, sys->sb_rdid - 1);')
    begin=system.rfind('    case 6:',0,at);end=system.index('    case 7:',at)
    old=system[begin:end].rstrip()
    branch=old[len('    case 6:'):].rstrip()
    assert branch.endswith('break;')
    branch=branch[:-len('break;')].rstrip()
    branch=branch.replace('switch (sys->mn_md1)','switch ((*mode >> 8) & 255u)')
    branch=branch.replace('GetInsideFileSize(sys->itm_partid, sys->sb_rdid - 1)','item_load_size(load)')
    branch=branch.replace('sys->sb_rdsz','load->read_size')
    branch=branch.replace('RequestReadInsideFile(sys->itm_partid, sys->sb_rdid - 1, (unsigned char*)sys->sb_rdp);','if (!item_load_read(load)) return;')
    branch=branch.replace('sys->mn_md1 = 1;','*mode = (*mode & ~0xff00u) | 0x100u;')
    branch=branch.replace('(GetReadFileStatus() == 0)', '(item_load_read_status(load) == 0)')
    branch=branch.replace('FileWait','load->wait').replace('datp = sys->sb_rdp;', 'datp = load->read_offset;')
    branch=branch.replace('&& (load->wait == 0)) \n', '&& (load->wait == 0))\n')
    branch=branch.replace('dt = *(int*)datp;', 'dt = item_load_word(load,datp);')
    branch=branch.replace('sys->sb_mlb = datp;', 'load->read_model = item_load_span(load,datp,1);')
    branch=branch.replace('datp += dt;', 'if (datp < load->read_offset || datp-load->read_offset > load->read_size || dt > load->read_size-(datp-load->read_offset)) {load->failure=RECVX_ROOM_TRUNCATED; return;}\n                datp += dt;')
    branch=branch.replace('*(int*)datp & 0x80000000','item_load_word(load,datp) & 0x80000000u')
    branch=branch.replace('(unsigned char*)ALIGN_UP((int)(datp + 4), 32)','(datp + 4u + 31u) & ~(size_t)31u')
    branch=branch.replace('sys->sb_ppp = datp;', 'if (load->failure) return;\n                load->read_texture = item_load_span(load,datp,1);\n                if (load->failure) return;')
    branch=branch.replace('SET_SYS_MN_MD(0, 0, 0, 0);','*mode=0;')
    new='static void fv_MonitorItemRead(ItemDisplayLoadWork *load,uint32_t *mode)\n{\n    size_t sz,datp;\n    uint32_t dt;\n'+branch+'\n}\n'
    if re.search(r'sys->|RequestRead|GetInside|ALIGN_UP|\*\(int\*\)',new):raise ValueError('Unmapped mode6 dependency')
    bodies.append(new)
    ev.append({'function':'bhSysCallMonitor.mode6','source_file':'system.c','source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),'adaptation':'complete mode6 switch; case0 submits persistent arena-backed ADXF once, case1 observes actual READEND without pumping; source FileWait16 and logical sb_rdsz/keep/publication order retained; identity/failure prefix survives until checked cold retirement; no PS2 IOP timing or full Monitor claim'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='system.c:bhSysCallMonitor.mode6',tofile='file_view.inc:MonitorItemRead'))
    # Complete source initialization/publication caller. CPU realization,
    # texture publication and allocator retention remain checked host services.
    old=extract(itemview,'Model_Read_Set')
    new=old.replace('void Model_Read_Set(S_WORK* st)',
        'static void fv_Model_Read_Set(MonitorInventoryWork *st, RecvxItemDisplayResource **owner)')
    for local in ('SITEM* si;', 'DSP_WORK* dw;'):
        new=re.sub(r'^[ \t]*'+re.escape(local)+r'[^\n]*\n','',new,flags=re.M)
    new=new.replace('si = &sitem;','RecvxItemDisplayResource *r=*owner;').replace('swork.statusflg','st->statusflg')
    new=new.replace('bhMlbBinRealize(si->mw.mdl_p, &si->mdl);',
        'if (!item_load_realize(&r)) return;\n        *owner=r;')
    new=new.replace('bhSetMemPvpTexture(si->mdl.texP, si->mw.tex_p, 0);',
        'if (!file_display_publish(r)) return;')
    new=new.replace('si->keep = bhKeepObjWork(&si->mdl, si->keep);',
        'if (!item_load_keep_work(r)) return;')
    new=new.replace('CameraInit();',
        'if (!file_display_service(recvx_item_display_camera_init(r),"CameraInit owner malformed")) return;')
    new=new.replace('si->mw.rdid','r->display_resource_id')
    new=new.replace('dw = &dsptbl[st->itemid];',
        'if (st->itemid>=160u) { file_source_failure="Model_Read_Set item malformed"; return; }\n        const RecvxItemDisplayProfile *dw = &recvx_source_dsptbl[st->itemid];\n        if (dw->hide>=41u || recvx_source_itemflg[dw->hide][2]>=10u) { file_source_failure="Model_Read_Set profile malformed"; return; }')
    for call,replacement in (
        ('FlagErase(si->mdl.objP);','recvx_item_display_clear_flags(r)'),
        ('MdlEvalflagsSet(dw->hide);','recvx_item_display_hide(r,dw->hide)'),
        ('LighterOpen(si->mdl.objP->child->child);','recvx_item_display_lighter_open(r)'),
        ('FileSyu(si->mdl.objP->child);','recvx_item_display_file_pose(r)'),
        ('testf = ModelScaleSet(si, itemflg[dw->hide][3]);','recvx_item_display_scale_set(r,recvx_source_itemflg[dw->hide][3])')):
        new=new.replace(call,'if (!file_display_service('+replacement+',"Model_Read_Set '+call.split('(')[0]+' required")) return;')
    new=new.replace('itemflg[dw->hide][2]','recvx_source_itemflg[dw->hide][2]')
    # The inserted profile guard above is already source-prefixed.
    new=new.replace('recvx_source_recvx_source_', 'recvx_source_')
    for axis,index in (('x',0),('y',1),('z',2)):
        new=new.replace('si->mw.pos.'+axis+' = hoseipos[idx].'+axis+';',
            'r->display_position['+str(index)+'] = recvx_source_hoseipos[idx]['+str(index)+'];')
        new=new.replace('si->mw.a'+axis+'1','r->display_angles['+str(index)+']')
    if re.search(r'\b(SITEM|DSP_WORK|swork|sitem|si|testf|dsptbl|itemflg|hoseipos)\b',re.sub(r'"[^"\n]*"','',new)):
        raise ValueError('Unmapped Model_Read_Set dependency')
    bodies.append(new+'\n')
    ev.append({'function':'Model_Read_Set','source_file':'itemview.c',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'adaptation':'source-completed Monitor transport; checked native CPU realization, GPU/pose/profile services; retained source partial writes and publication gates'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='itemview.c:Model_Read_Set',tofile='file_view.inc:Model_Read_Set'))
    # Complete item draw caller and its MakeTag dependency run on the menu tick.
    # Native services collect read-only draw commands; they do not drive input.
    draw_types=re.search(r'static unsigned int ItemViewTypeTbl\[168\] =\s*(\{.*?\n\});',itemview,re.S).group(1)
    if len(re.findall(r'\b[0-9]+\b',draw_types))!=168:raise ValueError('ItemViewTypeTbl size drift')
    table_evidence.append({'declaration':'ItemViewTypeTbl[168]','sha256':hashlib.sha256(draw_types.encode()).hexdigest()})
    data+='static const unsigned int ItemViewTypeTbl[168] = '+draw_types+';\n'
    ninja=source('src/ps2/veronica/prog/ps2_NinjaCnk.c')
    # Complete EasyMulti point-light setup family used by DrawSubItem.
    # The original work is call-local because this caller overwrites every
    # consumed active light field each tick; no second persistent light owner.
    light_types=''
    for original_type,host_type in (('CNK_LIGHT','ItemDrawSourceLight'),('VU1_COLOR','ItemDrawSourceColor')):
        declaration=re.search(r'typedef struct '+original_type+r'\s*\{.*?\}\s*'+original_type+r';',types,re.S).group()
        light_types+=declaration.replace(original_type,host_type)+'\n'
        table_evidence.append({'declaration':original_type,'sha256':hashlib.sha256(declaration.encode()).hexdigest()})
    defaults=re.search(r'CNK_LIGHT NaCnkLightEm\[6\] = (\{.*?\};)',ninja,re.S).group(1)
    data+='static const ItemDrawSourceLight fv_light_defaults[6] = '+defaults+'\n'
    table_evidence.append({'declaration':'NaCnkLightEm[6]','sha256':hashlib.sha256(defaults.encode()).hexdigest()})
    for symbol in ('NaCnkAmbientFunctionEm','NaCnkAmbientMaterial','NaCnkAmbientEm'):
        defaults_color=re.search(r'VU1_COLOR '+symbol+r'(?: __attribute__\(\(aligned\(64\)\)\))? = (\{[^;]+;)',ninja).group(1)
        data+='static const ItemDrawSourceColor fv_'+symbol+' = '+defaults_color+'\n'
        table_evidence.append({'declaration':symbol,'sha256':hashlib.sha256(defaults_color.encode()).hexdigest()})
    light_names=('njCnkSetEasyMultiLightSwitch','njCnkSetEasyMultiLight',
        'njCnkSetEasyMultiAmbient','njCnkSetEasyMultiLightColor',
        'njCnkSetEasyMultiLightPoint','njCnkSetEasyMultiLightRange','njCnkSetEasyMultiLightMatrices')
    for light_name in light_names:
        old=extract(ninja,light_name)
        new=re.sub(r'void\s+'+light_name+r'\(([^)]*)\)',
            lambda m:'static void fv_'+light_name+'(ItemDrawContext *ctx'+
                (','+m[1] if m[1].strip() not in ('','void') else '')+')',old,count=1)
        new=re.sub(r'\b(?:Int|Float)\b',lambda m:'int' if m[0]=='Int' else 'float',new)
        new=new.replace('NaCnkLighting[1].lLightMax','ctx->light_count')
        new=new.replace('NaCnkLightEm','ctx->lights')
        new=new.replace('NaCnkAmbientFunctionEm','ctx->ambient_function')
        new=new.replace('NaCnkAmbientMaterial','ctx->ambient_material')
        new=new.replace('NaCnkAmbientEm','ctx->ambient')
        new=new.replace('ulState = flag;', 'ulState = (unsigned int)flag;')
        new=new.replace('njCnkSetEasyMultiLightSwitch(0, 1);','fv_njCnkSetEasyMultiLightSwitch(ctx,0,1);')
        new=new.replace('njPushMatrixEx();','if (!file_draw_push(ctx)) return;')
        new=new.replace('njUnitTransPortion(NULL);','file_draw_unit_translation(ctx);')
        new=new.replace('njPopMatrixEx();','file_draw_pop(ctx);')
        new=re.sub(r'njCalcPoint\(NULL, \(NJS_POINT3\*\)&ctx->lights\[lCnt\].fWx, \(NJS_POINT3\*\)&ctx->lights\[lCnt\].fCx\);',
            'file_draw_light_point_matrix(ctx,&ctx->lights[lCnt]);\n                if (ctx->failure) return;',new)
        guard='    if (ctx->failure) return;\n'
        if light_name=='njCnkSetEasyMultiLight':guard+='    if (num<0 || num>6) {ctx->failure=RECVX_ROOM_BAD_ARGUMENT;return;}\n'
        elif light_name=='njCnkSetEasyMultiLightSwitch':guard+='    if (light<0 || light>6 || ctx->light_count<0 || ctx->light_count>6) {ctx->failure=RECVX_ROOM_BAD_ARGUMENT;return;}\n'
        elif light_name in ('njCnkSetEasyMultiLightColor','njCnkSetEasyMultiLightPoint','njCnkSetEasyMultiLightRange'):
            guard+='    if (light<1 || light>6) {ctx->failure=RECVX_ROOM_BAD_ARGUMENT;return;}\n'
        elif light_name=='njCnkSetEasyMultiLightMatrices':guard+='    if (ctx->light_count<0 || ctx->light_count>6) {ctx->failure=RECVX_ROOM_BAD_ARGUMENT;return;}\n'
        new=new.replace('{\n','{\n'+guard,1)
        if re.search(r'\b(?:NJS_\w+|nj\w+|NaCnk\w+)\b',new):raise ValueError('Unmapped light family '+light_name)
        bodies.append(new+'\n')
        ev.append({'function':light_name,'source_file':'ps2_NinjaCnk.c','source_scope':'complete function',
            'source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),
            'adaptation':'call-local original CNK_LIGHT/color work; checked indices; existing matrix services; squared range publication'})
        patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='ps2_NinjaCnk.c:'+light_name,tofile='file_view.inc:'+light_name))
    # Complete original C object rotation order; axis VU assembly remains at
    # the narrow checked matrix service and reuses the shared njSinCos rule.
    matrix_source=source('src/ps2/veronica/prog/ps2_NaMatrix.c')
    old=extract(matrix_source,'njRotateEx')
    new=old.replace('void njRotateEx( Angle *ang, Sint32 lv )',
        'static void fv_njRotateEx(ItemDrawContext *ctx,const int32_t *ang,int lv)')
    for axis,pair in (('X','1,2'),('Y','2,0'),('Z','0,1')):
        new=new.replace('njRotate'+axis+'(NULL,','file_draw_rotate(ctx,'+pair+',')
    if re.search(r'\b(?:NJS_\w+|njRotate[XYZ]|Angle|Sint32)\b',new):raise ValueError('Unmapped njRotateEx dependency')
    bodies.append(new+'\n')
    ev.append({'function':'njRotateEx','source_file':'ps2_NaMatrix.c','source_scope':'complete function',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'adaptation':'const native angle vector; original alternate YXZ/default ZYX call order; shared source-derived njSinCos axis service; existing call-local matrix owner'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='ps2_NaMatrix.c:njRotateEx',tofile='file_view.inc:njRotateEx'))
    old=extract(ninja,'njCnkEasyMultiDrawObjectI')
    new=old.replace('void njCnkEasyMultiDrawObjectI(NJS_CNK_OBJECT* pObject)',
        'static void fv_DrawItemObject(ItemDrawContext *ctx,unsigned pObject)')
    new=new.replace('njCnkSetCurrentDrawMode(1);','file_draw_object_mode(ctx,1);')
    new=new.replace('ulCnkCurrentDrawMode |= 0x4;','ctx->object_mode |= 0x4;')
    new=new.replace('pObject != NULL; pObject = pObject->sibling',
        'pObject != UINT32_MAX; pObject = ctx->resource->pose[pObject].sibling')
    new=new.replace('ulFlags = pObject->evalflags;',
        'if (!file_draw_node_admit(ctx,pObject)) return;\n        ulFlags = ctx->resource->eval_flags[pObject];')
    new=new.replace('njPushMatrixEx();','if (!file_draw_push(ctx)) return;')
    new=new.replace('njTranslateEx((NJS_VECTOR*)&pObject->pos[0]);',
        'file_draw_translate(ctx,ctx->resource->pose[pObject].position[0],ctx->resource->pose[pObject].position[1],ctx->resource->pose[pObject].position[2]);')
    new=new.replace('njRotateEx(pObject->ang, ulFlags & 0x20);','fv_njRotateEx(ctx,ctx->resource->pose[pObject].angles,(int)(ulFlags & 0x20));')
    new=new.replace('njScaleEx((NJS_VECTOR*)&pObject->scl[0]);','file_draw_node_scale(ctx,pObject);')
    new=new.replace('lDrawResult = njCnkDrawModelLocal(pObject->model);',
        'lDrawResult = file_draw_model_result(ctx,pObject,ulFlags);\n            if (ctx->failure) return;')
    new=new.replace('njCnkEasyMultiDrawObjectI(pObject->child);',
        'fv_DrawItemObject(ctx,ctx->resource->pose[pObject].child);\n                if (ctx->failure) return;')
    new=new.replace('njPopMatrixEx();','file_draw_pop(ctx);')
    if re.search(r'\b(NJS_\w+|nj\w+|ulCnkCurrentDrawMode)\b|pObject->',new):
        raise ValueError('Unmapped Ninja item object dependency')
    bodies.append(new+'\n')
    ev.append({'function':'njCnkEasyMultiDrawObjectI','source_file':'ps2_NinjaCnk.c','source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),'adaptation':'checked graph indices; complete source evalflags/child/sibling loop; model clipping-result service remains required for conditional children'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='ps2_NinjaCnk.c:njCnkEasyMultiDrawObjectI',tofile='file_view.inc:fv_DrawItemObject'))
    for name in ('MakeTag','DrawSubItem'):
        old=extract(itemview,name)
        new=old
        if name=='MakeTag':
            new=new.replace('void MakeTag(NJS_CNK_OBJECT* param, unsigned short flg)',
                'static void fv_MakeTag(ItemDrawContext *ctx,unsigned short flg)')
            new=new.replace('NJS_POINT3COL','ItemDrawPolygon').replace('NJS_POINT3','ItemDrawPoint').replace('NJS_COLOR','ItemDrawColor')
            new=new.replace('SearchTag(1);','fv_SearchTag(1);')
            new=new.replace('col[0].argb.b = col[0].argb.g = col[0].argb.r = tagcol;',
                'col[0].argb.b = col[0].argb.g = col[0].argb.r = (unsigned char)tagcol;')
            for i in range(1,4):
                new=new.replace(f'col[{i}].argb.b = col[{i}].argb.g = col[{i}].argb.r = tagcol;',
                    f'col[{i}].argb.b = col[{i}].argb.g = col[{i}].argb.r = (unsigned char)tagcol;')
            new=new.replace('njDrawPolygon3D(&p3c, 4, 32);','if (!file_draw_polygon(ctx,&p3c,4,32)) return;')
        else:
            new=new.replace('void DrawSubItem(S_WORK* st, SITEM* si)',
                'static void fv_DrawSubItem(MonitorInventoryWork *st,RecvxItemDisplayResource *r,ItemDrawContext *ctx)')
            new=new.replace('NJS_MATRIX testtest;', 'float testtest[16];')
            new=new.replace('STCAM_WRK* sc;', 'RecvxItemDisplayCamera* sc;').replace('sc = &st_cam;', 'sc = &r->camera;')
            new=new.replace('DSP_WORK* dw_a;', 'const RecvxItemDisplayProfile* dw_a;').replace('&dsptbl[st->itemid]','&recvx_source_dsptbl[st->itemid]')
            new=new.replace('NJS_POINT3 pos00;', 'ItemDrawPoint pos00;')
            new=new.replace('njGetMatrix(&check);','file_draw_get(ctx,r->source_check);')
            for name_ in ('ang_00','ang_01','ang_02'):
                new=re.sub(r'\b'+name_+r'\b','r->source_'+name_,new)
            new=re.sub(r'\bcheck\[','r->source_check[',new)
            for axis,index in (('x',0),('y',1),('z',2)):
                new=new.replace('vec_00.'+axis,'r->source_vector['+str(index)+']')
                new=new.replace('si->mw.pos.'+axis,'r->display_position['+str(index)+']')
                new=new.replace('si->mw.a'+axis+'1','r->display_angles['+str(index)+']')
            new=new.replace('si->mw.ang[','r->inspection_angles[').replace('si->mw.rdid','r->display_resource_id')
            new=new.replace('testf','r->display_scale')
            # Checked conversions avoid float-to-int UB on malformed matrices.
            new=re.sub(r'\(int\)\(10430\.381f \* (atan2f|asinf|acosf)\(([^;]*?)\)\)',
                r'file_draw_angle(ctx,10430.381f * \1(\2))',new)
            new=new.replace('    r->inspection_angles[0]', '    if (ctx->failure) return;\n    r->inspection_angles[0]',1)
            new=new.replace('    r->source_ang_02[0] = ((r->source_ang_02[0]',
                '    if (ctx->failure) return;\n    r->source_ang_02[0] = ((r->source_ang_02[0]',1)
            for depth in (2,1,0):
                chain='si->mdl.objP->child'+'->sibling'*depth
                slot='ctx->folders['+str(depth)+']'
                new=new.replace('njCnkEasyMultiDrawModel('+chain+'->model);',
                    'if (!file_draw_model(ctx,'+slot+')) return;')
                new=new.replace('MakeTag('+chain+', '+str((0,2,1)[depth])+');',
                    'fv_MakeTag(ctx,'+str((0,2,1)[depth])+');\n            if (ctx->failure) return;')
                new=new.replace(chain+'->ang[','r->pose['+slot+'].angles[')
                new=new.replace('(NJS_POINT3*)'+chain+'->pos','r->pose['+slot+'].position')
            new=new.replace('njCnkEasyMultiDrawObjectI(si->mdl.objP);',
                'file_draw_object_begin(ctx);\n        fv_DrawItemObject(ctx,0);\n        if (ctx->failure) return;')
            new=new.replace('njSetTexture(si->mdl.texP);','if (!file_draw_texture(ctx)) return;')
            new=new.replace('    if (r->display_resource_id == 139) \n    {\n        njPushMatrix(NULL);',
                '    if (r->display_resource_id == 139) \n    {\n        if (!file_draw_folders(ctx)) return;\n        njPushMatrix(NULL);')
            new=new.replace('ViewType = ItemViewTypeTbl[st->itemid];','r->draw_view.view_type = ItemViewTypeTbl[st->itemid];')
            for call in light_names:
                if call=='njCnkSetEasyMultiLightMatrices':continue
                new=re.sub(r'\b'+call+r'\(([^;]*)\);',lambda m:'fv_'+call+'(ctx,'+m[1]+');\n    if (ctx->failure) return;',new)
            new=new.replace('njCnkSetEasyMultiLightMatrices();',
                'fv_njCnkSetEasyMultiLightMatrices(ctx);\n    if (!file_draw_light_publish(ctx)) return;')
        new=new.replace('S_WORK* st;', 'MonitorInventoryWork* st;')
        new=new.replace('st = &swork;', 'st = &inventory_work;')
        new=new.replace('njPushMatrix(NULL);','if (!file_draw_push(ctx)) return;')
        new=new.replace('njPopMatrix(1);','file_draw_pop(ctx);')
        new=new.replace('njSetMatrix(NULL, &sc->rotmat);','file_draw_set(ctx,sc->rotmat);')
        new=new.replace('njGetMatrix(&sc->rotmat);','file_draw_get(ctx,sc->rotmat);')
        new=new.replace('njGetMatrix(&testtest);','file_draw_get(ctx,testtest);')
        new=new.replace('njSetMatrix(NULL, &testtest);','file_draw_set(ctx,testtest);')
        new=new.replace('njMultiMatrix(NULL, &sc->rotmat);','file_draw_multi(ctx,sc->rotmat);')
        new=new.replace('njUnitMatrix(NULL);','file_draw_unit(ctx);')
        new=new.replace('njTransposeMatrix(NULL);','file_draw_transpose(ctx);')
        new=new.replace('njClearMatrix();','file_draw_clear(ctx);')
        new=new.replace('njTranslate(NULL,','file_draw_translate(ctx,').replace('njScale(NULL,','file_draw_scale(ctx,')
        new=new.replace('njCalcPoint(NULL,','file_draw_point(ctx,').replace('njCalcPoint(0,','file_draw_point(ctx,')
        for axis,pair in (('X','1,2'),('Y','2,0'),('Z','0,1')):
            new=new.replace('njRotate'+axis+'(NULL,','file_draw_rotate(ctx,'+pair+',')
        if re.search(r'\b(NJS_\w+|nj\w+|si|sitem|st_cam|S_WORK|SITEM|ViewType)\b',new):
            raise ValueError('Unmapped item draw dependency: '+name)
        bodies.append(new+'\n')
        ev.append({'function':name,'source_file':'itemview.c','source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),'adaptation':'complete source caller; bounded call-local matrix and derived draw services; existing resource/menu/SYS owners'})
        patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='itemview.c:'+name,tofile='file_view.inc:'+name))
    # Storage-box family shares live S_WORK/SYS inventory and the existing
    # cursor. Import the original PARTS/atlas tables, never another item array.
    box_groups=['parts_04b','parts_05b','parts_07b','parts_09b','parts_11b',
                'parts_15b','parts_16b','parts_17b','parts_18b','parts_21b','parts_03b']
    for symbol in [g for g in box_groups if g]+['parts_14b','parts_19b','parts_20b','parts_01','parts_02','parts_03','parts_04','parts_16','parts_18','parts_20','parts_09','parts_21']:
        if re.search(r'\b'+symbol+r'\[',data):continue
        if symbol in ('parts_18','parts_21'):
            data+='static RecvxInventoryMenuAtlas '+symbol+('[16];\n' if symbol=='parts_18' else '[8];\n')
            continue
        match=re.search(r'(?:PARTS|NJS_TEXANIM) '+symbol+r'\[\d+\]\s*=\s*\{',sub)
        if not match:raise ValueError('Missing box table '+symbol)
        end=sub.index('};',match.start())+2
        table=sub[match.start():end]
        adapted,replacements=portable_parts_table(table) if table.startswith('PARTS ') else (table,[])
        adapted=adapted.replace('NJS_TEXANIM','RecvxInventoryMenuAtlas').replace('PARTS','RecvxFilePart')
        if replacements:
            patch.extend(difflib.unified_diff(table.splitlines(True),adapted.splitlines(True),
                fromfile='sub1.c:'+symbol,tofile='file_view.inc:'+symbol))
        data+=adapted+'\n'
        table_evidence.append({'declaration':symbol,'sha256':hashlib.sha256(table.encode()).hexdigest(),
            'generated_sha256':hashlib.sha256(adapted.encode()).hexdigest(),'replacements':replacements})
    data+='static RecvxFilePart *fv_itembox[11]={'+','.join(g or 'NULL' for g in box_groups)+'};\n'
    # ITEM_WORK is max/cmb/type. Reuse the common projections below instead
    # of publishing a second positional record with a different field order.
    match=re.search(r'short standard\[3\]\[2\]\s*=\s*(\{.*?\n\});',sub,re.S)
    if not match:raise ValueError('Missing standard item table')
    data+='static const short fv_box_standard[3][2]='+match[1]+';\n'
    decl+='static void fv_ItemBoxChange(MonitorInventoryWork *st,unsigned short ibcsr);\n'
    decl+='static RecvxFilePart *fv_BulletSet(MonitorInventoryWork *st,RecvxFilePart *pb1,RecvxFilePart *pb2,unsigned int itemid,unsigned short mode);\n'
    # Entire status-group visibility loop; no renderer-side status controller.
    sprite=extract(sub,'SpriteOnOff')
    start=sprite.index('    num1 = 0;')
    end=sprite.index('    if ((sys->cb_flg & 0x40000))',start)
    old=sprite[start:end]
    replacements=[('swork.statusflg','st->statusflg'),
        ('sitem.mw.rdid','display_id'),('atr &= ~0x20;','atr &= 0xdfu;')]
    new=old
    for before,after in replacements:
        if before not in new:raise ValueError('Status visibility source drift: '+before)
        new=new.replace(before,after)
    body='static void fv_StatusVisibility(MonitorInventoryWork *st,unsigned display_id)\n{\n    unsigned char num1;\n'+new+'}'
    bodies.append(body+'\n')
    ev.append({'function':'SpriteOnOff.status-visibility','source_file':'sub1.c',
        'source_scope':'complete contiguous status-group visibility loop; not complete SpriteOnOff',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':replacements,
        'adaptation':'live menu/PARTS; existing SITEM load resource id passed explicitly; bounded sentinel admission before source loop; equivalent byte clear mask for MSVC'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile='sub1.c:SpriteOnOff.status-visibility',tofile='file_view.inc:StatusVisibility'))
    sprite=extract(sub,'SpriteOnOff')
    old=sprite[sprite.index('    switch (st->subscreenmode)'):sprite.index('    if (st->subscreenmode != 0x80)')].rstrip()
    replacements=[('st->ips1 - 3','(int)st->ips1 - 3'),
        ('bhFontScaleSet(0.95f, 1.0f, 1.0f);','if (!file_name_scale(0.95f,1.0f,1.0f)) return 0;'),
        ('bhFontScaleSet(1.0f, 1.0f, 1.0f);','if (!file_name_scale(1.0f,1.0f,1.0f)) return 0;'),
        ('bhDispItemName(&ipos, itemid, 0, 0, -pb->pos[2]);','if (!file_name_submit(&ipos,itemid,-pb->pos[2],st->bxp[ips2])) return 0;'),
        ('bhDispItemName(&mpos, itemid, 0, 0, -1.0f);','if (!file_name_submit(&mpos,itemid,-1.0f,st->pip[st->listcsr_0])) return 0;'),
        ('swork.statusflg','st->statusflg')]
    # Source ips2 is short, while its admitted domain is -3..127 before masking.
    # A host int local retains these operations without implicit MSVC narrowing.
    new=old
    for before,after in replacements:
        if before not in new:raise ValueError('Source name switch drift '+before)
        new=new.replace(before,after)
    for literal in ['0x80000000','0x180000','0x100000','0x40000']:
        new=re.sub(re.escape(literal)+r'\b',literal+'u',new);replacements.append((literal,literal+'u'))
    prelude='static int fv_SpriteNames(MonitorInventoryWork *st)\n{\n    RecvxFilePoint2 mpos,ipos;\n    RecvxFilePart *pb=parts_20b;\n    unsigned short itemid;\n    unsigned num1;\n    int ips2;\n    mpos.x=16.0f+cen_pos[6][0];mpos.y=10.0f+cen_pos[6][1];\n'
    body=prelude+new+'\n    return 1;\n}'
    bodies.append(body+'\n')
    ev.append({'function':'SpriteOnOff.names','source_file':'sub1.c','source_scope':'complete contiguous name switch including box fallthrough and scale restore; selected/cursor/Kazu/OT remain separate',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),'replacements':replacements,
        'adaptation':'live work/parts; checked ordered call-time style/name services; bounded int ips2 replaces short arithmetic; partial writes retained'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='sub1.c:SpriteOnOff.names',tofile='file_view.inc:SpriteNames'))
    # Original SpriteOnOff box-content scan. The host admits the storage alias
    # before executing this slice; ordinary visibility/Kazu remain separate.
    sprite=extract(sub,'SpriteOnOff')
    start=sprite.index('    if ((sys->cb_flg & 0x40000))')
    end=sprite.index('    if (st->subcsr != 3)',start)
    old=sprite[start:end]
    new=old
    body='static void fv_BoxContentSet(MonitorInventoryWork *st)\n{\n    unsigned int num1;\n'+new+'}\n'
    bodies.append(body)
    ev.append({'function':'SpriteOnOff.box-content','source_file':'sub1.c',
        'source_scope':'complete contiguous box-content scan only; not complete SpriteOnOff',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.rstrip().encode()).hexdigest(),
        'replacements':[],
        'adaptation':'original scan body unchanged; admitted live SYS.itm box alias and parts15; original callback capacity and reverse read/write order'})
    patch.extend(difflib.unified_diff(old.splitlines(True),body.splitlines(True),
        fromfile='sub1.c:SpriteOnOff.box-content',tofile='file_view.inc:BoxContentSet'))
    # The primary PS2 upstream now contains the complete matched ItemBoxChange.
    # Compare with the reviewed reference, but adopt the primary source body.
    reference=ROOT/'deps/sources/recvx-enhanced-port'
    reference_pin='3c8f8e9c8229d733ab6f558705ecfbc141c65641'
    if source_pin("recvx-enhanced-port")!=reference_pin:
        raise ValueError('Review ItemBoxChange PS2 reference pin')
    reference_body=extract(enhanced_source("src/ps2/veronica/prog/sub1.c"),'ItemBoxChange')
    primary_body=extract(sub,'ItemBoxChange')
    # Enhanced adds TARGET_PC special slots and optional BioRand box rules. Keep the PS2
    # branch baseline; do not import those optional gameplay changes.
    if hashlib.sha256(primary_body.encode()).hexdigest()!='c0f35d35a0b059fc98042f5415ac992dc6c1dbaec575f090e34586463de5df90':
        raise ValueError('Review matched primary ItemBoxChange source hash')
    if hashlib.sha256(reference_body.encode()).hexdigest()!='27d4a02ea3db3b4df336f8ccfe61d726486d9806d18007abb3862d6e602d63b5':
        raise ValueError('Review enhanced ItemBoxChange optional-rule divergence')
    for name in ('ItemBoxInit','ItemBoxChange','ItemBox','BorderLineSet','ItemBoxIconSet','ItemSet','BulletSet','KazuSet','ArmsSet','SidePackSet'):
        old=extract(sub,name)
        adopted=old
        new=adopted.replace('S_WORK','MonitorInventoryWork').replace('PARTS','RecvxFilePart').replace('NJS_TEXANIM','RecvxInventoryMenuAtlas')
        new=re.sub(r'\b'+name+r'\b','fv_'+name,new)
        new=new.replace('swork.statusflg','st->statusflg').replace('sys->st_flg','sys->state_flags')
        new=re.sub(r'\bsakai\b','st->sakai',new)
        new=re.sub(r'\bitembox\b','fv_itembox',new).replace('itemdata[','fv_box_items[').replace('combidata[','fv_combidata[').replace('standard[','fv_box_standard[')
        new=new.replace('st->color00','st->cursor_brightness').replace('st->colorcount','st->cursor_colorcount')
        new=new.replace('CursorInit(testset[15], sprset[9], st);','fv_CursorInit(parts_15,parts_09b,st,fv_box_items[(st->pip[2]>>16)&255u].type);')
        new=new.replace('StatusCancel(st);','fv_StatusCancel(st);').replace('ItemBoxChange(st,','fv_ItemBoxChange(st,')
        new=new.replace('fv_ItemBoxChange(st, st->ips1);','fv_ItemBoxChange(st, (uint16_t)st->ips1);')
        new=new.replace('BulletSet(st,','fv_BulletSet(st,')
        new=new.replace('CallSystemSe(', 'file_sound(').replace('ABS(st->number)','abs(st->number)')
        new=re.sub(r'bhSetMessage\(1, (\d+)\);',r'if (!file_set_message(\1)) return;',new)
        new=new.replace('njSetTexture(&st->subtx_list);','/* Snapshot selects the existing inventory atlas. */')
        if name=='ItemBoxInit':
            new=new.replace('pb->pos[1] = (38 * num1) + 31;', 'pb->pos[1] = (float)((38 * num1) + 31);')
        if name=='SidePackSet':
            new=new.replace('void fv_SidePackSet()', 'void fv_SidePackSet(void)')
        if name=='ItemBoxChange':
            # All four nonzero lt_c3 assignments also assign itemid3, and
            # its only read is gated by lt_c3. Make the inactive temporary
            # explicit for MSVC's conservative flow analysis; active transfers
            # still use the original branch assignments below.
            declaration='unsigned int itemid1, itemid2, itemid3;'
            if new.count(declaration)!=1:raise ValueError('ItemBoxChange temporary declaration drift')
            new=new.replace(declaration,'unsigned int itemid1, itemid2, itemid3 = 0;')
            new=new.replace('plp->mode3','player_actor.mode[3]').replace('plp->wpnr_no','player_weapon')
            # This field is unsigned in the pinned low-match body, which
            # makes its >=0 check tautological. Validate the signed table
            # offset before using the shared, already adopted Combi_01.
            new=new.replace('bullet = fv_box_items[id2].cmb;', 'bullet = (uint16_t)fv_box_items[id2].cmb;')
            new=new.replace('if (bullet >= 0)','if (fv_box_items[id2].cmb >= 0)')
            new=new.replace('Combi_01(x, &st->bxp[ibcsr], &st->pip[num1]);','if(!file_box_recipe(x)) return;\n                    (void)fv_Combi_01(st,(short)x,&st->bxp[ibcsr],&st->pip[num1]);')
            new=new.replace('*(int*)&sys->mn_mode0 = 3;', 'if (!monitor_queue_publish(3u, \"queue.itembox\")) { file_source_failure = monitor_failure; return; }')
        if name=='BorderLineSet':
            for symbol,field in [('colset','box_border_color'),('flg1','box_border_falling'),('flg2','box_border_tick')]:
                new=new.replace('    static unsigned char colset;','').replace('    static unsigned char flg1, flg2;','')
                new=re.sub(r'\b'+symbol+r'\b','st->'+field,new)
            new=new.replace('NJS_POINT2COL','FileBoxPointColor').replace('NJS_POINT2','FileBoxPoint').replace('NJS_COLOR','FileBoxColor')
            new=new.replace('njDrawLine2D(p2c, num1 / 2, -20.9f, 0);','file_box_lines(st,p2c,num1/2u);')
        if name=='ItemBoxIconSet':
            new=new.replace('BorderLineSet(st, border, ypos);','fv_BorderLineSet(st,(unsigned char)border,ypos);')
            # Retain the source scrollbar's integer truncation before storing
            # the exact, bounded pixel coordinate in the native float field.
            new=new.replace('parts_15b[27].pos[1] = (int)(', 'parts_15b[27].pos[1] = (float)(int)(')
        if name=='KazuSet':
            # Ordinary flg1 leaves MWCC's s1/s2 counters unset. The US
            # scheduler snapshots preserve s2=0; SpriteOnOff supplies
            # s1=parts_20b, so that loop is empty. Make only this undefined
            # local range deterministic, retaining the source terminator and
            # all explicit ordinary/box ranges. See the hash-bound evidence
            # in ps2_inventory_kazu_empty_range_20261030.md.
            new=new.replace('RecvxFilePart* pb, *pb99;', 'RecvxFilePart *pb = NULL, *pb99 = NULL;')
            new=new.replace('unsigned int num1, num2;', 'unsigned int num1 = 0, num2 = 0;')
            new=new.replace('    itemid = 0;', '    if (flg>1u) { file_source_failure="KazuSet flag malformed"; return; }\n    itemid = 0;',1)
        if name in ('ItemSet','BulletSet','ArmsSet'):
            new=new.replace('{\n','{\n    (void)'+{'ItemSet':'flg','BulletSet':'st','ArmsSet':'wpnr_no'}[name]+';\n',1)
        if name=='BulletSet':
            # BulletSet draws inventory, box and equipped quantities. Preserve
            # the packed word and source infinity bit, including when disabled.
            needle='    bullettype0 &= 0x7000;'
            if new.count(needle)!=1:raise ValueError('BulletSet caliber drift')
            new=new.replace(needle,'    if (recvx_actor_infinite_ammo() && ((itemid>=1u && itemid<=11u && itemid!=8u) || (itemid>=32u && itemid<=34u) || itemid==131u || itemid==142u)) mugen=0x800;\n'+needle)
            # Retain the retired native quantity helper's accepted numeric
            # range. Overlarge hundreds must not become percent/infinity glyphs.
            new=new.replace('    if (!mugen)',
                '    if (!mugen && ((fv_box_items[itemid].type&0x1800u)==0x800u) && bullet>999) { file_source_failure="BulletSet quantity value malformed"; return pb1; }\n    if (!mugen)',1)
            if new.count('            bltnum[0] = bullet / (fv_box_items[itemid].max / 100);')!=1:raise ValueError('BulletSet percentage expression drift')
            new=new.replace('            bltnum[0] = bullet / (fv_box_items[itemid].max / 100);',
                '            if (bullet / (fv_box_items[itemid].max / 100)>999) { file_source_failure="BulletSet quantity value malformed"; return pb1; }\n            bltnum[0] = bullet / (fv_box_items[itemid].max / 100);')
            # Check each actual emission, preserving earlier source writes and
            # reserving the caller's terminator in its original live array.
            emission='            pb1->pos[0] = pb2->pos[0] + (num3 * 10);'
            if new.count(emission)!=1:raise ValueError('BulletSet emission drift')
            new=new.replace(emission,'            if (!file_quantity_part(pb1,bltnum[num2])) return pb1;\n'+emission)
            new=new.replace('short num1, num2, num3, num4;', 'short num1 = 0, num2, num3, num4;')
            new=new.replace('    if (!mugen)',
                '    if (!mugen && ((fv_box_items[itemid].type&0x1800u)!=0x800u && (fv_box_items[itemid].type&0x1800u)!=0x1000u)) { file_source_failure="BulletSet quantity format required"; return pb1; }\n    if (!mugen)',1)
            new=new.replace('bullet = bullettype;',
                'bullet = bullettype;\n    if (((fv_box_items[(itemid>>16)&255u].type&0x1800u)==0x1000u) && fv_box_items[(itemid>>16)&255u].max<100u) { file_source_failure="BulletSet quantity divisor malformed"; return pb1; }')
            new=re.sub(r'(bltnum\[\d\]) = ([^;\n]+);',r'\1 = (uint16_t)(\2);',new)
        variables={}
        for kind,narrow in (('unsigned short','uint16_t'),('unsigned char','uint8_t'),('short','int16_t')):
            for declaration in re.findall(r'(?m)^[ \t]+'+kind+r' ([^;]+);',new):
                for var in declaration.split(','):
                    if re.fullmatch(r'\w+',var.strip()):variables[var.strip()]=narrow
        for var,narrow in variables.items():
            new=re.sub(r'(?<![\w.>])'+re.escape(var)+r'\s+= ([^;\n]+);',lambda m:var+' = ('+narrow+')('+m[1]+');',new)
        # Keep the two for-initializer writes separate: casting their comma
        # expression as a whole would initialize num1 to max instead of zero.
        new=new.replace('for (num1 = (uint16_t)(0, bmax = (uint8_t)(max));',
            'for (bmax = (uint8_t)max, num1 = 0;')
        for target,narrow in [('st->itemid','uint16_t'),('st->ips1','int16_t'),('st->ipsdisp','int16_t'),('st->sakai','uint16_t'),('pb->anim','char'),('pb1->anim','char'),('parts_15b[22].anim','char')]:
            new=re.sub(re.escape(target)+r'\s*= ([^;\n]+);',lambda m:target+' = ('+narrow+')('+m[1]+');',new)
        # NJS_TEXANIM fields are signed short in the native menu projection.
        for field in ('u1','u2','v1','v2','sx','sy'):
            new=re.sub(r'((?:pa|parts_09\[\d+\])(?:->|\.)'+field+r') = ([^;\n]+);',r'\1 = (short)(\2);',new)
        # A service rejection terminates this original caller at the seam.
        # Preserve prior source writes; do not continue into later state/PARTS.
        checked_box_calls={
            'ItemBox':{'file_sound':19,'fv_ItemBoxChange':1},
            'ItemBoxIconSet':{'fv_BorderLineSet':1},
            'KazuSet':{'fv_BulletSet':2},
            'ArmsSet':{'fv_BulletSet':1},
        }.get(name,{})
        for callee,expected in checked_box_calls.items():
            pattern=r'(?m)^([ \t]*)([^;\n]*\b'+callee+r'\([^;\n]*\);)([ \t]*)$'
            if len(re.findall(pattern,new))!=expected:
                raise ValueError(name+' checked call source drift: '+callee)
            new=re.sub(pattern,lambda m:m[1]+m[2]+m[3]+'\n'+m[1]+'if (file_source_failure) return;',new)
        box_fields={'type':'recvx_source_inventory_item_types',
                    'max':'recvx_source_inventory_item_max','cmb':'fv_item_cmb'}
        new=re.sub(r'fv_box_items\[(.*?)\]\.(type|max|cmb)',
            lambda m:box_fields[m[2]]+'['+m[1]+']',new)
        if re.search(r'\b(S_WORK|swork|plp|itemdata|fv_box_items|combidata|standard|ItemBoxChange|CursorInit|StatusCancel|nj(?!ClipZ\b)\w+|bhSetMessage)\b',new):raise ValueError('Unmapped box dependency '+name)
        new='static '+new
        bodies.append(new+'\n')
        ev.append({'function':name,'source_file':'sub1.c',**({'checked_failure_calls':checked_box_calls} if checked_box_calls else {}),'source_sha256':hashlib.sha256(old.encode()).hexdigest(),'adopted_sha256':hashlib.sha256(adopted.encode()).hexdigest(),'reference_pin':reference_pin if name=='ItemBoxChange' else None,'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),'adaptation':'live SYS itm slices, existing menu/cursor, checked recipes, explicit native narrowing; common item type/max/cmb projections, no box-specific positional table; ItemBoxChange uses complete matched primary PS2 body, enhanced special-slot and BioRand box rules remain reference-only'})
        if name=='KazuSet':
            ev[-1]['caller_domain']='ordinary flg0; box flg0/1; ordinary flg1 empty range with source terminator retained'
            ev[-1]['portability_evidence']='docs/research/native/ps2_inventory_kazu_empty_range_20261030.md; US ELF caller s1=parts_20b and ten historical scheduler s2=0 snapshots; not a whole-program register proof'
        if name=='BulletSet':
            ev[-1]['native_write_admission']='per actual glyph emission: live parts19b/21b span with reserved terminator and glyph0..11; prior writes retained'
        patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='sub1.c:'+name,tofile='file_view.inc:'+name))
    # The entire case1 arm, including all five alternatives and its common
    # tail. This is a named StatusMain slice, not complete root adoption.
    status=extract(sub,'StatusMain')
    # Original adjacent selected-identity and cursor dispatch owner. Read
    # admission occurs at the source read, never a replacement success path.
    sprite=extract(sub,'SpriteOnOff')
    start=sprite.index('    if (!(st->subscreenmode & 0x88))')
    end=sprite.index('    switch (st->subscreenmode)',start)
    old=sprite[start:end].rstrip()
    replacements=[
        ('        st->itemid = (unsigned char)(st->pip[st->listcsr_0] >> 16);',
         '        if (!file_sprite_selected_admit(st)) return 0;\n        st->itemid = (uint16_t)(unsigned char)(st->pip[st->listcsr_0] >> 16);'),
        ('CursorSet(st);','if (!monitor_inventory_cursor_set_tick()) return 0;')]
    new=old
    for before,after in replacements:
        if new.count(before)!=1:raise ValueError('Sprite identity/cursor source drift '+before)
        new=new.replace(before,after)
    body='static int fv_SpriteIdentityCursor(MonitorInventoryWork *st)\n{\n'+new+'\n    return 1;\n}'
    bodies.append(body+'\n')
    ev.append({'function':'SpriteOnOff.identity-cursor','source_file':'sub1.c',
        'source_scope':'complete contiguous selected-id assignment and cursor dispatch; source predicates/order; not full SpriteOnOff',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),'replacements':replacements,
        'adaptation':'existing live work/parts; exact source gate; checked read/service failure; bounded uchar-to-uint16 itemid; no visibility/identity writeback'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile='sub1.c:SpriteOnOff.identity-cursor',tofile='file_view.inc:SpriteIdentityCursor'))
    # Complete FILE switch arm: reader control, paired motion, original backing
    # predicate. Attachments and folder-selection return remain host adaptations.
    start=status.index('    case 0x80:')+len('    case 0x80:\n')
    stop=status.index('        break;\n    }',start)
    old=status[start:stop].rstrip()
    replacements={
        'ControlFileView();':'fv_ControlFileView();\n            if (file_source_failure) return 0;',
        'SpriteH(st);\n        SpriteUV(st);':'if (!monitor_inventory_motion_tick()) return 0;',
        'MultiWindowBack();':'if (!monitor_inventory_window_tick()) return 0;',
        'swork.statusflg':'st->statusflg',
        'fvwork.afsmode':'fv->afsmode',
    }
    new=old
    for before,after in replacements.items():
        expected=2 if before=='swork.statusflg' else 1
        if new.count(before)!=expected:raise ValueError('StatusMain FILE source drift: '+before)
        new=new.replace(before,after)
    body='static int fv_StatusMainFile(MonitorInventoryWork *st, FV_WORK *fv)\n{\n'+new+'\n    return 1;\n}'
    bodies.append(body+'\n')
    ev.append({'function':'StatusMain.case80-arm','source_file':'sub1.c',
        'source_scope':'complete case80 switch arm only; not complete StatusMain',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':list(replacements.items()),
        'adaptation':'existing live S_WORK/FV_WORK and checked source reader/motion/backing; failure propagation preserves partial writes; attachment/selection remain adapted'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile='sub1.c:StatusMain.case80-arm',tofile='file_view.inc:StatusMainFile'))
    # Complete pickup and box switch arms, retaining pre-call guard evaluation.
    # The shared motion service suppresses UV precisely for the box screen.
    for label,next_label,name,replacements in (
        ('0x8','0x4','StatusMainPickup',{
            'SpriteH(st);\n        SpriteUV(st);':'if (!monitor_inventory_motion_tick()) return 0;',
            'GetItem(st);':'if (!monitor_pickup_confirmation_tick()) return 0;',
            'MultiWindowBack();':'if (!monitor_inventory_window_tick()) return 0;',
            'swork.statusflg':'st->statusflg',
        }),
        ('0x4','0x80','StatusMainBox',{
            'SpriteH(st);':'if (!monitor_inventory_motion_tick()) return 0;',
            'ItemBox(st);':'if (!monitor_box_tick()) return 0;',
            'swork.statusflg':'st->statusflg',
        }),
    ):
        start=status.index('    case '+label+':')+len('    case '+label+':\n')
        stop=status.index('        break;\n    case '+next_label+':',start)
        old=status[start:stop].rstrip()
        new=old
        for before,after in replacements.items():
            expected=3 if label=='0x8' and before=='swork.statusflg' else 1
            if new.count(before)!=expected:raise ValueError(name+' source drift: '+before)
            new=new.replace(before,after)
        body='static int fv_'+name+'(MonitorInventoryWork *st)\n{\n'+new+'\n    return 1;\n}'
        bodies.append(body+'\n')
        ev.append({'function':'StatusMain.case'+label[2:]+'-arm','source_file':'sub1.c',
            'source_scope':'complete case'+label[2:]+' switch arm only; not complete StatusMain',
            'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
            'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
            'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
            'replacements':list(replacements.items()),
            'adaptation':'existing live menu and checked motion/pickup/box/backing services; source guard order and partial writes retained'})
        patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
            fromfile='sub1.c:StatusMain.case'+label[2:]+'-arm',tofile='file_view.inc:'+name))
    # Complete ordinary arm: one mode controller, then original visual tail.
    # A controller changing screen/mode must not reselect another arm this tick.
    start=status.index('    case 0x2:')+len('    case 0x2:\n')
    stop=status.index('        break;\n    case 0x8:',start)
    old=status[start:stop].rstrip()
    replacements={
        'CursorMove(st);':'if (!monitor_inventory_cursor_move_tick()) return 0;',
        'MainCommand(st);':'if (!monitor_inventory_main_command_tick()) return 0;',
        'ItemCommand(st);':'if (!monitor_inventory_command_tick()) return 0;',
        'ItemView();':'if (!monitor_inventory_item_view_tick()) return 0;',
        'SpriteH(st);\n        SpriteUV(st);':'if (!monitor_inventory_motion_tick()) return 0;',
        'PulseMain();':'if (!monitor_inventory_pulse_service()) return 0;',
        'MultiWindowBack();':'if (!monitor_inventory_window_tick()) return 0;',
        'KazariAnim();':'if (!monitor_inventory_decoration_service()) return 0;',
        'swork.statusflg':'st->statusflg',
    }
    new=old
    for before,after in replacements.items():
        expected=4 if before=='swork.statusflg' else 1
        if new.count(before)!=expected:raise ValueError('StatusMain ordinary arm source drift: '+before)
        new=new.replace(before,after)
    body='static int fv_StatusMainOrdinary(MonitorInventoryWork *st)\n{\n'+new+'\n    return 1;\n}'
    bodies.append(body+'\n')
    ev.append({'function':'StatusMain.case2-arm','source_file':'sub1.c',
        'source_scope':'complete case2 switch arm only; not complete StatusMain',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':list(replacements.items()),
        'adaptation':'live menu; checked existing mode-controller/motion/pulse/backing/decoration services; source guard order and partial writes retained; attachment/common render tail remain adapted'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile='sub1.c:StatusMain.case2-arm',tofile='file_view.inc:StatusMainOrdinary'))
    # Preserve the continuous source switch labels and breaks. Entry case1 is
    # admitted separately so its accepted initialization never falls through.
    start=status.index('    case 0x2:')
    stop=status.index('    if (!(st->subscreenmode & 0x4))',start)
    old=status[start:stop].rstrip()
    if not old.endswith('    }'):raise ValueError('StatusMain continuous switch end drift')
    old=old[:-len('    }')].rstrip()
    replacements={}
    for label,next_label,call in (
        ('0x2','0x8','monitor_inventory_ordinary_tick()'),
        ('0x8','0x4','fv_StatusMainPickup(st)'),
        ('0x4','0x80','fv_StatusMainBox(st)'),
        ('0x80',None,'fv_StatusMainFile(st,fv)'),
    ):
        begin=old.index('    case '+label+':')+len('    case '+label+':\n')
        end=old.index('        break;',begin) if next_label is None else old.index('        break;\n    case '+next_label+':',begin)
        replacements[old[begin:end].rstrip()]='        if (!'+call+') return 0;'
    new=old
    for before,after in replacements.items():
        if new.count(before)!=1:raise ValueError('StatusMain continuous arm source drift')
        new=new.replace(before,after)
    prelude='static int fv_StatusMainContinuous(MonitorInventoryWork *st, FV_WORK *fv)\n{\n    switch (st->subscreenmode & 0xBF)\n    {\n'
    suffix='\n    default:\n        monitor_failure="StatusMain animation screen owner required";\n        return 0;\n    }\n    return 1;\n}'
    body=prelude+new+suffix
    bodies.append(body+'\n')
    ev.append({'function':'StatusMain.continuous-dispatch','source_file':'sub1.c',
        'source_scope':'all four continuous switch arms; existing checked arm services; case1/common tail separate, not complete StatusMain',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':list(replacements.items()),
        'adaptation':'original labels/breaks; existing ordinary admission and complete pickup/box/FILE arms; explicit unsupported default; host attachment admission/retirement retained'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile='sub1.c:StatusMain.continuous-dispatch',tofile='file_view.inc:StatusMainContinuous'))
    # Contiguous common-tail prefix only. Model and SpriteOnOff/draw ownership
    # remain explicit adapters beyond this checked source scheduling boundary.
    start=status.index('    if (!(st->subscreenmode & 0x4))',status.index('    case 0x80:'))
    stop=status.index('    if (*(int*)&sys->mn_md0 == 0)',start)
    old=status[start:stop].rstrip()
    replacements={
        'WindowJyoutai(st);':'if (!monitor_inventory_label_tick()) return 0;',
        'BGFadeIn();\n    BGFadeOut();':'if (!monitor_inventory_background_service()) return 0;',
        'ItemCommandErase(st, 0);':'if (!monitor_inventory_command_erase_tick()) return 0;',
        'swork.statusflg':'st->statusflg',
    }
    new=old
    for before,after in replacements.items():
        if new.count(before)!=1:raise ValueError('StatusMain common prefix source drift: '+before)
        new=new.replace(before,after)
    body='static int fv_StatusMainCommonPrefix(MonitorInventoryWork *st)\n{\n'+new+'\n    return 1;\n}'
    bodies.append(body+'\n')
    ev.append({'function':'StatusMain.common-prefix','source_file':'sub1.c',
        'source_scope':'contiguous post-switch label/fades/command-erasure prefix only; not full common tail or StatusMain',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':list(replacements.items()),
        'adaptation':'live menu; existing checked label, paired fades and command erasure; source gates/order/partial writes retained; model and SpriteOnOff remain separate'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile='sub1.c:StatusMain.common-prefix',tofile='file_view.inc:StatusMainCommonPrefix'))
    # Original model read/display/retirement sequencing. Device/decoded-resource
    # operations remain the existing checked services, not PS2 pointer overlays.
    start=status.index('    if (*(int*)&sys->mn_md0 == 0)')
    stop=status.index('    SpriteOnOff(st);',start)
    old=status[start:stop].rstrip()
    draw_start=old.index('        CameraSet(st);')
    draw_stop=old.index('\n    }\n    else if',draw_start)
    retire_start=old.index('        njReleaseTexture(sitem.mdl.texP);')
    retire_stop=old.rfind('\n    }')
    replacements={
        '*(int*)&sys->mn_md0 == 0':'monitor_active == 0',
        'Model_Read_Start(st);':'if (!file_status_model_start()) return 0;',
        'Model_Read_Set(st);':'if (!file_status_model_set()) return 0;',
        old[draw_start:draw_stop]:'        if (!file_status_model_draw()) return 0;',
        old[retire_start:retire_stop]:'        if (!file_status_model_retire()) return 0;',
        'swork.statusflg':'st->statusflg',
    }
    new=old
    for before,after in replacements.items():
        expected=2 if before=='swork.statusflg' else 1
        if new.count(before)!=expected:raise ValueError('StatusMain model tail source drift: '+before)
        new=new.replace(before,after)
    body='static int fv_StatusMainModelTail(MonitorInventoryWork *st,unsigned monitor_active)\n{\n'+new+'\n    return 1;\n}'
    bodies.append(body+'\n')
    ev.append({'function':'StatusMain.model-tail','source_file':'sub1.c',
        'source_scope':'contiguous read/display/retirement sequencing; draw/retire blocks use existing checked host services; not complete StatusMain',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':list(replacements.items()),
        'adaptation':'live menu, authoritative SYS Monitor execution word; existing ordered read-start/read-set/camera-draw/GPU-decode-arena retirement services; source gates and partial writes retained; no DMA parity claim'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile='sub1.c:StatusMain.model-tail',tofile='file_view.inc:StatusMainModelTail'))
    start=status.index('        ViewCnt = 0;')
    stop=status.index('        break;\n    case 0x2:',start)
    old=status[start:stop].rstrip()
    replacements={
        'BackColorFlag = 0;':'sys->back_color_enabled = 0;',
        'StatusInit(st);':'if (!file_status_initialize()) return 0;',
        'ItemBoxInit(st);':'if (!file_status_box_initialize()) return 0;',
        'FileFlagInit01();':'fv_FileFlagInit01();\n            if (file_source_failure) return 0;',
        'GetFile();':'fv_GetFile();\n            if (file_source_failure) return 0;',
        'sys->sb_id':'player_interaction_item_id',
        'dsptbl[':'recvx_source_dsptbl[',
        'itemflg[':'recvx_source_itemflg[',
        'itemidtbl[':'recvx_source_itemidtbl[',
        'sitem.mw.rdid = dispitem;':'if (!file_status_display_id(dispitem)) return 0;',
        'sitem.mw.rdid = 5;':'if (!file_status_display_id(5)) return 0;',
        'sitem.mw.rdid = 33;':'if (!file_status_display_id(33)) return 0;',
        'sitem.mw.flg |= 0x1;':'if (!file_status_display_request()) return 0;',
        'parts_09b->atr':'parts_09b[0].atr',
        'CenterPositionInit();':'fv_CenterPositionInit();',
        'CursorInit(testset[15], sprset[9], st);':'fv_CursorInit(parts_15,parts_09b,st,recvx_source_inventory_item_types[(st->pip[2]>>16)&255u]);',
        'bhCheckSubPack();':'if (!file_status_subpack()) return 0;',
        'BgColorInit();':'fv_BgColorInit();',
    }
    new=old.replace('swork.','inventory_work.')
    for before,after in replacements.items():
        if before not in new:raise ValueError('StatusMain case1 source drift: '+before)
        new=new.replace(before,after)
    if re.search(r'\b(StatusInit|ItemBoxInit|sitem|swork|sprset|testset|BackColorFlag|dsptbl|itemflg|itemidtbl)\b',new):
        raise ValueError('Unmapped StatusMain case1 dependency')
    prelude='static int fv_StatusMainEntry(void)\n{\n    MonitorInventoryWork *st=&inventory_work;\n    FV_WORK *fv=&fvwork;\n    unsigned short num1,dispitem;\n'
    bodies.append(prelude+new+'\n    return 1;\n}\n')
    ev.append({'function':'StatusMain.case1','source_file':'sub1.c','source_scope':'complete case1 arm only; not complete StatusMain',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256((prelude+new+'\n    return 1;\n}').encode()).hexdigest(),
        'adaptation':'live SYS/FV/S_WORK; original five branches and common tail; checked existing partial StatusInit, complete box, request/subpack services; inherited flgtest/return precedence; original tables',
        'replacements':list(replacements.items())})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='sub1.c:StatusMain.case1',tofile='file_view.inc:StatusMainEntry'))
    # Original StatusMain repetition counters/advance order, shared by admitted
    # native PARTS consumers. Caller supplies the actual selected atlas/resource.
    start=status.index('                    num3 = ((spr_t.setnum / 16) & 0xF) + 1;')
    stop=status.index('\n                }\n            }\n        }',start)
    old=status[start:stop].rstrip()
    draw_start=old.index('                        if (((swork.statusflg & 0x800))')
    draw_stop=old.index('                        if ((num3) && (--num3))',draw_start)
    source_draw=old[draw_start:draw_stop].rstrip()
    capture='                        if (*count>=capacity || !monitor_inventory_part_snapshot(&spr_t,atlas,extent,0,0,&draws[*count])) return 0;\n                        ++*count;'
    replacements={
        'num3 = ((spr_t.setnum / 16) & 0xF) + 1;':'num3 = (uint16_t)(((spr_t.setnum / 16) & 0xF) + 1);',
        'num4 = (spr_t.setnum & 0xF) + 1;':'num4 = (uint16_t)((spr_t.setnum & 0xF) + 1);',
        'parts = testset[spr_t.parts_num];':'/* Atlas/resource admission belongs to the concrete consumer. */',
        source_draw:capture,
    }
    new=old
    for before,after in replacements.items():
        if new.count(before)!=1:raise ValueError('StatusMain repeat source drift')
        new=new.replace(before,after)
    prefix='static int fv_StatusPartRepeats(RecvxFilePart spr_t,const RecvxInventoryMenuAtlas *atlas,unsigned extent,RecvxInventoryShutterDraw *draws,unsigned capacity,unsigned *count)\n{\n    unsigned short num3,num4;\n'
    body=prefix+new+'\n    return 1;\n}'
    bodies.append(body+'\n')
    ev.append({'function':'StatusMain.part-repeats','source_file':'sub1.c',
        'source_scope':'complete contiguous repetition counters/loop; admitted atlas/capture profile, not complete StatusMain',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':list(replacements.items()),
        'adaptation':'call-local centered PARTS; actual consumer atlas/texture admission outside loop; checked derived SpriteSet2D capture replaces original FILE/texture branches for existing admitted menu/box profiles; source independent counters and advance order retained'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile='sub1.c:StatusMain.part-repeats',tofile='file_view.inc:StatusPartRepeats'))
    # Only the render-tail view-delay side effect is adopted here. The source
    # group count and exact FILE gate run after SpriteOnOff/message work; actual
    # PARTS/Ninja traversal remains with the admitted capture services.
    start=status.index('    if ((!(swork.statusflg & 0x80000)) && (!(st->subscreenmode & 0x1)))')
    stop=status.index('            for ( ; spr_a->anim != -1; spr_a++)',start)
    old=status[start:stop].rstrip()
    replacements=[('swork.statusflg','st->statusflg')]
    for table in ('filescreen','sprset','itembox'):
        before='spr_a = '+table+'[num1];'
        replacements.append((before,'/* '+table+' traversal belongs to the PARTS consumer. */'))
    new=old
    for before,after in replacements:
        if before not in new:raise ValueError('StatusMain view-delay source drift: '+before)
        new=new.replace(before,after)
    prelude='static void fv_StatusViewDelay(const MonitorInventoryWork *st)\n{\n    unsigned short num1,setnum=0;\n'
    suffix='\n        }\n    }\n}'
    body=prelude+new+suffix
    bodies.append(body+'\n')
    ev.append({'function':'StatusMain.view-delay','source_file':'sub1.c',
        'source_scope':'complete render gate/group selection/count side effect before PARTS walk; not full draw traversal or StatusMain',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':replacements,
        'adaptation':'live source ViewCnt; exact outer gate, setnum and selected-group loop; pointer selections retained as comments because PARTS capture owns traversal; no draw service or device effect substituted'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile='sub1.c:StatusMain.view-delay',tofile='file_view.inc:StatusViewDelay'))
    # One contiguous SpriteOnOff prefix through shared item/sidepack layout.
    # Source selects sorting only by subcsr; attachment booleans are not gates.
    sprite=extract(sub,'SpriteOnOff')
    start=sprite.index('    num1 = 0;')
    scan=sprite.index('    if ((sys->cb_flg & 0x40000))',start)
    sort=sprite.index('    if (st->subcsr != 3)',scan)
    stop=sprite.index('    KazuSet(st, 0);',sort)
    old=sprite[start:stop].rstrip()
    replacements=[
        (sprite[start:scan].rstrip(),'    if (!monitor_inventory_visibility_tick()) return 0;'),
        (sprite[scan:sort].rstrip(),'    if (!monitor_inventory_box_content_tick()) return 0;'),
        ('ItemSort();','if (!monitor_inventory_sort_tick()) return 0;'),
        ('ItemBoxIconSet(st);','if (!monitor_inventory_box_icon_tick()) return 0;'),
        ('ItemSet(st, 0);','if (!monitor_inventory_item_set_tick()) return 0;'),
        ('pb = parts_20b;','/* parts_20b name-loop pointer setup remains in the later name consumer. */'),
        ('SidePackSet(st);','fv_SidePackSet();'),
    ]
    new=old
    for before,after in replacements:
        if new.count(before)!=1:raise ValueError('SpriteOnOff refresh prefix drift')
        new=new.replace(before,after)
    body='static int fv_SpriteRefreshPrefix(const MonitorInventoryWork *st)\n{\n'+new+'\n    return 1;\n}'
    bodies.append(body+'\n')
    ev.append({'function':'SpriteOnOff.refresh-prefix','source_file':'sub1.c',
        'source_scope':'contiguous status visibility, box scan, conditional sort/box icons and shared ItemSet/SidePackSet prefix; Kazu/name/message remain separate, not complete SpriteOnOff',
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_slice_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'replacements':replacements,
        'adaptation':'same live menu/PARTS/SYS.itm; checked existing status/scan/sort/box-icon/ItemSet services; original box-only gate and unconditional shared layout; local name pointer deferred, source order and accepted earlier writes retained'})
    patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile='sub1.c:SpriteOnOff.refresh-prefix',tofile='file_view.inc:SpriteRefreshPrefix'))
    task_old=extract(source('src/ps2/veronica/prog/system.c'),'bhSysCallItemselect')
    replacements=[
        ('void bhSysCallItemselect()', 'static int fv_bhSysCallItemselect(void)'),
        ('njFogDisable();','monitor_itemselect_fog(0);'),
        ('njFogEnable();','monitor_itemselect_fog(1);'),
        ('njPrintSize(', 'monitor_itemselect_print_size('),
        ('ItemTaskCheck();','if (!monitor_itemselect_task()) return 0;'),
        ('StatusMain();','if (!monitor_itemselect_status()) return 0;'),
        ('bhDeleteYakkyou();','if (!monitor_itemselect_casings()) return 0;'),
        ('bhDrawScreenFade();','if (!monitor_itemselect_fade()) return 0;'),
        ('sys->st_flg','sys->state_flags'),
    ]
    task=task_old;operations=[]
    for a,b in replacements:
        offsets=[m.start() for m in re.finditer(re.escape(a),task)]
        if not offsets:raise ValueError('Itemselect task source drift: '+a)
        for offset in reversed(offsets):
            task=task[:offset]+b+task[offset+len(a):];operations.append([offset,a,b])
    offset=task.rindex('}');tail='    return 1;\n}'
    task=task[:offset]+tail+task[offset+1:];operations.append([offset,'}',tail])
    inverse=task
    for offset,a,b in reversed(operations):
        if inverse[offset:offset+len(b)]!=b:raise ValueError('Itemselect inverse offset')
        inverse=inverse[:offset]+a+inverse[offset+len(b):]
    if inverse!=task_old:raise ValueError('Itemselect complete inverse')
    bodies.append(task+'\n')
    ev.append({'function':'bhSysCallItemselect','source_file':'system.c','complete':True,
        'classification':'complete-source-production-wired','generated_symbol':'fv_bhSysCallItemselect',
        'source_sha256':hashlib.sha256(task_old.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(task.encode()).hexdigest(),
        'replacement_operations':operations,'exact_inverse':True,
        'caller':'task9 recvx_monitor_inventory_tick; explicit callers use same owner',
        'owner':'live SYS flags/fade, inventory S_WORK and common cold-session failure',
        'failure':'checked task/status/casing/fade preserve source prefix and refuse replay; derived close views retire only after complete source wrapper accepts',
        'remaining':'StatusMain/resource roots, original OT/device and natural return unproven; njPrintSize upstream empty'})
    patch.extend(difflib.unified_diff(task_old.splitlines(True),task.splitlines(True),
        fromfile='system.c:bhSysCallItemselect',tofile='file_view.inc:complete-itemselect-task'))
    data=re.sub(r'^(unsigned char|unsigned int|RecvxFilePart|RecvxInventoryMenuAtlas|float) ',r'static \1 ',data,flags=re.M)
    out=WORKSPACE/'source/build/generated';out.mkdir(parents=True,exist_ok=True)
    (out/'file_view_types.inc').write_text(notice+hdr+'\n'+parts+'\n'+pulse_host+'\n'+light_types,encoding='utf-8')
    (out/'file_view.inc').write_text(notice+data+'\n'+decl+'\n'+'\n'.join(bodies),encoding='utf-8')
    (out/'file_view.patch').write_text(''.join(patch),encoding='utf-8')
    (out/'file_view.json').write_text(json.dumps({'pin':PIN,'parts_anim_contract':{'source_type':'char','host_type':'signed char','size':1,'terminator':-1,'table_literal':'0xFF -> -1','reason':'explicit PS2 signed-byte semantics without host char narrowing'},'functions':ev,'tables':table_evidence,'owner':'FV_WORK/menu authoritative; SITEM borrows source title arena; decoded resource borrows raw data/O_WORK; checked native texture services'},indent=2)+'\n')
if __name__=='__main__':main()
