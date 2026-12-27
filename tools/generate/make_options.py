"""Adopt the pinned Options control/draw family for title and in-game callers."""
from project_paths import WORKSPACE
from source_inputs import source_pin
import difflib
import hashlib
import json
import re
from make_pad_source import ROOT, UP, PIN, source
from make_title_state import extract


def main():
    if source_pin()!=PIN:
        raise ValueError('Review Options source pin')
    adv=source('src/ps2/veronica/prog/adv.c')
    types=source('include/ps2/veronica/prog/types.h')
    names=['ResetOptionMenuParam','DisplayOptionScrollPlate','DisplayOptionBg',
           'DisplayOptionPlateLevel0','DisplayOptionPlateLevel1','DisplayOptionPlateLevel2',
           'DisplayOptionPlateLevel3','DisplayOptionPlate','Adv_GameOptionScreen',
           'AdvEasyDrawWindow','SetQuadPos','SetQuadUv2','FlushPlate','ResetAdvSystem',
           'RequestAdvFade','CheckAdvFade','AdvDrawFadePolygon','ExecuteAdvFadeEx',
           'StopAdvScreenSaver','ExecuteAdvScreenSaver','CheckAdvScreenSaverStopKey']
    tables=adv[adv.index('OPTION OptionDef[7]'):adv.index('NJS_TEXLIST AdvTexList')]
    tables+='\n'+adv[adv.index('float ColorBarSizeY'):adv.index('// 99.65% matching',adv.index('float ColorBarSizeY'))]
    declarations='\n'.join(re.search(r'typedef struct '+name+r'\s*\{.*?\} '+name+';',types,re.S)[0]
                           for name in ('OPTION','COLBAR_DEF'))
    replace={
        # Keep the adopted ADV lifecycle, fades and background on both paths.
        'return DisplayOptionPlateLevel0(PortId, Flag);':'return options_root_plate(PortId, Flag);',
        'AdvWork':'options_work','Qtex':'options_quads',
        'NJS_POINT3':'OptionsPoint','NJS_POLYGON_VTX':'OptionsPolygon',
        'SetQuadUv2Ex(':'options_uv(', 'AdvEasyDrawTexture(':'options_draw(',
        'njTextureFilterMode(':'options_filter(', 'njDrawPolygon(':'options_polygon(',
        'CallSystemSe(':'options_sound(', 'GetUseVibrationUnit()':'sys->vibration',
        'GetSoundMode()':'options_sound_mode()', 'SetSoundModeEx(':'options_set_sound(',
        'SetUseVibrationUnit(':'options_set_vibration(', 'CheckVibrationUnit(':'options_vibration_ready(',
        'StartVibrationEx(':'options_vibration_start(', 'RequestAdjustDisplay(':'options_adjust(',
        'AdvGetCurrentPort()':'options_port()', 'AdvCheckSoftReset(1);':'options_soft_reset();',
        'AdvGetOkButton()':'options_ok_button()', 'AdvGetCancelButton()':'options_cancel_button()',
        'njSetBackColor(':'options_background(', 'njFogDisable()':'options_fog(0)',
        'ExitApplication()':'options_reentry()',
        'RequestAdvInsideFileEx(':'options_read(',
        'CheckReadEndAdvInsideFile2Ex(':'options_read_end(',
        'AdvPushPaletteData()':'options_push_palette()', 'AdvPushRoomTexture(':'options_push_room(',
        'AdvPopPaletteData()':'options_pop_palette()', 'AdvPopRoomTexture()':'options_pop_room()',
        'AdvGetResourcePtr(':'options_resource(', 'AdvEasySetupTextureBasic(':'options_setup_texture(',
        'TransPvpData(':'options_palette(', 'AdvEasyTransTextureBasic(':'options_upload(',
        'AdvEasyReleaseAllTexture();':'if (!options_title_release_all()) return 0;',
        'AdvEasyReleaseTexture()':'options_release_textures()', 'AllFreeAdvMemory()':'options_free_input()',
        'AdvSetSoundMode()':'options_commit_sound()', 'DispVmWarningMessage(':'options_save_warning(',
        'ap->ptr[0] = bhGetFreeMemory(GetInsideFileSize(sys->sys_partid, 1), 32);':'options_read_font();',
        'RequestReadInsideFile(sys->sys_partid, 1, ap->ptr[0]);':'options_request_font();',
        'bhSetFontTexture(ap->ptr[0]);':'options_bind_font();',
        'pSysSave = CreateSysSaveScreen(&SysSave, vwbmemp, 0, 1);':'options_save_begin();',
        'SaveCheck = ExecuteSysSaveScreen(pSysSave);':'SaveCheck = options_save_step();',
        'static int ulState;':'', 'static int SaveCheck;':'',
        'ulState':'options_save_state', 'SaveCheck':'options_save_result',
        '(unsigned int)ap->FlushCount2':'recvx_menu_fptoui(ap->FlushCount2)',
        'ap->SoundMode != sys->ssd_reserve':'(unsigned)(unsigned char)ap->SoundMode != sys->ssd_reserve',
        'i * 112.0f':'(float)i * 112.0f',
        '80.0f * i':'80.0f * (float)i',
        '0.01f * i':'0.01f * (float)i',
        '288.0f, i * 32,':'288.0f, (float)(i * 32),',
        'sprintf(Str,':'snprintf(Str, sizeof(Str),',
        'fabsf(ap->OptScrX)':'fabsf((float)ap->OptScrX)',
        'fabsf(ap->OptScrY)':'fabsf((float)ap->OptScrY)',
        'CursorCol[0] = -1;':'CursorCol[0] = 0xffffffffu;',
        'CursorCol[1] = -1;':'CursorCol[1] = 0xffffffffu;',
        'CursorCol[2] = -1;':'CursorCol[2] = 0xffffffffu;',
        'CursorCol[3] = -1;':'CursorCol[3] = 0xffffffffu;',
        'ap->FadeType = FadeType;':'ap->FadeType = (char)FadeType;',
    }
    if adv.count('return DisplayOptionPlateLevel0(PortId, Flag);') != 1:
        raise ValueError('Options root plate dispatch drift')
    bodies=[];rows=[];patch=[]
    for name in names:
        old=extract(adv,name);new=old
        for a,b in replace.items():new=new.replace(a,b)
        for symbol in names:new=re.sub(r'\b'+symbol+r'\b','options_'+symbol,new)
        # The source opaque-white unsigned argument is a color bit pattern.
        new=new.replace(', -1,',', 0xffffffffu,')
        new=new.replace('poly[0].x = poly[1].x = temp;', 'poly[0].x = poly[1].x = (float)temp;')
        new=new.replace('poly[2].x = poly[3].x = temp2;', 'poly[2].x = poly[3].x = (float)temp2;')
        for expression in ('OptionDef[1].Item * 32','OptionDef[ap->OptIndex].Item * 32',
                           'ButtonSet[OptionDef[ap->OptIndex].Item][i] * 32',
                           '((Str[0] - 48) * 24) + 96','((Str[1] - 48) * 24) + 96'):
            new=new.replace(expression,'(float)('+expression+')')
        for field in ('keytype','vibration','adjust_x','adjust_y'):
            new=re.sub(r'(sys->'+field+r' = )([^;\n]+);',r'\1(char)(\2);',new)
        new=re.sub(r'(OptionDef\[[^\n]+?\]\.Item = )([^;\n]+);',r'\1(char)(\2);',new)
        new=re.sub(r'(ap->SoundMode = )([^;\n]+);',r'\1(char)(\2);',new)
        new=new.replace('ap->OptLevel = ap->NextOptLevel;', 'ap->OptLevel = (int)ap->NextOptLevel;')
        new=new.replace('sys->ssd_reserve = options_sound_mode();','sys->ssd_reserve = (unsigned)options_sound_mode();')
        if name=='DisplayOptionPlateLevel0':
            # PC hot-plug changes availability, never the persisted preference.
            # Keep the original cursor skip, test pulse and explicit on/off paths.
            unplug = ('OptionDef[4].Item = (char)(1);', 'options_set_vibration(0);',
                      'sys->vibration = (char)(0);')
            begin=new.index('if (options_vibration_ready((PortId * 6) + 2) == 0)')
            end=new.index('if (ap->OptIndex == 4)',begin)
            block=new[begin:end]
            for statement in unplug:
                if block.count(statement)!=1:
                    raise ValueError('Classic vibration unplug branch drift')
                block=block.replace(statement,'')
            block=''.join(line for line in block.splitlines(True) if line.strip())
            block=block.rstrip()+'\n\n        '
            new=new[:begin]+'OptionDef[4].Item = (char)!sys->vibration;\n    '+block+new[end:]
        new='static '+new
        bodies.append(new);rows.append(dict(function=name,source_sha256=hashlib.sha256(old.encode()).hexdigest(),generated_sha256=hashlib.sha256(new.encode()).hexdigest()))
        patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='adv.c:'+name,tofile='options.inc:'+name))
    task_old=extract(source('src/ps2/veronica/prog/system.c'),'bhSysCallOption')
    task_replacements=[
        ['void bhSysCallOption()', 'static int options_bhSysCallOption(void)'],
        ['asm("nop");', '/* Original nop has no state or device effect. */'],
        ['return;', 'return 1;'],
        ['sys->st_flg', 'sys->state_flags'],
        ['njFogDisable();', 'options_fog(0);'],
        ['njFogEnable();', 'options_fog(1);'],
        ['sys->opt_md0 = 1;', 'sys->opt_md0 = 1;\n            options_ready = 1;'],
        ['Adv_GameOptionScreen()', 'options_task_screen()'],
        ['sys->sp_flg = ~0x0;', 'sys->sp_flg = UINT32_MAX;'],
        ['~0x10000000;', '~0x10000000u;'],
        ['~0x180;', '~0x180u;'],
        ['bhStandPlayerMotion();', 'if (!options_task_stand()) return 0;'],
        ['njClipZ(GameNear, GameFar);', 'if (!options_task_clip()) return 0;'],
    ]
    task_generated=task_old;operations=[]
    for before,after in task_replacements:
        positions=[m.start() for m in re.finditer(re.escape(before),task_generated)]
        if not positions:raise ValueError('Options task source drift: '+before)
        for offset in reversed(positions):
            task_generated=task_generated[:offset]+after+task_generated[offset+len(before):]
            operations.append([offset,before,after])
    offset=task_generated.rindex('}')
    tail='    return options_failure ? 0 : 1;\n}'
    task_generated=task_generated[:offset]+tail+task_generated[offset+1:]
    operations.append([offset,'}',tail])
    inverse=task_generated
    for offset,before,after in reversed(operations):
        if inverse[offset:offset+len(after)]!=after:raise ValueError('Options task inverse offset drift')
        inverse=inverse[:offset]+before+inverse[offset+len(after):]
    if inverse!=task_old:raise ValueError('Options task complete inverse drift')
    bodies.append(task_generated)
    rows.append({'function':'bhSysCallOption','source_file':'system.c','complete':True,
        'classification':'complete-source-production-wired','generated_symbol':'options_bhSysCallOption',
        'source_sha256':hashlib.sha256(task_old.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(task_generated.encode()).hexdigest(),
        'replacement_operations':operations,'exact_inverse':True,
        'caller':'task16 recvx_dispatch_options -> recvx_monitor_options_tick; explicit smoke same owner',
        'owner':'live SYS task/flags/fade and persistent ADV_WORK; room_game_clip signed GameNear/GameFar projection',
        'failure':'screen/stand/clip rejection retains source prefix; Options/Game/task20 refuse replay until checked session retirement',
        'remaining':'ADV resource representation, natural title/game roundtrip and device timing not proven'})
    patch.extend(difflib.unified_diff(task_old.splitlines(True),task_generated.splitlines(True),
        fromfile='system.c:bhSysCallOption',tofile='options.inc:complete-task'))
    room_old=extract(adv,'AdvPopRoomTexture')
    room_generated=room_old;room_operations=[]
    room_replacements=[
        ['void AdvPopRoomTexture()', 'static int options_AdvPopRoomTexture(void)'],
        ['&AdvWork', '&options_work'],
        ['rom->mdl.texP != NULL', 'options_room_present()'],
        ['bhCopyMainmem2Texmem(rom->mdl.texP);', 'if (!options_restore_room()) return 0;'],
    ]
    for before,after in room_replacements:
        positions=[m.start() for m in re.finditer(re.escape(before),room_generated)]
        if len(positions)!=1:raise ValueError('Options room restore source drift: '+before)
        offset=positions[0]
        room_generated=room_generated[:offset]+after+room_generated[offset+len(before):]
        room_operations.append([offset,before,after])
    offset=room_generated.rindex('}')
    tail='    return 1;\n}'
    room_generated=room_generated[:offset]+tail+room_generated[offset+1:]
    room_operations.append([offset,'}',tail])
    inverse=room_generated
    for offset,before,after in reversed(room_operations):
        if inverse[offset:offset+len(after)]!=after:raise ValueError('Options room restore inverse drift')
        inverse=inverse[:offset]+before+inverse[offset+len(after):]
    if inverse!=room_old:raise ValueError('Options room restore complete inverse drift')
    bodies.append(room_generated)
    rows.append({'function':'AdvPopRoomTexture','source_file':'adv.c','complete':True,
        'classification':'complete-source-production-wired','generated_symbol':'options_AdvPopRoomTexture',
        'source_sha256':hashlib.sha256(room_old.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(room_generated.encode()).hexdigest(),
        'replacement_operations':room_operations,'exact_inverse':True,
        'caller':'Adv_GameOptionScreen case13 / completed soft reset -> options_pop_room',
        'owner':'same room registry TEXLIST/save; persistent ADV_WORK TexFlag/SysMemPtr and live SYS arena',
        'failure':'source restore/device refusal retains prefix and TexFlag; common Options failure refuses replay',
        'remaining':'source push is host adaptation; copied surfaces/RGBA layout and compound device palette publication not PS2 layout/timing parity'})
    patch.extend(difflib.unified_diff(room_old.splitlines(True),room_generated.splitlines(True),
        fromfile='adv.c:AdvPopRoomTexture',tofile='options.inc:complete-room-restore'))
    upload_old=extract(adv,'AdvEasyTransTextureBasic')
    upload_generated=upload_old;upload_operations=[]
    upload_replacements=[
        ['void AdvEasyTransTextureBasic(int ListNo, int TexNum, int Flag)', 'static int options_AdvEasyTransTextureBasic(int ListNo, int TexNum, int Flag)'],
        ['&AdvWork', '&options_work'],
        ['AdvTexList[ListNo].nbTexture = TexNum;', 'options_source_texture_count = TexNum;'],
        ['njLoadTexture(&AdvTexList[ListNo]);', 'if (!options_load_source_list(ListNo, options_source_texture_count)) return 0;'],
        ['AdvEasySetTextureList(ListNo);', 'if (!options_bind_source_list(ListNo)) return 0;'],
        ['AllFreeAdvMemory();', 'options_free_input();'],
    ]
    for before,after in upload_replacements:
        positions=[m.start() for m in re.finditer(re.escape(before),upload_generated)]
        if len(positions)!=1:raise ValueError('Options upload source drift: '+before)
        offset=positions[0];upload_generated=upload_generated[:offset]+after+upload_generated[offset+len(before):]
        upload_operations.append([offset,before,after])
    offset=upload_generated.rindex('}');tail='    return 1;\n}'
    upload_generated=upload_generated[:offset]+tail+upload_generated[offset+1:]
    upload_operations.append([offset,'}',tail]);inverse=upload_generated
    for offset,before,after in reversed(upload_operations):
        if inverse[offset:offset+len(after)]!=after:raise ValueError('Options upload inverse drift')
        inverse=inverse[:offset]+before+inverse[offset+len(after):]
    if inverse!=upload_old:raise ValueError('Options upload complete inverse drift')
    bodies.append(upload_generated)
    rows.append({'function':'AdvEasyTransTextureBasic','source_file':'adv.c','complete':True,
        'classification':'complete-source-production-wired','generated_symbol':'options_AdvEasyTransTextureBasic',
        'source_sha256':hashlib.sha256(upload_old.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(upload_generated.encode()).hexdigest(),
        'replacement_operations':upload_operations,'exact_inverse':True,
        'caller':'title/game Adv_GameOptionScreen case8 -> options_upload',
        'owner':'persistent ADV_WORK and three prepared TEXNAME operands; same shared source registry list then GPU derived views',
        'failure':'load/bind failure retains source registrations/GPU/prefix; no Count/SetTexture tail until accepted',
        'remaining':'only list0/count3/flag1 producer admitted; setup, palette mode, title release-all and natural audio/visual parity remain bounded'})
    patch.extend(difflib.unified_diff(upload_old.splitlines(True),upload_generated.splitlines(True),
        fromfile='adv.c:AdvEasyTransTextureBasic',tofile='options.inc:complete-upload'))
    setup_old=extract(adv,'AdvEasySetupTextureBasic')
    setup_generated=setup_old;setup_operations=[]
    setup_replacements=[
        ['void AdvEasySetupTextureBasic(unsigned char* xp, int ListNo, int TexNo)', 'static int options_AdvEasySetupTextureBasic(unsigned char* xp, int ListNo, int TexNo, const uint32_t *offsets)'],
        ['unsigned int* lp;', 'const uint32_t* lp;'],
        ['&AdvWork', '&options_work'],
        ['lp = (unsigned int*)xp;', 'lp = offsets;'],
        ['AdvTexPalBank', 'options_texture_palette_banks'],
        [' = -1;', ' = UINT32_MAX;'],
        ['TransPvpData(xp + lp[0], ap->PalFlag)', 'options_setup_palette(xp, lp[0], ap->PalFlag)'],
        ['SetPvrInfo(&AdvTexName[ListNo][TexNo], &AdvTexInfo[ListNo][TexNo], xp + lp[1], -1, ap->PalNo);', 'if (!options_prepare_tim2(xp, lp[1], ListNo, TexNo)) return 0;'],
    ]
    for before,after in setup_replacements:
        positions=[m.start() for m in re.finditer(re.escape(before),setup_generated)]
        if not positions:raise ValueError('Options setup source drift: '+before)
        for offset in reversed(positions):
            setup_generated=setup_generated[:offset]+after+setup_generated[offset+len(before):]
            setup_operations.append([offset,before,after])
    offset=setup_generated.rindex('}');tail='    return 1;\n}'
    setup_generated=setup_generated[:offset]+tail+setup_generated[offset+1:]
    setup_operations.append([offset,'}',tail]);inverse=setup_generated
    for offset,before,after in reversed(setup_operations):
        if inverse[offset:offset+len(after)]!=after:raise ValueError('Options setup inverse drift')
        inverse=inverse[:offset]+before+inverse[offset+len(after):]
    if inverse!=setup_old:raise ValueError('Options setup complete inverse drift')
    bodies.append(setup_generated)
    rows.append({'function':'AdvEasySetupTextureBasic','source_file':'adv.c','complete':True,
        'classification':'complete-source-production-wired','generated_symbol':'options_AdvEasySetupTextureBasic',
        'source_sha256':hashlib.sha256(setup_old.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(setup_generated.encode()).hexdigest(),
        'replacement_operations':setup_operations,'exact_inverse':True,
        'caller':'title/game Adv_GameOptionScreen case8 three setup calls -> options_setup_texture',
        'owner':'persistent ADV_WORK PalNo/PalFlag, one source slot bank array, checked native little-endian offsets and prepared TIM2 operands',
        'failure':'embedded PVPL/TIM2 refusal retains original bank/PalNo/PalFlag prefix; common failure refuses replay',
        'remaining':'SetPvrInfo is typed/native format0 service; palette mode only observed because pinned setter/getter lack semantics; no device palette closure'})
    patch.extend(difflib.unified_diff(setup_old.splitlines(True),setup_generated.splitlines(True),
        fromfile='adv.c:AdvEasySetupTextureBasic',tofile='options.inc:complete-setup'))
    release_old=extract(adv,'AdvEasyReleaseTextureEx')
    release_generated=release_old;release_operations=[]
    release_replacements=[
        ['void AdvEasyReleaseTextureEx(int ListNo)', 'static int options_AdvEasyReleaseTextureEx(int ListNo)'],
        ['&AdvWork', '&options_work'],
        ['njReleaseTexture(&AdvTexList[ListNo]);', 'if (!options_release_source_list(ListNo)) return 0;'],
        ['bhGarbageTexture(NULL, 0);', 'if (!options_collect_source()) return 0;'],
    ]
    for before,after in release_replacements:
        positions=[m.start() for m in re.finditer(re.escape(before),release_generated)]
        if len(positions)!=1:raise ValueError('Options release source drift: '+before)
        offset=positions[0];release_generated=release_generated[:offset]+after+release_generated[offset+len(before):]
        release_operations.append([offset,before,after])
    offset=release_generated.rindex('}');tail='    return 1;\n}'
    release_generated=release_generated[:offset]+tail+release_generated[offset+1:]
    release_operations.append([offset,'}',tail]);inverse=release_generated
    for offset,before,after in reversed(release_operations):
        if inverse[offset:offset+len(after)]!=after:raise ValueError('Options release inverse drift')
        inverse=inverse[:offset]+before+inverse[offset+len(after):]
    if inverse!=release_old:raise ValueError('Options release complete inverse drift')
    bodies.append(release_generated)
    rows.append({'function':'AdvEasyReleaseTextureEx','source_file':'adv.c','complete':True,
        'classification':'complete-source-production-wired','generated_symbol':'options_AdvEasyReleaseTextureEx',
        'source_sha256':hashlib.sha256(release_old.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(release_generated.encode()).hexdigest(),
        'replacement_operations':release_operations,'exact_inverse':True,
        'caller':'in-game Adv_GameOptionScreen case12/terminal and completed soft reset -> options_release_textures',
        'owner':'persistent ADV_WORK SetTexture plus same source registry list, GPU borrow and collection receipt',
        'failure':'GPU refusal before body; source decrement refusal keeps flag; later collection refusal retains cleared flag/source prefix; shared failure refuses replay',
        'remaining':'cold partial-load retirement isolated; title global release-all/standalone title and device timing remain open'})
    patch.extend(difflib.unified_diff(release_old.splitlines(True),release_generated.splitlines(True),
        fromfile='adv.c:AdvEasyReleaseTextureEx',tofile='options.inc:complete-release'))
    release_all_old=extract(adv,'AdvEasyReleaseAllTexture')
    release_all=release_all_old;release_all_operations=[]
    for before,after in [
        ('void AdvEasyReleaseAllTexture()', 'static int options_AdvEasyReleaseAllTexture(void)'),
        ('&AdvWork', '&options_work'),
        ('njReleaseTextureAll();', 'if (!options_reset_source_registry()) return 0;'),
        ('~0x40;', '~0x40u;'),
    ]:
        if release_all.count(before)!=1:raise ValueError('Options release-all source drift: '+before)
        offset=release_all.index(before)
        release_all=release_all[:offset]+after+release_all[offset+len(before):]
        release_all_operations.append([offset,before,after])
    offset=release_all.rindex('}');tail='    return 1;\n}'
    release_all=release_all[:offset]+tail+release_all[offset+1:]
    release_all_operations.append([offset,'}',tail]);inverse=release_all
    for offset,before,after in reversed(release_all_operations):
        if inverse[offset:offset+len(after)]!=after:raise ValueError('Options release-all inverse drift')
        inverse=inverse[:offset]+before+inverse[offset+len(after):]
    if inverse!=release_all_old:raise ValueError('Options release-all complete inverse drift')
    bodies.append(release_all)
    rows.append({'function':'AdvEasyReleaseAllTexture','source_file':'adv.c','complete':True,
        'classification':'complete-source-production-wired','generated_symbol':'options_AdvEasyReleaseAllTexture',
        'source_sha256':hashlib.sha256(release_all_old.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(release_all.encode()).hexdigest(),
        'replacement_operations':release_all_operations,'exact_inverse':True,
        'caller':'title Adv_GameOptionScreen case12 and terminal -> options_title_release_all',
        'owner':'persistent Options ADV_WORK SetTexture[2], same shared registry and live SYS ss_flg',
        'failure':'GPU retirement precedes source body; reset rejection retains cleared SetTexture prefix and accepted source release; ss_flg tail only after success; Options failure refuses replay',
        'remaining':'title-only admitted host consumer; no full raw PS2 reset, ExitGame/checkpoint or device timing claim'})
    patch.extend(difflib.unified_diff(release_all_old.splitlines(True),release_all.splitlines(True),
        fromfile='adv.c:AdvEasyReleaseAllTexture',tofile='options.inc:complete-release-all'))
    table=tables.replace('OPTION OptionDef','static OPTION OptionDef').replace('float ColorBar','static float ColorBar').replace('float RedLine','static float RedLine').replace('unsigned int ColorBar','static unsigned int ColorBar')
    notice='/* AshfordFamily/recvx-decomp '+PIN+'\n'+(UP/'LICENSE').read_text()+'*/\n'
    protos='\n'.join(body[:body.index('{')].strip()+';' for body in bodies)
    out=WORKSPACE/'source/build/generated';out.mkdir(parents=True,exist_ok=True)
    (out/'options.inc').write_text(notice+declarations+'\n'+table+'\n'+protos+'\n'+'\n'.join(bodies),encoding='utf-8')
    (out/'options.patch').write_text(''.join(patch),encoding='utf-8')
    (out/'options.json').write_text(json.dumps(dict(pin=PIN,source_sha256=hashlib.sha256(adv.encode()).hexdigest(),functions=rows,replacements=replace,scope='Complete Options functions; shared title/in-game control with checked font/resources/devices/save'),indent=2)+'\n',encoding='utf-8')

if __name__=='__main__':main()
