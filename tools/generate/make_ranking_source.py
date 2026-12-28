from project_paths import WORKSPACE
from pathlib import Path
from hashlib import sha256
import difflib,json,re
from make_exit_chain import source,extract,ROOT,PIN
from source_inputs import source_pin

def main():
    if source_pin()!=PIN:
        raise ValueError('Review ranking family pin')
    def read(path):
        return source('src/ps2/veronica/prog/'+path+'.c')
    src=read('ranking')
    notice=(ROOT/'deps/sources/recvx-decomp/LICENSE').read_text(encoding='utf-8')
    license_block='/* recvx-decomp '+PIN+'\n'+notice+'\n*/'
    out=WORKSPACE/'source/build/generated'
    out.mkdir(parents=True,exist_ok=True)
    evidence=[]
    patch=[]
    def emit(unit,name,old,new):
        evidence.append(dict(unit=unit,symbol=name,source_sha256=sha256(old.encode()).hexdigest(),
                             adapted_sha256=sha256(new.encode()).hexdigest(),
                             caller='bhRankingCall -> slot13 bhSysCallEnding -> ControlRanking',
                             owner='monitor.c SYS, ranking_work, ranking_fade, texture registry and save_store'))
        patch.extend(difflib.unified_diff((old+'\n').splitlines(True),(new+'\n').splitlines(True),
                                         fromfile=unit+':'+name,tofile='ranking_source.inc:'+name))
        return new
    def change(body,old,new):
        if old not in body: raise ValueError('Ranking source drift '+old)
        return body.replace(old,new)
    def struct(name,file):
        text=source('include/ps2/veronica/prog/'+file+'.h')
        start=text.index('typedef struct '+name+'\n')
        end=text.index('} '+name+';',start)+len('} '+name+';')
        return text[start:end]
    work=struct('RANK_WORK','ranking')
    # Native texture list is owned by the live registry; no PS2 pointer overlay.
    adapted='\n'.join(line for line in work.splitlines() if 'NJS_TEX' not in line)
    adapted=re.sub(r'\s*//[^\n]*','',adapted).replace('NJS_POINT2','RankingPoint').replace('RANK_WORK','RankingWork')
    fade=struct('FADE','types')
    declarations=[license_block,'/* Pinned PS2 ranking.h/types.h, '+PIN+'; host field views. */',
                  'typedef struct RankingPoint { float x,y; } RankingPoint;',
                  emit('ranking.h','RANK_WORK',work,adapted),
                  emit('types.h','FADE',fade,fade.replace('FADE','RankingFade'))]
    units={'event':['bhRankingCall'],'sub1':['DispFadeInit','FadePolyDisp'],
           'message':['bhDispTimeEx'],'sdfunc':['ReadPlayLog','WritePlayLog'],
           'ranking':['RodorigoEventScore','SteveEventScore','MapScore','HealItemUseScore','SaveCountScore','RetryCountScore',
                      'DispRank','DispNumber','DispTime','DispRankingData00','DispRankingData01','WallPaperDisp','GetMessage',
                      'RankingBgmSet','RankingTextureInit','RankingInit','RankingVmsWait','RankingSave',
                      'RankingErrorMessage','RankingMain','RankingExit','ControlRanking'],
           'system':['bhSysCallEnding']}
    names={n:'ranking_'+n for group in units.values() for n in group}
    names.update({'rkw':'ranking_work','fade':'ranking_fade','FADE':'RankingFade','RANK_WORK':'RankingWork',
                  'NJS_POINT2':'RankingPoint','bhDispFontEx':'ranking_font','bhDispMessageEx':'ranking_message',
                  'bhGetFontSize':'recvx_message_font_size','mesdeftbl':'ranking_digits','FontScaleX':'1.0f',
                  'bhCkFlg':'gvo_check_flag','GameClearScore':'fv_GameClearScore','AllRanking':'fv_AllRanking',
                  'PlayBgm':'ranking_bgm','StopBgm':'ranking_stop','RankingMode':'ranking_modes'})
    parts=[license_block,'/* Generated PS2 story and Battle ranking source, '+PIN+'. See ranking_source.diff. */']
    for unit,group in units.items():
        text=read(unit)
        for name in group:
            old=extract(text,name)
            body=old
            if name=='bhRankingCall':
                body=change(body,'bhRankingCall()','bhRankingCall(void)')
                body=change(body,'bhScePtr += 2;', '/* Event runtime already consumed both bytes. */')
                body=change(body,'njFogDisable();','movie_fog = 0;')
                body=change(body,'njSetBackColor(0, 0, 0);','movie_background = 0; movie_background_valid = 1;')
                body=change(body,'bhReleaseMainTexture();','if (!ranking_release_room()) return 0;')
                body=change(body,'Ps2ClearOT();','monitor_draw_view_retire();')
                body=change(body,'bhDrawScreenFade();','if (recvx_screen_fade_color(&ranking_frame.fade_argb) < 0) return 0;')
            if name=='RankingTextureInit':
                # Preserve all nine original switch stages. Session-resident SYS messages/font are
                # reused, while wallpaper is read into a separately retired ADXF owner.
                body=re.sub(r'    unsigned int dt;[ \t]*\n    unsigned char\* datp;', '', body)
                body=change(body,'GetIsoFileSize("sysmes.ald")','ranking_message_size()')
                body=re.sub(r'            sys->memp = .*?rk->mode_00 = 1;',r'            if (!ranking_messages()) return;\n            rk->mode_00 = 1;',body,count=1,flags=re.S)
                body=re.sub(r'            datp = .*?rk->mode_00 = 2;',r'            if (!ranking_split()) return;\n            rk->mode_00 = 2;',body,count=1,flags=re.S)
                body=change(body,'GetInsideFileSize(sys->sys_partid, 1)','ranking_system_size()')
                body=re.sub(r'            sys->memp = .*?rk->mode_00 = 3;',r'            rk->mode_00 = 3;',body,count=1,flags=re.S)
                body=change(body,'bhSetFontTexture(sys->memp);','if (!ranking_font_ready()) return;')
                body=re.sub(r'            sys->sbs_sp = .*?rk->mode_00 = 5;',r'            rk->mode_00 = 5;',body,count=1,flags=re.S)
                body=change(body,'GetInsideFileSize(sys->itm_partid, no + 277)','ranking_request(no + 277)')
                body=re.sub(r'            sys->memp = .*?rk->mode_00 = 6;',r'            rk->mode_00 = 6;',body,count=1,flags=re.S)
                body=change(body,'njSetBackColor(0x00000000, 0x00000000, 0x00000000);','movie_background = 0; movie_background_valid = 1;')
                body=change(body,'if (GetReadFileStatus() == 0)\n        {\n            rk->mode_00 = 7;', 'if (ranking_read_complete())\n        {\n            rk->mode_00 = 7;')
                body=re.sub(r'        rk->rktx_list.textures = .*?rk->mode_00 = 8;',r'        if (!ranking_publish()) return;\n        rk->mode_00 = 8;',body,count=1,flags=re.S)
                if any(k in body for k in ('rktx','sys->memp','datp','RequestRead','unsigned int dt;')):raise ValueError(name)
            if name=='RankingInit':
                # Native exposes Battle before story clear. Preserve the existing
                # story bit, otherwise a Battle win consumes the first clear rewards.
                body=change(body,'sys->ssd_flg |= 0x1;', '/* Battle is always available. */')
                body=change(body,'RankingTextureInit();','RankingTextureInit();\n    if (ranking_failure) return;')
                body=change(body,'rk->mesloop = j;', 'rk->mesloop = (unsigned short)j;')
                body=change(body,'sys->cb_flg &= ~0x4;', 'sys->cb_flg &= ~0x4u;')
            if name=='RankingErrorMessage':
                body=change(body,'    static unsigned int ulState; ', '')
                body=change(body,'    static unsigned int SaveCheck; ', '    unsigned int SaveCheck;')
                body=body.replace('ulState','ranking_save_state')
                body=change(body,'pRankingSys = CreateSysSaveScreen(&RankingSys, vwbmemp, 1, 1);','/* Cold session owns the native CONFIGFILE save. */')
                body=change(body,'SaveCheck = ExecuteSysSaveScreen(pRankingSys);','SaveCheck = ranking_save();')
                body=change(body,'SaveCheck = 0;', '')
            if name=='RankingExit':
                body=change(body,'bhPopGameData();','gvo_pop();\n        if (gvo_failed || !retry_loading) { ranking_reject("ranking.battle-restore"); return; }')
                body=change(body,'bhReturnTitle();','bhReturnTitle();\n        if (!recvx_monitor_title_handoff_ready()) { ranking_reject("ranking.title-retirement"); return; }')
                body=change(body,'rk->gameest01 = (rk->allscore / 38) & 0xFE;', 'rk->gameest01 = (unsigned char)((rk->allscore / 38) & 0xFE);')
            if name=='RankingMain':
                body=change(body,'    static unsigned int flg;', '')
                body=re.sub(r'(?<!->)\bflg\b','ranking_confirmed',body)
                body=change(body,'    FadePolyDisp();','    FadePolyDisp();\n    if (ranking_failure) return;')
            if name=='FadePolyDisp':
                body=re.sub(r'    NJS_POINT2COL p2c;.*?sfe = &fade;', '    sfe = &fade;',body,flags=re.S)
                body=re.sub(r'    p2c.p = p;.*?p2c.num = 4;','',body,flags=re.S)
                body=body[:body.index('    p[0].x')]+'    ranking_frame.fade_argb = (unsigned int)sfe->alpha << 24;\n}'
            if name=='WallPaperDisp':
                body=change(body,'    njSetTexture(&rkw.rktx_list);','    if (!ranking_gpu) { ranking_reject("ranking.wallpaper-unbound"); return; }')
                body=change(body,'njQuadTextureStart(0);','ranking_frame.background.count = 0;')
                for idx in (0,1):
                    body=change(body,'njSetQuadTexture(%d, 0xFF808080);'%idx,'')
                    body=change(body,'njDrawQuadTexture(&twt[%d], 0.1f);'%idx,'ranking_wallpaper(&twt[%d], %d, 0xFF808080u, 0.1f);'%(idx,idx))
                body=change(body,'njQuadTextureEnd();','')
            if name in ('ReadPlayLog','WritePlayLog'):
                if not re.search(r'\{\s*\}',body):raise ValueError(name)
                body=body.replace('{','{\n    (void)param1; (void)param2; /* Empty on PS2. */')
            if name=='MapScore':
                body=re.sub(r'bhFlagCk\(8, (\w+), 0\)',r'gvo_check_flag(sys->map_flags, \1)',body)
            if name in ('bhDispTimeEx','DispTime'):
                body=re.sub(r'\btime\b','elapsed',body)
            if name=='DispRank':
                # Share the Japanese letter order with the records screen. The
                # active US font page stores the printable ASCII range at zero.
                mapping=body[body.index('int code;'):body.index('bhDispFontEx(')]
                if re.findall(r'case (\d+):\s*code = (\d+);\s*break;',mapping)!=[
                        (str(1<<i),str(33+i)) for i in range(6)]:
                    raise ValueError('Review PS2 DispRank mapping')
                body=change(body,mapping,'const int letter = recvx_monitor_rank_letter(rank);\n'
                    '    if (!letter) { ranking_reject("ranking.grade"); return; }\n'
                    "    const int code = letter - ' ';\n    ")
            if name=='DispNumber': body=change(body,'{','{\n    if (num < 0 || num > 99) { ranking_reject("ranking.decimal-range"); return; }')
            if name=='ControlRanking':
                table=src[src.index('RankingMode_proc RankingMode[6]'):src.index('};',src.index('RankingMode_proc RankingMode[6]'))+2]
                table=change(table,'RankingMode_proc RankingMode[6]','static void (*const RankingMode[6])(void)')
                parts.append(re.sub(r'\b\w+\b',lambda m:names.get(m[0],m[0]),table))
            body=body.replace('rk->alpha += 12;', 'rk->alpha = (unsigned char)(rk->alpha + 12u);')
            body=body.replace('sys->time','sys->save_time').replace('sys->ev_flg','sys->event_flags').replace('sys->it_flg','sys->item_flags')
            body=body.replace('= sys->ply_id;', '= (unsigned char)sys->ply_id;').replace('~0x20000;', '~0x20000u;')
            body=re.sub(r'\b(\w+->(?:mesalpha|alpha)) << (24|0x18)',r'(unsigned int)\1 << \2',body)
            body=body.replace('rkw.alpha << 24','(unsigned)rkw.alpha << 24').replace('rkw.mesalpha << 0x18','(unsigned)rkw.mesalpha << 0x18')
            body=body.replace(name+'()',name+'(void)',1).replace('(unsigned int)(unsigned int)','(unsigned int)')
            body='static '+re.sub(r'\b\w+\b',lambda m:names.get(m[0],m[0]),body)
            body=re.sub(r'\n{3,}','\n\n','\n'.join(line.rstrip() for line in body.splitlines()))
            parts.append(emit(unit+'.c',name,old,body))
    for filename,content in [('ranking_types.inc','\n'.join(declarations)),('ranking_source.inc','\n\n'.join(parts)),
                             ('ranking_source.diff',''.join(patch)),('ranking_source.json',json.dumps(dict(pin=PIN,functions=evidence),indent=2))]:
        (out/filename).write_text(content+'\n',encoding='utf-8',newline='\n')

if __name__=='__main__':main()
