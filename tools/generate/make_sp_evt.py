"""Generate the pinned sp_evt computer family; native effects stay checked services."""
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
        raise ValueError('Review sp_evt pin')
    original = source('src/ps2/veronica/prog/sp_evt.c')
    types = source('include/ps2/veronica/prog/types.h')
    notice = '/* AshfordFamily/recvx-decomp ' + PIN + '\n' + (ROOT/'deps/sources/recvx-decomp/LICENSE').read_text() + '*/\n'
    work = re.search(r'typedef struct COM_EVT_WORK\s*\{.*?\} COM_EVT_WORK;', types, re.S)[0]
    work = work.replace('NJS_TEXNAME', 'void*').replace('NJS_TEXLIST', 'SpTextureList')
    work = work.replace('NJS_LINE', 'SpLine').replace('QUAD', 'SpQuad').replace('COM_EVT_WORK', 'SpWork')
    tables = original[original.index('char* comevt_message_tst'):original.index('bhCtrSpEvtCom_mode0_proc bhCtrSpEvtCom_mode0')]
    tables = tables.replace('char* comevt_message', 'const char* comevt_message').replace('const const ', 'const ')
    tables = tables.replace('void* comevt_message_tab', 'const char* const* comevt_message_tab')
    tables = tables.replace('void* comevt_script_tab', 'unsigned char* comevt_script_tab')
    tables = tables.replace('void* comevt_acs_tab', 'SpQuad* comevt_acs_tab').replace('QUAD', 'SpQuad')
    tables = re.sub(r'^(const char\*|unsigned char\*?|SpQuad\*?) ', r'static \1 ', tables, flags=re.M)
    names = ['bhControlSpEvtComputer', 'bhKeepSpEvtComputer', 'bhInitSpEvtComputer', 'bhMainSpEvtComputer', 'bhEntrySpEvtComputer',
             'bhDrawSpEvtComputer', 'bhDrawSpEvtComTime', 'bhDrawSpEvtComVal',
             'bhDrawSpEvtComBar', 'bhSetSpEvtComFade', 'bhCalcSpEvtComFade',
             'bhDrawSpEvtComFade', 'bhEntrySpEvtBoxLine', 'bhDrawSpEvtBoxLine',
             'bhClearComEvtText', 'bhInitComEvtScript', 'bhControlComEvtScript',
             'bhControlComEvtKeyboard']
    replacements = {
        'COM_EVT_WORK': 'SpWork', 'NJS_LINE': 'SpLine', 'QUAD': 'SpQuad',
        'NJS_POINT2COL': 'SpPointColors', 'NJS_POINT2': 'SpPoint', 'NJS_COLOR': 'SpColor',
        'SYS_RTC_DATE': 'SpDate',
        'ce->word[ce->wordn][ce->kbn]     = adt + 32;':
            'ce->word[ce->wordn][ce->kbn]     = (unsigned char)(adt + 32);',
        'bhGetFreeMemory(sizeof(SpWork), 32)': 'bhGetFreeMemory((int)sizeof(SpWork), 32)',
        'CallSystemSe(': 'sp_sound(', 'njSin(': 'sp_sin(', 'rand()': 'sp_rand()',
        'njSetTexture(&ce->com_tlist);': 'sp_bind_texture();',
        'njUserClipping(': 'sp_clip(', 'njQuadTextureStart(': 'sp_quad_start(',
        'njQuadTextureEnd(': 'sp_quad_end(', 'njSetQuadTexture(': 'sp_quad_texture(',
        'njDrawQuadTexture(': 'sp_quad(', 'njDrawPolygon2D(': 'sp_polygon(',
        'bhDrawSpEvtComCharacter();': 'sp_character();',
        'while (TRUE)': 'while (1)',
        # Source -1 denotes opaque white in the unsigned ARGB color table.
        'qtbcol[0] = -1;': 'qtbcol[0] = 0xffffffffu;',
        'qtbcol[1] = -1;': 'qtbcol[1] = 0xffffffffu;',
        # Same ordered byte reads as the pinned enhanced TARGET_PC fixes.
        'ce->scp = ce->sclb[*ce->scp++];':
            '{ unsigned label = *ce->scp++; ce->scp = ce->sclb[label]; }',
        'flgno = *ce->scp++ | (*ce->scp++ << 8);':
            'flgno = *ce->scp++;\n            flgno = (unsigned short)(flgno | ((unsigned)*ce->scp++ << 8));',
        'bhControlComEvtScript(&sys->com_md1);': 'bhControlComEvtScript();',
        '*(int*)&sys->com_md0 = 2;': 'sys->com_md0 = 2; sys->com_md1 = 0;',
        'npSetMemory((unsigned char*)ce, sizeof(SpWork), 0);': 'memset(ce, 0, sizeof(*ce));',
        'njMemCopy4(&palbuf[3072], palbuf, 1024);': 'if (!sp_push_palette()) return;',
        'ce->com_tlist.nbTexture = bhSetMemPvpTexture(&ce->com_tlist, sys->subtxp, 0);':
            'if (!sp_load_textures()) return;\n    ce->com_tlist.nbTexture = 3;',
        'njTextureFilterMode(0);': '/* Snapshot consumer uses point filtering. */',
        'njColorBlendingMode(0, 8);': '/* Source ALPHA SRC. */',
        'njColorBlendingMode(1, 6);': '/* Source INV_SRC. */',
        'syRtcInit()': 'sp_rtc_init()', 'syRtcGetDate(': 'sp_rtc_date(',
        'njMemCopy4(ce->txt[0], ce->txt[1], 290);': 'memmove(ce->txt[0], ce->txt[1], 290u*sizeof(uint32_t));',
        'npSetMemoryL(ce->txt[10], 29, 0);': 'memset(ce->txt[10], 0, sizeof(ce->txt[10]));',
        'npSetMemoryL((unsigned int*)ce->txt, sizeof(ce->txt) / 4, 0);': 'memset(ce->txt, 0, sizeof(ce->txt));',
        'unsigned int* mstb;': 'const char* const* mstb;',
        '((unsigned char***)comevt_message_tab)[sys->com_num][ce->txmes]':
            '(unsigned char*)comevt_message_tab[sys->com_num][ce->txmes]',
        'bhStFlg(sys->ev_flg, flgno);': 'file_set_flag(sys->event_flags, flgno);',
        'bhDispMessage(68.0f, 434 - (ce->mes_ln * 30), -0.9f, 0, ce->mes_no, 0, 0);':
            'sp_message(68.0f, (float)(434 - (ce->mes_ln * 30)), ce->mes_no);',
    }
    bodies, rows, patch = [], [], []
    for name in names:
        old = extract(original, name)
        new = old
        for before, after in replacements.items():
            new = new.replace(before, after)
        for symbol in names:
            new = re.sub(r'\b' + symbol + r'\b', 'sp_' + symbol, new)
        new = new.replace('SpLine line;', 'SpLine line = {0};')
        new = new.replace('SpDate date;', 'SpDate date = {0};')
        # PS2 color bit patterns use unsigned shifts on the host.
        new = new.replace('nn << 24', '(uint32_t)nn << 24')
        new = new.replace('(int)(0.75f * ce->mwin_alp) << 24', '(uint32_t)(0.75f * ce->mwin_alp) << 24')
        new = new.replace('(ce->cwin_alp / 2) << 24', '(uint32_t)(ce->cwin_alp / 2) << 24')
        new = re.sub(r'\(ce->lnct\[i\] << (\d+)\)', r'((uint32_t)ce->lnct[i] << \1)', new)
        new = new.replace('1 << bit', '1u << bit').replace('1 << *ce->scp++', '1u << *ce->scp++')
        new = new.replace('(char)*ce->scp++ << 8', '(int)(signed char)*ce->scp++ * 256')
        # Convert source integer geometry only where it enters float arithmetic.
        for expression in ('((7 - (i - 1)) * 6)', '((7 - i) * 6)', '((i + 1) * 30)',
                           '(ce->kx * 44)', '(ce->ky * 40)', '(j * 16)', '(i * 20)',
                           '(ce->tx * 16)', '(ce->ty * 20)'):
            new = new.replace(expression, '(float)' + expression)
        new = new.replace('-sp_rand() /', '(float)-sp_rand() /')
        if name == 'bhControlComEvtScript':
            new = new.replace('    unsigned char cmd;    \n', '')
        new = re.sub(r'(ce->bar_ct\[i\] = )([^;\n]+);',r'\1(int)(\2);',new)
        new = re.sub(r'(flgno = )([^;\n]+);',r'\1(unsigned short)(\2);',new)
        # Source int arithmetic feeds original float geometry. Preserve it
        # before an explicit conversion, avoiding MSVC C4244 under /WX.
        float_lvalue = r'((?:(?:qt(?:\[\d+\])?)(?:->|\.)[xyuv][12]|line\.[pv][xy]|cy|ce->bar\[i\]\[\d\])\s*= )'
        new = re.sub(float_lvalue+r'([^;\n]+);',r'\1(float)(\2);',new)
        # Integer UV numerators enter float only after their source arithmetic.
        new = re.sub(r'\(float\)\(([^;\n]+?)\s+/ 512\.0f\)', r'((float)(\1) / 512.0f)', new)
        # Native projection preserves original short fields, with explicit MSVC narrowing.
        for field in ('mwin_alp','swin_alp','cwin_alp','tx','ty','wordmax','wdx','wdy','kx','ky','khk','krep','kbn','wordn','chr_no','mtn_no','frm_no','caxn','cayn','cazn','cax','cay','caz'):
            narrow = 'char' if field in ('wordmax','wordn') else 'short'
            new = re.sub(r'(ce->'+field+r' = )([^;\n]+);', r'\1('+narrow+r')(\2);', new)
        new = new.replace('a = 254.0f * fabsf(sp_sin(ce->curct));', 'a = (unsigned int)(254.0f * fabsf(sp_sin(ce->curct)));')
        new = new.replace('nn = (unsigned int)(ce->fsrc * 255.0f);', 'nn = (int)(ce->fsrc * 255.0f);')
        new = re.sub(r'\(ce->(mwin_alp|swin_alp|cwin_alp) << 24\)',r'((uint32_t)ce->\1 << 24)',new)
        new = new.replace('qtbcol[1] = (ce->mwin_alp << 24)', 'qtbcol[1] = ((uint32_t)ce->mwin_alp << 24)')
        new = 'static ' + new
        if name == 'bhControlSpEvtComputer':
            if new.replace('static ', '', 1).replace('sp_bhControlSpEvtComputer', name) != old:
                raise ValueError('Computer dispatcher complete-body inverse drift')
        bodies.append(new)
        rows.append({'function':name,'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
                     'generated_sha256':hashlib.sha256(new.encode()).hexdigest()})
        if name == 'bhControlSpEvtComputer':
            rows[-1].update({'complete':True, 'classification':'complete-source-production-wired',
                'generated_symbol':'sp_bhControlSpEvtComputer',
                'replacements':[['void bhControlSpEvtComputer()', 'static void sp_bhControlSpEvtComputer()']],
                'caller':'task17 -> recvx_monitor_comp_event_tick',
                'owner':'live SYS.com_md0 and source init/main with checked native exit/resource owners',
                'failure':'bounds checked before source table dispatch; first failure retained until checked room/session retirement',
                'remaining':'native exit services and unsupported computer families are not full source exit parity'})
        patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='sp_evt.c:'+name,tofile='sp_evt.inc:'+name))
    exit_old = extract(original, 'bhExitSpEvtComputer')
    exit_replacements = [
        ['void bhExitSpEvtComputer()', 'static void sp_bhExitSpEvtComputer(unsigned char *saved)'],
        ['COM_EVT_WORK* ce;', 'SpWork* ce;'],
        ['syRtcFinish();', '/* Pinned syRtcFinish has an empty body; no retained RTC resource. */'],
        ['njReleaseTexture(&ce->com_tlist);', 'if (!sp_exit_release(&ce->com_tlist)) return;'],
        ['bhGarbageTexture(NULL, 0);', 'if (!sp_exit_collect()) return;'],
        ['rom->mdl.texP != NULL', 'room_main_textures != NULL'],
        ['bhCopyMainmem2Texmem(rom->mdl.texP);', 'if (!sp_exit_restore_room()) return;'],
        ['njMemCopy4(palbuf, &palbuf[3072], 1024);', 'if (!sp_exit_palette_copy()) return;'],
        ['sys->sp_flg = -1;', 'sys->sp_flg = UINT32_MAX;'],
        ['sys->st_flg', 'sys->state_flags'],
        ['~0x4000000;', '~0x4000000u;'],
        ['~0x400000;', '~0x400000u;'],
        ['~0x80;', '~0x80u;'],
        ['sys->sbs_sp', 'saved'],
        ['bhStandPlayerMotion();', 'sp_exit_stand();'],
    ]
    exit_generated = exit_old
    operations = []
    for before, after in exit_replacements:
        if exit_generated.count(before) != 1:
            raise ValueError('Computer complete exit replacement drift: ' + before)
        offset = exit_generated.index(before)
        exit_generated = exit_generated[:offset] + after + exit_generated[offset + len(before):]
        operations.append([offset,before,after])
    inverse = exit_generated
    for offset,before,after in reversed(operations):
        if inverse[offset:offset+len(after)] != after:
            raise ValueError('Computer complete exit inverse operation drift')
        inverse = inverse[:offset] + before + inverse[offset+len(after):]
    if inverse != exit_old:
        raise ValueError('Computer complete exit inverse drift')
    bodies.append(exit_generated)
    rows.append({'function':'bhExitSpEvtComputer', 'complete':True,
        'classification':'complete-source-production-wired',
        'source_scope':'complete function with checked native resource services',
        'generated_symbol':'sp_bhExitSpEvtComputer',
        'source_sha256':hashlib.sha256(exit_old.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(exit_generated.encode()).hexdigest(),
        'replacements':exit_replacements, 'replacement_operations':operations, 'exact_inverse':True,
        'caller':'task17 -> sp_bhControlSpEvtComputer -> sp_dispatch_exit -> sp_exit',
        'owner':'live SYS/COM_EVT_WORK, shared registry room save, source palbuf and checked saved arena cursor',
        'failure':'checked services return after source prefixes; shared sp_failure refuses replay, cleanup only after success',
        'RTC':'pinned syRtcFinish empty body mapped inline; not counted separately',
        'remaining':'raw PS2 memory/GS device representation and unsupported computer families; no runtime parity claim'})
    patch.extend(difflib.unified_diff(exit_old.splitlines(True),exit_generated.splitlines(True),
        fromfile='sp_evt.c:bhExitSpEvtComputer',tofile='sp_evt.inc:complete-exit'))
    # Complete shared Game request control; native owners remain checked seams.
    subtask_old = extract(source('src/ps2/veronica/prog/system.c'), 'bhCheckSubTask')
    subtask_replacements = [
        ['void bhCheckSubTask()', 'static int source_bhCheckSubTask(void)'],
        ['sys->st_flg', 'sys->state_flags'],
        ['plp->flg', 'sys->player_flags'],
        ['PauseBtn', 'sys->pause_button'],
        ['BackColorFlag', 'sys->back_color_enabled'],
        ['return;', 'return 1;'],
        ['*(int*)&sys->typ_md0 = 0;', 'if (!subtask_typewriter_begin()) return 0;'],
        ['sys->state_flags |= 0x4000000;', 'if (!subtask_computer_admit()) return 0;\n            sys->state_flags |= 0x4000000;'],
        ['bhKeepSpEvtComputer();', 'if (!subtask_computer_keep()) return 0;'],
        ['*(int*)&sys->com_md0 = 0;', 'sys->com_md0 = sys->com_md1 = 0;'],
        ['*(int*)&sys->mn_mode0 = 7;', 'if (!subtask_computer_publish()) return 0;'],
        ['AllStopEnemySe();', 'if (!subtask_stop_enemies()) return 0;'],
        ['*(int*)&sys->mn_mode0 = 5;', 'if (!monitor_queue_publish(5u, "bhCheckSubTask.inventory")) return 0;'],
        ['sys->mpmd = 0;', 'if (!subtask_map_begin()) return 0;'],
        ['*(int*)&sys->opt_md0 = 0;', 'if (!subtask_options_begin()) return 0;'],
        ['~0x8000;', '~0x8000u;'],
        ['~0x400;', '~0x400u;'],
        ['~0x10000;', '~0x10000u;'],
    ]
    subtask_generated = subtask_old
    operations = []
    for before, after in subtask_replacements:
        positions = [m.start() for m in re.finditer(re.escape(before), subtask_generated)]
        if not positions:
            raise ValueError('Subtask replacement drift: ' + before)
        for offset in reversed(positions):
            subtask_generated = subtask_generated[:offset] + after + subtask_generated[offset+len(before):]
            operations.append([offset,before,after])
    # The second typ_md write is the Options branch, not a Typewriter request.
    token = 'if (!subtask_typewriter_begin()) return 0;'
    offset = subtask_generated.rindex(token)
    replacement = 'sys->typ_md0 = sys->typ_md1 = 0;'
    subtask_generated = subtask_generated[:offset] + replacement + subtask_generated[offset+len(token):]
    operations.append([offset,token,replacement])
    offset = subtask_generated.rindex('}')
    subtask_generated = subtask_generated[:offset] + '    return 1;\n}' + subtask_generated[offset+1:]
    operations.append([offset,'}', '    return 1;\n}'])
    inverse = subtask_generated
    for offset,before,after in reversed(operations):
        if inverse[offset:offset+len(after)] != after:
            raise ValueError('Subtask inverse operation drift')
        inverse = inverse[:offset] + before + inverse[offset+len(after):]
    if inverse != subtask_old:
        raise ValueError('Subtask complete inverse drift')
    bodies.append(subtask_generated)
    rows.append({'function':'bhCheckSubTask','source_file':'system.c',
        'complete':True,'classification':'complete-source-production-wired',
        'generated_symbol':'source_bhCheckSubTask',
        'source_sha256':hashlib.sha256(subtask_old.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(subtask_generated.encode()).hexdigest(),
        'replacement_operations':operations,'exact_inverse':True,
        'caller':'task7 Game before bhMainSequence; ordinary and explicit smoke same Monitor owner',
        'owner':'live SYS request flags/input; checked computer/options/typewriter/Monitor queue and shared enemy sound owner',
        'failure':'retain source branch prefixes and refuse replay until cold session retirement',
        'portability':'native-width mode writes, unsigned masks; source predicates unchanged',
        'remaining':'MAP has no real resource/task owner: reject at mpmd assignment after shared AllStopEnemySe; no MAP completion or runtime parity claim'})
    patch.extend(difflib.unified_diff(subtask_old.splitlines(True),subtask_generated.splitlines(True),
        fromfile='system.c:bhCheckSubTask',tofile='sp_evt.inc:complete-subtask'))
    declarations = '\n'.join(body[:body.index('{')].strip()+';' for body in bodies)
    dispatch_original = re.search(r'bhCtrSpEvtCom_mode0_proc bhCtrSpEvtCom_mode0\[3\] =\s*\{.*?\};', original, re.S)[0]
    dispatch_table = dispatch_original.replace('bhCtrSpEvtCom_mode0_proc bhCtrSpEvtCom_mode0[3]', 'static void (*const bhCtrSpEvtCom_mode0[3])()')
    for symbol in ['bhInitSpEvtComputer', 'bhMainSpEvtComputer']:
        dispatch_table = dispatch_table.replace(symbol, 'sp_' + symbol)
    dispatch_table = dispatch_table.replace('bhExitSpEvtComputer', 'sp_dispatch_exit')
    dispatch_table = '\n'.join(line.rstrip() for line in dispatch_table.splitlines())
    out = WORKSPACE/'source/build/generated'
    (out/'sp_evt_types.inc').write_text(notice+work+'\n',encoding='utf-8')
    (out/'sp_evt.inc').write_text(notice+tables+'\n'+declarations+'\n'+dispatch_table+'\n'+'\n'.join(bodies),encoding='utf-8')
    (out/'sp_evt.json').write_text(json.dumps({'pin':PIN,
        'source_sha256':hashlib.sha256(original.encode()).hexdigest(),
        'types_sha256':hashlib.sha256(types.encode()).hexdigest(),
        'dispatch_table':{'source_sha256':hashlib.sha256(dispatch_original.encode()).hexdigest(),
            'generated_sha256':hashlib.sha256(dispatch_table.encode()).hexdigest(),
            'source':dispatch_original,'generated':dispatch_table,
            'exit_adapter':'sp_dispatch_exit -> sp_exit admission/cleanup -> complete sp_bhExitSpEvtComputer'},
        'functions':rows,'replacements':replacements,
        'scope':'complete selected scanner control/script/draw functions; host init services and exit; production admits password computers1/2/7, Albinoid information computer3 with native Easy preview, and scanner computers4/5/6; keyboard uses original COM_EVT_WORK/pad owner'},indent=2)+'\n',encoding='utf-8')
    (out/'sp_evt.patch').write_text(''.join(patch),encoding='utf-8')


if __name__ == '__main__':
    main()
