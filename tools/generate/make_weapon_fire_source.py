"""Extract pinned weapon and explosion effect families without editing upstream."""
from project_paths import WORKSPACE
from source_inputs import source_pin
import difflib
import hashlib
import json
import re

from make_pad_source import ROOT, UP, PIN, source, function
from make_knife_box_source import bodies


def write_room_light_table(out, notice):
    # Keep this independent of weapon_fire_source.c: the existing generated
    # weapon bodies and their ledger retain their exact identities.
    light = source('src/ps2/veronica/prog/light.c')
    types = source('include/ps2/veronica/prog/types.h')
    original = function(light, 'bhSetLightTab')
    source_type = re.search(r'typedef struct LGT_WK\s*\{.*?^\} LGT_WK;',
                            types, re.M | re.S)[0]
    native_type = source_type.replace('struct LGT_WK', 'struct RoomLightTableRow', 1)
    native_type = native_type.replace('} LGT_WK;', '} RoomLightTableRow;', 1)
    table_start = light.index('LGT_WK lgttab[5] =')
    table_open = light.index('{', table_start)
    rows, depth, begin = [], 0, None
    for index in range(table_open, len(light)):
        token = light[index]
        if token == '{':
            depth += 1
            if depth == 2:
                begin = index
        elif token == '}':
            if depth == 2:
                rows.append((begin, index + 1))
            depth -= 1
            if depth == 0:
                table_end = light.index(';', index) + 1
                break
    if len(rows) != 5:
        raise ValueError('Review lgttab authored table before adoption')
    row_start, row_end = rows[1]
    table_row = light[row_start:row_end]
    # bhControlPlayer writes these link values before its source helper call.
    # The pinned row already matches that player/node9 caller; reject drift.
    row_values = re.sub(r'/\*.*?\*/|//[^\n]*', '', table_row, flags=re.S)
    row_values = [value.strip() for value in row_values.strip('{} \n').split(',') if value.strip()]
    if len(row_values) != 29 or row_values[3:6] != ['1', '0', '9']:
        raise ValueError('Review lighter player/node9 table binding')
    scalar_start = original.index('    lp->flg =')
    scalar_end = original.index('    lp->waz = lp->az;') + len('    lp->waz = lp->az;')
    vector_start = original.index('    bhGetLightVector(')
    vector_end = original.index(';', vector_start) + 1
    scalar = original[scalar_start:scalar_end]
    vector = original[vector_start:vector_end]
    excluded_start = original.index('    lp->lkwkp =', scalar_end)
    excluded_end = original.index(';', original.index('    lp->light =', excluded_start)) + 1
    excluded = original[excluded_start:excluded_end]
    if re.sub(r'\s+', '', excluded) != 'lp->lkwkp=NULL;lp->light=NULL;':
        raise ValueError('Review bhSetLightTab legacy pointer gap')
    partial = ('static void source_bhSetLightTab_scalars(LGT_WK* lt, LGT_WORK* lp)\n{\n'
               + scalar + '\n' + vector + '\n}')
    signature = ('static void source_bhSetLightTab_scalars('
                 'const RoomLightTableRow *lt, RecvxRoomLightView *lp)')
    adapted = partial.replace(partial[:partial.index('\n')], signature, 1)
    adapted = adapted.replace('{\n', '{\n    NJS_VECTOR direction;\n', 1)
    fields = {
        'flg': 'flags', 'aspd': 'aspect_speed', 'lkflg': 'link_flags',
        'lkno': 'link_number', 'lkono': 'link_object', 'lsrc': 'source',
        'spc': 'spot', 'dif': 'diffuse', 'amb': 'ambient',
        'nr': 'near_range', 'fr': 'far_range',
        'iang': 'inner_angle', 'oang': 'outer_angle',
        'wspc': 'work_spot', 'wdif': 'work_diffuse', 'wamb': 'work_ambient',
        'wr': 'work_color[0]', 'wg': 'work_color[1]', 'wb': 'work_color[2]',
        'wnr': 'work_near_range', 'wfr': 'work_far_range',
        'wiang': 'work_inner_angle', 'woang': 'work_outer_angle',
        'wax': 'work_angles[0]', 'way': 'work_angles[1]', 'waz': 'work_angles[2]',
    }
    adapted = re.sub(r'lp->([A-Za-z_][A-Za-z_0-9]*)',
                     lambda match: 'lp->' + fields.get(match[1], match[1]), adapted)
    vector_adapted = ('    recvx_item_source_light_vector(lt->ax, lt->ay, lt->az, &direction);\n'
                      '    lp->vx = direction.x;\n'
                      '    lp->vy = direction.y;\n'
                      '    lp->vz = direction.z;')
    if adapted.count(vector) != 1:
        raise ValueError('Review bhSetLightTab vector tail')
    adapted = adapted.replace(vector, vector_adapted, 1)
    spans = []
    for tag, a, b, c, d in difflib.SequenceMatcher(a=partial, b=adapted, autojunk=False).get_opcodes():
        if tag != 'equal':
            spans.append({'source_start': a, 'source_end': b,
                          'generated_start': c, 'generated_end': d,
                          'source': partial[a:b], 'generated': adapted[c:d]})
    inverse = adapted
    for span in reversed(spans):
        a, b = span['generated_start'], span['generated_end']
        if inverse[a:b] != span['generated']:
            raise ValueError('Light table inverse adaptation drift')
        inverse = inverse[:a] + span['source'] + inverse[b:]
    if inverse != partial:
        raise ValueError('Light table source ranges inverse mismatch')
    table = 'static const RoomLightTableRow source_lighter_table = ' + table_row + ';'
    generated = (notice + '#include "versions/ps2/runtime/room_resource.h"\n\n'
                 + native_type + '\n\n' + table + '\n\n'
                 '/* Source scalar ranges only. Legacy lkwkp/light resets are not\n'
                 ' * adopted; work position/direction and initialized stay untouched. */\n'
                 + adapted + '\n')
    sha = lambda value: hashlib.sha256(value.encode()).hexdigest()
    (out / 'room_light_table.inc').write_text(generated, encoding='utf-8', newline='\n')
    (out / 'room_light_table.patch').write_text(''.join(difflib.unified_diff(
        partial.splitlines(True), adapted.splitlines(True),
        fromfile='light.c:bhSetLightTab.scalar-ranges',
        tofile='room_light_table.inc:source_bhSetLightTab_scalars')),
        encoding='utf-8', newline='\n')
    ledger = {
        'id': 'ROOM-LIGHT-02', 'upstream': PIN,
        'source_file': 'src/ps2/veronica/prog/light.c',
        'source_file_sha256': sha(light),
        'functions': [{
            'function': 'bhSetLightTab', 'complete': False,
            'source_sha256': sha(original),
            'extracted_source_sha256': sha(partial),
            'generated_symbol': 'source_bhSetLightTab_scalars',
            'generated_sha256': sha(adapted),
            'source_ranges': [
                {'name': 'scalar-prefix', 'start': scalar_start, 'end': scalar_end,
                 'sha256': sha(scalar)},
                {'name': 'vector-tail', 'start': vector_start, 'end': vector_end,
                 'sha256': sha(vector)},
            ],
            'excluded_source_ranges': [{
                'name': 'legacy-pointer-resets', 'start': excluded_start, 'end': excluded_end,
                'sha256': sha(excluded), 'text': excluded,
                'boundary': 'LGT_WORK lkwkp/LIGHT owner and retirement not adopted',
            }],
            'adaptation_spans': spans, 'inverse_matches_source_ranges': True,
            'wrapper_source_prefix': 'static void source_bhSetLightTab_scalars(LGT_WK* lt, LGT_WORK* lp)\n{\n',
            'field_mapping': fields,
            'caller': 'bhControlPlayer lighter -> Monitor -> recvx_room_lighter_light_install',
            'owner': 'same room_runtime.lights[1], direct scalar writes; no copyback or persistent source projection',
            'preserved_unwritten': ['wpx/wpy/wpz', 'wvx/wvy/wvz', 'exp', 'host initialized'],
            'remaining': 'legacy lkwkp/light reset owner, bhSetLighterFire object caller, actual VU/device/natural-route parity',
        }],
        'table': {
            'source_name': 'lgttab[1]', 'generated_name': 'source_lighter_table',
            'source_start': row_start, 'source_end': row_end,
            'source_row_sha256': sha(table_row), 'source_type_sha256': sha(source_type),
            'source_table_sha256': sha(light[table_start:table_end]),
            'generated_type_sha256': sha(native_type), 'generated_table_sha256': sha(table),
            'domain': 'pinned player/node9 row only; no mutable global table or object-caller projection',
        },
        'generated_file_sha256': sha(generated),
    }
    (out / 'room_light_table.json').write_text(json.dumps(ledger, indent=2) + '\n',
                                             encoding='utf-8', newline='\n')


def write_player_weapon_install(out, notice):
    from make_title_state import extract
    original = extract(source('src/ps2/veronica/prog/weapon.c'), 'bhSetWeapon')
    replacements = [
        ('void bhSetWeapon(O_WRK* op, int wpn_no, int flg)',
         'static void source_bhSetWeapon(RecvxPlayerWeaponObject *op, int wpn_no, int flg,\n'
         '    RecvxPlayerResource *player, uint32_t *player_flags, uint32_t *weapon_class,\n'
         '    RecvxRoomObjectWork body_work[14], int8_t floor)'),
        ('npSetMemory((unsigned char*)op, sizeof(O_WRK), 0);', 'memset(op, 0, sizeof(*op));'),
        ('op->flg', 'op->flags'), ('op->flr_no', 'op->floor'),
        ('plp->flr_no', 'floor'),
        ('op->mtx = (void*)op->mtxbuf; // cast was likely to a non-void type',
         '/* Host matrix[16] is inline source storage; no pointer alias. */'),
        ('op->lkono', 'op->link_node'),
        ('op->lkwkp = (unsigned char*)plp;', 'op->player = player;'),
        ('plp->wpnr_no', 'wpn_no'), ('*(int*)plp->exp0', '(*weapon_class)'),
        ('plp->flg', '(*player_flags)'), ('plp->mlwP->owP', 'body_work'),
        ('.flg', '.flags'), ('op->type = wpn_no & 0xFF;', 'op->type = (uint16_t)(wpn_no & 0xFF);'),
    ]
    adapted=original
    for before,after in replacements:
        if before not in adapted:raise ValueError('bhSetWeapon adaptation seam drift: '+before)
        adapted=adapted.replace(before,after)
    if any(t in adapted for t in ('plp->','op->mtx','O_WRK','lkwkp','->flg','.flg')):
        raise ValueError('bhSetWeapon unmapped owner')
    adapted='\n'.join(line.rstrip() for line in adapted.splitlines())+'\n'
    spans=[]
    for tag,a,b,c,d in difflib.SequenceMatcher(None,original,adapted,autojunk=False).get_opcodes():
        if tag!='equal':spans.append(dict(source_start=a,source_end=b,adapted_start=c,adapted_end=d,source=original[a:b],adapted=adapted[c:d]))
    inverse=adapted
    for span in reversed(spans):
        c,d=span['adapted_start'],span['adapted_end']
        if inverse[c:d]!=span['adapted']:raise ValueError('bhSetWeapon inverse seam drift')
        inverse=inverse[:c]+span['source']+inverse[d:]
    if inverse!=original:raise ValueError('bhSetWeapon inverse mismatch')
    (out/'player_weapon_install.inc').write_text(notice+adapted,encoding='utf-8',newline='\n')
    (out/'player_weapon_install.patch').write_text(''.join(difflib.unified_diff(original.splitlines(True),adapted.splitlines(True),fromfile='weapon.c:bhSetWeapon',tofile='player_weapon_install.inc')),encoding='utf-8',newline='\n')
    record=dict(upstream=PIN,function='bhSetWeapon',complete_body=True,registration='historical reconciliation required; no cumulative B/P increment',
        source_raw_sha256=hashlib.sha256((UP/'src/ps2/veronica/prog/weapon.c').read_bytes()).hexdigest(),
        source_sha256=hashlib.sha256(original.encode()).hexdigest(),generated_sha256=hashlib.sha256(adapted.encode()).hexdigest(),
        inverse_spans=spans,inverse_matches_source=True,
        caller='existing two-hand recvx_player_weapon_install transaction; dread.c bhReadWeaponData flg0 then1',
        owner='staged hand scalar/inline matrix and same parent flags/weapon-class/body O_WORK',
        boundary='admitted complete pair only; source calls staged before GPU then publishes after success; sparse/resource initializer remains separate')
    (out/'player_weapon_install.json').write_text(json.dumps(record,indent=2)+'\n',encoding='utf-8',newline='\n')


def write_player_weapon_object(out, notice):
    # Independent output keeps all pre-existing weapon/fire identities stable.
    if source_pin() != PIN:
        raise ValueError('Review weapon object pin')
    weapon = source('src/ps2/veronica/prog/weapon.c')
    match = re.search(r'^void bhObjWpn\(BH_PWORK\* op\)[^\n]*\n\{.*?^\}', weapon, re.M | re.S)
    if not match:
        raise ValueError('bhObjWpn source body absent')
    original = match[0]
    if hashlib.sha256(original.encode()).hexdigest() != 'ac5ced3919e754b47fb9118dcac5a7cc6b91598f9e56d6d59431586076466008':
        raise ValueError('bhObjWpn original body drift')
    table = re.search(r'^const int WpnAngTab\[21\]\[3\].*?^\};', weapon, re.M | re.S)[0]
    if hashlib.sha256(table.encode()).hexdigest() != '1a3180bb7bdb93fc528eb7d2ebe15f9f7cfb49402f58837125ea74405ae11f63':
        raise ValueError('WpnAngTab original table drift')
    replacements = [
        (original[:original.index('\n')],
         'static int source_bhObjWpn(int link_node, unsigned type, int32_t *angle_x, int32_t *angle_y, int32_t *angle_z, uint8_t player_mode0, uint8_t player_mode1)'),
        ('op->lkono', 'link_node'), ('op->type', 'type'),
        ('plp->mode1', 'player_mode1'), ('plp->mode0', 'player_mode0'),
        ('op->ax', '(*angle_x)'), ('op->ay', '(*angle_y)'), ('op->az', '(*angle_z)'),
        ('            (*angle_x) = WpnAngTab[type][0];',
         '            if (type >= 21u) return RECVX_ROOM_REQUIRED;\n'
         '            (*angle_x) = WpnAngTab[type][0];'),
    ]
    adapted = original
    for before, after in replacements:
        if not adapted.count(before):
            raise ValueError('bhObjWpn adaptation seam drift: ' + before)
        adapted = adapted.replace(before, after)
    adapted = adapted[:-1] + '    return RECVX_ROOM_OK;\n}'
    spans = []
    for tag, a, b, c, d in difflib.SequenceMatcher(a=original, b=adapted, autojunk=False).get_opcodes():
        if tag != 'equal':
            spans.append({'source_start': a, 'source_end': b, 'adapted_start': c,
                          'adapted_end': d, 'source': original[a:b], 'adapted': adapted[c:d]})
    inverse = adapted
    for span in reversed(spans):
        c, d = span['adapted_start'], span['adapted_end']
        if inverse[c:d] != span['adapted']:
            raise ValueError('bhObjWpn inverse seam drift')
        inverse = inverse[:c] + span['source'] + inverse[d:]
    if inverse != original:
        raise ValueError('bhObjWpn original inverse mismatch')
    native_table = table.replace('const int WpnAngTab', 'static const int WpnAngTab', 1)
    generated = notice + native_table + '\n\n' + adapted + '\n'
    (out / 'player_weapon_object.inc').write_text(generated, encoding='utf-8', newline='\n')
    (out / 'player_weapon_object.patch').write_text(''.join(difflib.unified_diff(
        (table + '\n\n' + original + '\n').splitlines(True),
        (native_table + '\n\n' + adapted + '\n').splitlines(True),
        fromfile='upstream/weapon.c:WpnAngTab+bhObjWpn',
        tofile='player_weapon_object.inc')), encoding='utf-8', newline='\n')
    ledger = {
        'id': 'FRAME-EQUIPMENT-HANDS-01', 'upstream': PIN,
        'source': 'src/ps2/veronica/prog/weapon.c',
        'source_raw_sha256': hashlib.sha256((UP / 'src/ps2/veronica/prog/weapon.c').read_bytes()).hexdigest(),
        'name': 'bhObjWpn', 'complete_body': True,
        'source_sha256': hashlib.sha256(original.encode()).hexdigest(),
        'adapted_sha256': hashlib.sha256(adapted.encode()).hexdigest(),
        'table_sha256': hashlib.sha256(table.encode()).hexdigest(),
        'generated_sha256': hashlib.sha256(generated.encode()).hexdigest(),
        'replacements': replacements, 'inverse_spans': spans, 'inverse_matches_source': True,
        'caller': 'Monitor hands0/1 or ordinary ID1210 -> shared source_bhObjWpn -> existing ordered tail',
        'owner': 'call-local scalar operands and borrowed authoritative angles: session hand or ordinary source O_WRK',
        'failure': 'type guard only at reached first WpnAngTab read; earlier scalar/backup/link writes retained',
        'remaining': 'complete session O_WRK; equipment2/3; ActionWeapon/wall/alpha; typed lists and actual source draw; runtime acceptance',
        'registration': 'historical identity reconciliation required before cumulative B/P changes',
    }
    (out / 'player_weapon_object.json').write_text(json.dumps(ledger, indent=2) + '\n',
                                                encoding='utf-8', newline='\n')



def write_player_weapon_action(out, notice):
    weapon = source('src/ps2/veronica/prog/weapon.c')
    match = re.search(r'^void bhActionWeapon\(BH_PWORK\* op\)[^\n]*\n\{.*?^\}', weapon, re.M | re.S)
    if not match:
        raise ValueError('bhActionWeapon source body absent')
    original = match[0]
    if hashlib.sha256(original.encode()).hexdigest() != 'fb6008c3212e759cce060e2ee69054058b5da2a115f2ddba486cbc5963060aa8':
        raise ValueError('bhActionWeapon original body drift')
    replacements = [
        (original[:original.index('\n')],
         'static int source_bhActionWeapon(RecvxEquipmentActionWork *op, const RecvxRoomRuntimeView *room,\n'
         '    uint8_t player_mode0, uint8_t player_mode1, unsigned player_id,\n'
         '    RecvxWeaponActionEffect action_effect, void *action_context, char *error, size_t error_size)'),
        ('NJS_POINT3 pos;', 'float pos[3];'),
        ('NJS_CNK_OBJECT* obp;', 'RecvxRoomObjectPose* obp;\n    RecvxRoomEquipmentEffectFields fields = {0};\n    int result;'),
        ('    obp = &op->mlwP->objP[2];',
         '    obp = op->pose && op->count > 2u ? &op->pose[2] : NULL;'),
        ('op->flg', '(*op->flags)'), ('op->mode0', '(*op->mode0)'), ('obp->pos', 'obp->position'), ('obp->ang', 'obp->angles'),
        ('plp->mode0', 'player_mode0'), ('plp->mode1', 'player_mode1'), ('sys->ply_id', 'player_id'),
        ('njSin(ang)', 'weapon_action_sine(ang)'),
        ('                bhCalcModel(op);',
         '                result = op->model ? op->model(op->context, room, error, error_size) : RECVX_ROOM_REQUIRED;\n                if (result) return result;'),
        ('pos.x', 'pos[0]'), ('pos.y', 'pos[1]'), ('pos.z', 'pos[2]'),
        ('                njCalcPoint(&op->mlwP->owP[2].mtx, &pos, (NJS_POINT3*)&sys->ef.px);',
         '                result = weapon_action_point(op, room, pos, &fields);\n                if (result) return result;'),
    ]
    # Borrow the actual shared request members; do not create another SYS.ef.
    for source_field, native_field in [('id','id'),('flg','flags'),('type','type'),('flr_no','floor'),
            ('mdlver','model_version'),('sx','scale[0]'),('sy','scale[1]'),('sz','scale[2]'),
            ('ax','angle_x'),('ay','angle_y')]:
        replacements.append(('sys->ef.' + source_field, '(*fields.' + native_field + ')'))
    replacements.append(('                bhSetEffectTb(&sys->ef, NULL, NULL, 0);',
                         '                result = weapon_action_effect(&fields, action_effect, action_context, error, error_size);\n'
                         '                if (result) return result;'))
    adapted = original
    for before, after in replacements:
        if not adapted.count(before):
            raise ValueError('bhActionWeapon adaptation seam drift: ' + before)
        adapted = adapted.replace(before, after)
    # Original pointer formation does not read node2. Admit only each reached
    # condition/store so combined flags or unhandled modes retain no-op behavior.
    lines = adapted.splitlines(True)
    adapted = ''.join((re.match(r' *', line)[0] +
        'if (!obp) return RECVX_ROOM_REQUIRED;\n' if 'obp->' in line else '') + line
        for line in lines)
    adapted = adapted[:-1] + '    return RECVX_ROOM_OK;\n}'
    spans = []
    for tag, a, b, c, d in difflib.SequenceMatcher(a=original, b=adapted, autojunk=False).get_opcodes():
        if tag != 'equal':
            spans.append({'source_start':a,'source_end':b,'adapted_start':c,'adapted_end':d,
                          'source':original[a:b],'adapted':adapted[c:d]})
    inverse = adapted
    for span in reversed(spans):
        c,d = span['adapted_start'],span['adapted_end']
        if inverse[c:d] != span['adapted']:
            raise ValueError('bhActionWeapon inverse seam drift')
        inverse = inverse[:c]+span['source']+inverse[d:]
    if inverse != original:
        raise ValueError('bhActionWeapon original inverse mismatch')
    generated = notice + adapted + '\n'
    (out/'player_weapon_action.inc').write_text(generated,encoding='utf-8',newline='\n')
    (out/'player_weapon_action.patch').write_text(''.join(difflib.unified_diff(
        original.splitlines(True),adapted.splitlines(True),fromfile='upstream/weapon.c:bhActionWeapon',
        tofile='player_weapon_action.inc')),encoding='utf-8',newline='\n')
    ledger={'id':'FRAME-EQUIPMENT-ACTION-01','upstream':PIN,'name':'bhActionWeapon',
        'complete_body':True,'classification':'complete-body-with-bounded-type9-service',
        'source_raw_sha256':hashlib.sha256((UP/'src/ps2/veronica/prog/weapon.c').read_bytes()).hexdigest(),
        'source_sha256':hashlib.sha256(original.encode()).hexdigest(),
        'adapted_sha256':hashlib.sha256(adapted.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(generated.encode()).hexdigest(),
        'replacements':replacements,'inverse_spans':spans,'inverse_matches_source':True,
        'caller':'Monitor Effect tail -> hands or hair -> shared entered source_bhActionWeapon -> original controller/tail',
        'owner':'borrowed session flags/mode0 and actual hand/model4 pose/work; actual graph SYS.ef fields; no scalar copyback',
        'remaining':'player action writer routing, wall, complete motion/list/runtime',
        'registration':'historical identity reconciliation required before cumulative B/P changes'}
    (out/'player_weapon_action.json').write_text(json.dumps(ledger,indent=2)+'\n',encoding='utf-8',newline='\n')


def adapt_effect_request(body, name):
    """Borrow the actual SYS.ef only at an original reached statement."""
    token = r'sys->ef\b'
    if not re.search(token, body):
        return body, None
    if 'recvx_request' in body:
        raise ValueError(name + ' request local collision')
    lines, statements = [], []
    for line in body.splitlines(True):
        if re.search(token, line):
            # All reviewed operands are complete single-line statements.
            # Reject new control/label/multiline forms before generation.
            if not line.strip().endswith(';') or line.count(';') != 1 or re.match(
                    r'\s*(?:if|while|for|case|else|switch)\b', line):
                raise ValueError(name + ' request statement drift: ' + line)
            indent = re.match(r' *', line)[0]
            result = ' -2' if name == 'setentry' else ''
            lines.append(indent + 'if (!recvx_request && !(recvx_request = recvx_weapon_effect_request())) return' + result + ';\n')
            statements.append(line.rstrip('\n'))
            line = re.sub(token, '(*recvx_request)', line)
        lines.append(line)
    adapted = ''.join(lines)
    opening = adapted.index('{') + 1
    adapted = adapted[:opening] + '\n    EF_WORK *recvx_request = NULL;' + adapted[opening:]
    spans = []
    for tag, a, b, c, d in difflib.SequenceMatcher(None, body, adapted, autojunk=False).get_opcodes():
        if tag != 'equal':
            spans.append({'source_start': a, 'source_end': b, 'generated_start': c,
                'generated_end': d, 'source': body[a:b], 'generated': adapted[c:d]})
    inverse = adapted
    for span in reversed(spans):
        c, d = span['generated_start'], span['generated_end']
        if inverse[c:d] != span['generated']:
            raise ValueError(name + ' request inverse span drift')
        inverse = inverse[:c] + span['source'] + inverse[d:]
    if inverse != body or re.search(token, adapted):
        raise ValueError(name + ' request inverse drift')
    return adapted, {'inverse_matches_pre_request_body': True,
        'pre_request_sha256': hashlib.sha256(body.encode()).hexdigest(),
        'generated_sha256': hashlib.sha256(adapted.encode()).hexdigest(),
        'spans': spans, 'reached_statements': statements,
        'owner': 'actual actor SYS.ef; same tagged pointer-free C type; shared pool/source generation and reciprocal binding checked',
        'failure': 'NULL latches required before reached statement; no request copy/reset/copyback; setentry -2 propagates to its three original callers; -1 remains exhausted drop'}


def main():
    if source_pin() != PIN:
        raise ValueError('Review weapon fire source before updating the pin')
    parts = ['#include "versions/ps2/runtime/weapon_fire_source_host.h"']
    evidence, patches = [], []
    parts.append('''#include <math.h>
typedef NJS_LINE NJS_PLANE;
typedef struct { NJS_POINT3 c1,c2; float r; } NJS_CAPSULE;
typedef struct { NJS_POINT3 c; float r; } NJS_SPHERE;
typedef struct { NJS_POINT3 v[8]; } NJS_BOX;
static float njInvertSqrt(float x){return 1.0f/sqrtf(x);}
static float njSqrt(float x){return sqrtf(x);}
static float njScalor(NJS_POINT3 *v){return sqrtf(v->x*v->x+v->y*v->y+v->z*v->z);}
static void njUnitVector(NJS_POINT3 *v){float n=njScalor(v);if(n>0){v->x/=n;v->y/=n;v->z/=n;}}
static float njInnerProduct(NJS_POINT3 *a,NJS_POINT3 *b){return a->x*b->x+a->y*b->y+a->z*b->z;}
''')
    parts.append(bodies())
    # The type6 spotlight shares the existing matrix and bhCheckL2Wall seams.
    # Execute its original continuous controller, not a renderer-side offset.
    for filename, name in [('ps2_NaColi.c', 'njGetPlaneNormal2'), ('objitm.c', 'bhObj006')]:
        body = function(source('src/ps2/veronica/prog/' + filename), name)
        adapted = body
        if name == 'bhObj006':
            before = 'lp = &rom->evlp[op->aspd];'
            after = 'lp = recvx_spotlight_event_light(op->aspd);'
            if body.count(before) != 1: raise ValueError('bhObj006 reached light drift')
            adapted = body.replace(before, after, 1)
            replacements = [(before, after)]
            for node in (0, 1):
                before = 'njRotateXYZ(NULL, obp[' + str(node) + '].ang[0], obp[' + str(node) + '].ang[1], obp[' + str(node) + '].ang[2]);'
                after = 'recvx_spotlight_rotate_node(op, ' + str(node) + 'u);'
                if adapted.count(before) != 3: raise ValueError('bhObj006 node read drift')
                adapted = adapted.replace(before, after)
                replacements.append((before, after))
            before = 'op->mlwP->objP[2].ang[2] = -(int)(10430.381f * atan2f(-ps0.x, -ps0.y)) - 16384;'
            after = 'recvx_spotlight_write_node2(op, -(int)(10430.381f * atan2f(-ps0.x, -ps0.y)) - 16384);'
            if adapted.count(before) != 1: raise ValueError('bhObj006 node write drift')
            adapted = adapted.replace(before, after, 1)
            replacements.append((before, after))
            # The original obp assignments are pointer borrows, not a read of
            # node bytes. Native helpers borrow the actual pose at each read.
            for before in ('    NJS_CNK_OBJECT* obp; ', '    obp = op->mlwP->objP;'):
                after = '    /* Actual room pose is borrowed at its source read below. */' if 'obp =' in before else ''
                expected = 3 if 'obp =' in before else 1
                if adapted.count(before) != expected: raise ValueError('bhObj006 pointer borrow drift')
                adapted = adapted.replace(before, after)
                replacements.append((before, after))
            inverse = adapted
            for before, after in reversed(replacements):
                if after: inverse = inverse.replace(after, before)
                else: inverse = inverse.replace('\n{\n\n', '\n{\n' + before + '\n', 1)
            if inverse != body: raise ValueError('bhObj006 inverse drift')
            patches.extend(difflib.unified_diff(body.splitlines(True), adapted.splitlines(True),
                fromfile='upstream/objitm.c:bhObj006', tofile='native/objitm.c:bhObj006'))
        parts.append(adapted)
        evidence.append({'name': name, 'sha256': hashlib.sha256(body.encode()).hexdigest(),
                         'generated_sha256': hashlib.sha256(adapted.encode()).hexdigest(),
                         'portability_patch': adapted != body,
                         'inverse_matches_source': True})
    # The item pulse is a narrow, verbatim block of bhControlObjItm. The
    # room adapter supplies its existing scalar O_WRK owner, not disk bytes.
    item_control = function(source('src/ps2/veronica/prog/objitm.c'), 'bhControlObjItm')
    start = item_control.index('                    if (op->aspd != 0)')
    end = item_control.index('                    if ((op->flg & 0x200000))', start)
    pulse = item_control[start:end].rstrip()
    parts.append('void recvx_item_source_highlight_tick(O_WRK* op)\n{\n' + pulse + '\n}')
    evidence.append({'name': 'bhControlObjItm:item-aspd',
                     'sha256': hashlib.sha256(pulse.encode()).hexdigest(),
                     'portability_patch': False})
    original_vector = function(source('src/ps2/veronica/prog/light.c'), 'bhGetLightVector')
    vector = original_vector.replace('bhGetLightVector(', 'recvx_item_source_light_vector(', 1)
    vector = vector.replace('    NJS_VECTOR pos', '    float matrix[16];\n    NJS_VECTOR pos')
    vector = vector.replace('(NULL,', '(matrix,')
    vector = vector.replace('njUnitMatrix(NULL)', 'njUnitMatrix(matrix)')
    parts.append(vector)
    evidence.append({'name': 'bhGetLightVector',
                     'sha256': hashlib.sha256(original_vector.encode()).hexdigest(),
                     'portability_patch': True})
    patches.extend(difflib.unified_diff(original_vector.splitlines(True), vector.splitlines(True),
        fromfile='upstream/light.c:bhGetLightVector', tofile='native/light.c:bhGetLightVector'))
    # Direction rotation and intermittent lamp families share the same source
    # mode/counter/RNG owner. Preserve the complete cases, including fallthrough
    # within each mode switch, instead of fixing their colors in the renderer.
    light_control = function(source('src/ps2/veronica/prog/light.c'), 'bhControlLight')
    color_start = light_control.index('                case 0:')
    color_end = light_control.index('                case 7:', color_start)
    lamp_start = light_control.index('                case 8:', color_end)
    lamp_end = light_control.index('                case 100:', lamp_start)
    transient_end = light_control.index('                case 101:', lamp_end)
    color_cases = light_control[color_start:color_end]
    thunder_case = light_control[color_end:lamp_start]
    thunder_adapted = thunder_case.replace('njSin(sys->thunder << 6)', 'njSin((int32_t)(thunder << 6))')
    if thunder_adapted == thunder_case: raise ValueError('Light thunder source drift')
    lamp_cases = light_control[lamp_start:lamp_end]
    transient_case = light_control[lamp_end:transient_end]
    adapted_lamps = lamp_cases.replace('bhGetLightVector(', 'recvx_item_source_light_vector(')
    source_ranges = [
        ('cases0..6', color_start, color_end, color_cases, color_cases),
        ('case7', color_end, lamp_start, thunder_case, thunder_adapted),
        ('cases8..13', lamp_start, lamp_end, lamp_cases, adapted_lamps),
        ('case100', lamp_end, transient_end, transient_case, transient_case),
    ]
    fragments = []
    for name, begin, end, original, adapted in source_ranges:
        spans = []
        for tag, a, b, c, d in difflib.SequenceMatcher(a=original, b=adapted, autojunk=False).get_opcodes():
            if tag != 'equal':
                spans.append({'source_start': a, 'source_end': b,
                              'generated_start': c, 'generated_end': d,
                              'source': original[a:b], 'generated': adapted[c:d]})
        inverse = adapted
        for span in reversed(spans):
            a, b = span['generated_start'], span['generated_end']
            if inverse[a:b] != span['generated']:
                raise ValueError('Light controller inverse adaptation drift')
            inverse = inverse[:a] + span['source'] + inverse[b:]
        if inverse != original:
            raise ValueError('Light controller source range inverse mismatch')
        fragments.append({'name': name, 'start': begin, 'end': end,
            'sha256': hashlib.sha256(original.encode()).hexdigest(),
            'generated_sha256': hashlib.sha256(adapted.encode()).hexdigest(),
            'adaptation_spans': spans, 'inverse_matches_source_range': True})
    lamp_body = ('void recvx_room_source_lamp_tick(LGT_WORK *lp,float color[3],float direction[3],uint32_t thunder)\n{\n'
        'float fl,r=lp->r,g=lp->g,b=lp->b,vx=direction[0],vy=direction[1],vz=direction[2];\n'
        'NJS_POINT3 vec;\nswitch(lp->type) {\n' + color_cases + thunder_adapted + adapted_lamps + transient_case + '\n}\n'
        'color[0]=r;color[1]=g;color[2]=b;direction[0]=vx;direction[1]=vy;direction[2]=vz;\n}')
    parts.append(lamp_body)
    # Extend the one existing partial identity, retaining its legacy name/hash.
    # The explicit wrapper is not a complete bhControlLight implementation.
    evidence.append({'name': 'bhControlLight/cases8..13',
        'sha256': hashlib.sha256(lamp_cases.encode()).hexdigest(), 'portability_patch': True,
        'function': 'bhControlLight', 'complete': False,
        'source_sha256': hashlib.sha256(light_control.encode()).hexdigest(),
        'generated_symbol': 'recvx_room_source_lamp_tick',
        'generated_sha256': hashlib.sha256(lamp_body.encode()).hexdigest(),
        'source_fragments': fragments,
        'inverse_scope': 'selected switch cases with explicit scalar wrapper; not complete bhControlLight',
        'caller': 'Monitor staged ordinary/event light frame -> recvx_room_light_flicker -> recvx_room_light_lamp_source',
        'owner': 'same RecvxRoomLightView and staged RNG; call-local LGT_WORK projection only',
        'remaining': 'outer light/link/device owners and full natural-route parity'})
    patches.extend(difflib.unified_diff(lamp_cases.splitlines(True), adapted_lamps.splitlines(True),
        fromfile='upstream/light.c:cases8..13', tofile='native/light.c:cases8..13'))
    collision=source('src/ps2/veronica/prog/ps2_NaColi.c')
    for name in ('njDistanceP2PL','njDistanceL2PL','njIsParalellL2PL','njCollisionCheckSS'):
        body=function(re.sub(r'\b(Float|Int|Bool)\b',lambda m:'float' if m[0]=='Float' else 'int',collision),name)
        parts.append('static '+body)
    parts.append('static '+function(source('src/ps2/veronica/prog/njplus.c'),'npCollisionCheckCC'))
    for filename,name,newname in [('hitchk.c','bhCheckInnerTriangle3','bhCheckInnerTriangle3'),
                                 ('hitchk.c','bhCheckWallType','bhCheckWallType'),
                                 ('hitchk.c','bhSetWallRefAngle','bhSetWallRefAngle'),
                                 ('hitchk.c','bhCheckWallRefAngle','bhCheckWallRefAngle'),
                                 ('hitchk.c','bhGetGroundPosition','bhGetGroundPosition'),
                                 ('hitchk.c','bhCheckWater','bhCheckWater'),
                                 ('pwksub.c','bhCheckL2Wall','recvx_weapon_wall_source'),
                                 ('hitchk.c','bhCheckWallAttrB89','recvx_weapon_wall_attr_source')]:
        text=source('src/ps2/veronica/prog/'+filename)
        pointer='ATR_WORK* '+name in text
        body=function(text.replace('ATR_WORK* '+name,'int '+name),name)
        if pointer:body=body.replace('int '+name,'ATR_WORK* '+name,1)
        adapted=body.replace(name+'(',newname+'(',1)
        parts.append(adapted)
        evidence.append({'name':name,'sha256':hashlib.sha256(body.encode()).hexdigest()})
    player = source('src/ps2/veronica/prog/player.c')
    for name in ('WpnTab', 'WpnEffTab'):
        body = re.search(r'^(?:const )?(?:WPN_TAB|EF_WORK) ' + name + r'\[[^=]+?=\s*\{.*?^\};', player, re.M | re.S)[0]
        parts.append(body)
        evidence.append({'name': name, 'sha256': hashlib.sha256(body.encode()).hexdigest()})
    extra_types = source('include/ps2/veronica/prog/effsub1.h')
    indicator_types = source('include/ps2/veronica/prog/effsub5.h')
    indicator_uv = re.search(r'typedef struct EFF5UV\s*\{.*?\}\s*EFF5UV;', indicator_types, re.S)[0]
    parts.append(indicator_uv)
    anim_types=source('include/ps2/veronica/prog/types.h')
    anim=re.search(r'typedef struct EFF_ANIM\s*\{.*?\}\s*EFF_ANIM;',anim_types,re.S)[0]
    parts.append(anim)
    parts.append('_Static_assert(sizeof(EFF_ANIM)==4, \"Source blood animation extent\");')
    parts.append('_Static_assert(sizeof(EFF5UV)==4, "Source indicator UV extent");')
    evidence.append({'name': 'EFF5UV', 'sha256': hashlib.sha256(indicator_uv.encode()).hexdigest(),
                     'portability_patch': False})
    for name in ('EXP_DRAW022_WORK', 'EXP_EFF025_WORK'):
        body = re.search(r'typedef struct ' + name + r'\s*\{.*?\}\s*' + name + ';', extra_types, re.S)[0]
        parts.append(body)
        parts.append('_Static_assert(sizeof(' + name + ')==' + ('16' if name == 'EXP_DRAW022_WORK' else '32') +
                     ', "Source scalar extra-work extent");')
        evidence.append({'name': name, 'sha256': hashlib.sha256(body.encode()).hexdigest()})
    # Machine231/232 is generated only by make_weather_source.py and
    # controlled by room animation; a second extraction creates two owners.
    for filename, names in [('pwksub.c', ['bhSetGunFire','bhSetYakkyou']),
                            ('effect.c', ['bhDeleteYakkyou']),
                            ('weapon.c', ['bhSetExplosionEffect']),
                            ('effsub0.c', ['setentry', 'effinit', 'effset', 'bhEff158', 'bhEff159', 'bhEff164', 'bhEff165']),
                            ('effsub1.c', ['bhEff000','bhEff002','bhEff003','bhDrawWeaponEffect','bhEff007','bhEff011','bhEff014','bhEff015',
                                           'bhEff113','bhEff114','bhDraw114','bhEff115','bhEff122','bhEff123','bhEff125','bhEff126','bhEff023','bhDraw024',
                                           'bhEff024','bhDraw025','bhEff025','bhDraw027','bhEff027']),
                            ('effsub4.c', ['bhEff_Sub398']),
                            ('effsub5.c', ['bhEff229', 'bhDrawWeaponEffect2', 'bhEff230',
                                'bhEff220', 'bhEff221', 'bhDrawEff221', 'bhEff240', 'bhEff241', 'bhEff242', 'bhEff243', 'bhDrawEff243', 'bhEff244',
                                'bhEff245', 'bhEff246', 'bhEff247', 'bhEff248', 'bhEff249'])]:
        text = source('src/ps2/veronica/prog/' + filename)
        for name in names:
            body = function(re.sub(r'\) // fifth parameter[^\n]*',')',text), name)
            adapted = body.replace('(void*)bhDrawWeaponEffect2', 'bhDrawWeaponEffect2')
            slow_replacements = []
            if name in ('bhEff114', 'bhEff221'):
                for before, after in [
                    ('pt = sys->ef_slow;', 'if (!recvx_weapon_effect_slow(&pt)) return;'),
                    ('op->ax += op->axp / pt;',
                     'if (!recvx_weapon_effect_slow_divisor(op->axp, pt)) return;\n            op->ax += op->axp / pt;'),
                    ('op->ay += op->ayp / pt;',
                     'if (!recvx_weapon_effect_slow_divisor(op->ayp, pt)) return;\n            op->ay += op->ayp / pt;'),
                ]:
                    if adapted.count(before) != 1:
                        raise ValueError(name + ' slow operand drift: ' + before)
                    adapted = adapted.replace(before, after, 1)
                    slow_replacements.append((before, after))
                inverse = adapted
                for before, after in reversed(slow_replacements):
                    if inverse.count(after) != 1: raise ValueError(name + ' slow inverse drift')
                    inverse = inverse.replace(after, before, 1)
                if inverse != body.replace('(void*)bhDrawWeaponEffect2', 'bhDrawWeaponEffect2'):
                    raise ValueError(name + ' slow original inverse drift')
            if name == 'bhEff122':
                # The shipped US PS2 body reads mode1*16 without a bound.
                # RM4020 selects mode1=3: the next linked data record is the
                # first bhEff123 UV at 0x326b90, not another invented decal.
                # Materialize those evidenced bytes inside one valid C array.
                if hashlib.sha256(body.encode()).hexdigest() != 'c8794935d20f7b7951dbe41eefbf4693cfe99cf4aba1858013293d2311ebd22c':
                    raise ValueError('bhEff122 original body drift')
                decal_replacements = [
                    ('static UV_WORK uvinfo_p0[3]', 'static UV_WORK uvinfo_p0[4]'),
                    ('        { 0.25f,  0.0f, 0.125f, 0.125f }',
                     '        { 0.25f,  0.0f, 0.125f, 0.125f },\n'
                     '        { 0.0f, 0.875f, 0.0625f, 0.0625f }'),
                    ('    uvp = (UV_WORK*)op->exp0 + op->mode1;',
                     '    if (op->mode1 < 0 || op->mode1 >= 4 ||\n'
                     '        op->exp0 != (unsigned char*)uvinfo_p0) {\n'
                     '        recvx_room_detail_invalid_selector(); return;\n    }\n\n'
                     '    uvp = (UV_WORK*)op->exp0 + op->mode1;'),
                ]
                for original, replacement in decal_replacements:
                    if adapted.count(original) != 1:
                        raise ValueError('bhEff122 artifact seam drift: ' + original)
                    adapted = adapted.replace(original, replacement, 1)
                inverse = adapted
                for original, replacement in reversed(decal_replacements):
                    if inverse.count(replacement) != 1:
                        raise ValueError('bhEff122 inverse seam drift')
                    inverse = inverse.replace(replacement, original, 1)
                if inverse != body:
                    raise ValueError('bhEff122 original inverse drift')
            if name == 'bhEff230':
                # Match the original unsigned comparison explicitly under
                # MSVC /W4 /WX; the host admits a nonnegative source counter.
                comparison = 'ulEff230UvInfoMax[op->lkono % 4] <= op->ct0'
                if adapted.count(comparison) != 1:
                    raise ValueError('bhEff230 counter comparison drift')
                adapted = adapted.replace(comparison,
                    'ulEff230UvInfoMax[op->lkono % 4] <= (unsigned int)op->ct0')
            if name == 'bhEff245':
                adapted = adapted.replace('eff[lNumber].lkono = op->lkono;',
                    'recvx_room_detail_child_plane(lNumber, op->lkono);')
            if name == 'bhEff246':
                # The host admits both type/mode switch domains, but MSVC
                # cannot prove that across translation units. Reject an
                # unassigned selector explicitly without inventing a UV.
                adapted = adapted.replace('EFF5UV* pInfo;', 'EFF5UV* pInfo = NULL;')
                selector_use = '    op->tv[0].u = op->tv[2].u = pInfo->u'
                if adapted.count(selector_use) != 1:
                    raise ValueError('bhEff246 UV publication drift')
                adapted = adapted.replace(selector_use,
                    '    if (!pInfo) { recvx_room_detail_invalid_selector(); return; }\n\n' + selector_use)
            if name == 'bhEff248':
                # The original parent's model work is persistent. Host model
                # projections are call-local; resolve the stable effect slot
                # against the current room generation instead of retaining it.
                adapted = adapted.replace('njSetMatrix(NULL, &((O_WRK*)opp->lkwkp)->mlwP->owP[opp->lkono].mtx);',
                    'recvx_room_detail_parent_matrix(opp);')
                adapted = adapted.replace('(lAlpha << 24)', '((uint32_t)lAlpha << 24)')
            adapted = adapted.replace('(void*)bhDrawEff243', 'bhDrawEff243')
            adapted = adapted.replace('(void*)bhDrawEff221', 'bhDrawEff221')
            if name == 'bhDrawEff221':
                adapted = adapted.replace('(pt <<', '((uint32_t)pt <<')
            if name == 'bhEff126':
                adapted = adapted.replace('((64 - (op->mdlver * 16)) << 24)',
                    '((uint32_t)(64 - (op->mdlver * 16)) << 24)')
                adapted = adapted.replace('((128 - (op->mdlver * 32)) << 24)',
                    '((uint32_t)(128 - (op->mdlver * 32)) << 24)')
            adapted = adapted.replace('(void*)bhDrawWeaponEffect', 'bhDrawWeaponEffect')
            adapted = adapted.replace('(void*)bhDraw114', 'bhDraw114')
            adapted = adapted.replace('(void*)bhDraw024', 'bhDraw024').replace('(void*)bhDraw025', 'bhDraw025')
            if name in ('bhEff024', 'bhEff025'):
                # Extra work consumes a slot in the same 512-slot source pool.
                # Payload is aligned scalar storage, not a host O_WRK overlay.
                adapted = adapted.replace('*(int*)op->exp0 = 0;', 'recvx_weapon_extra_release(op->exp0);')
            if name == 'bhDraw114':
                # Preserve PS2 wrapping of signed pt before packed shifts.
                adapted = adapted.replace('(pt <<', '((uint32_t)pt <<')
            if name == 'bhSetGunFire':
                adapted = adapted.replace('ATR_WORK* wlp;', 'ATR_WORK* wlp = NULL;')
            if name == 'bhDrawWeaponEffect2':
                # PS2's contiguous UV storage crosses row0 on lifetime tick3.
                # Express the same valid flattened storage in host C, avoiding
                # an out-of-bounds access through a six-element inner array.
                adapted = adapted.replace('&uvinfo_t01[op->mdlver][ani * 3]',
                    '(UV_WORK*)uvinfo_t01 + op->mdlver * 6 + ani * 3')
                adapted = adapted.replace('&uvinfo_t01[op->mdlver][(ani * 3) + 1]',
                    '(UV_WORK*)uvinfo_t01 + op->mdlver * 6 + ani * 3 + 1')
                adapted = adapted.replace('&uvinfo_t01[op->mdlver][(ani * 3) + 2]',
                    '(UV_WORK*)uvinfo_t01 + op->mdlver * 6 + ani * 3 + 2')
            # The source stores 16 paired pellet angles in pv scratch.
            # Keep the paired reads and writes in one typed array on x64.
            if name == 'bhEff003':
                adapted = adapted.replace('wkp = (float*)op->pv;', 'wkp = op->pellet_angles;')
            if name == 'bhDrawWeaponEffect':
                adapted = adapted.replace('wkp = &op->pv->x;', 'wkp = op->pellet_angles;')
            if name == 'bhEff002':
                # Rebind the local static UV selector when projecting live smoke.
                adapted = adapted.replace('(op->ct3 << 24)', '((uint32_t)op->ct3 << 24)')
                selector = '''switch (op->mdlver) {
    case 1: uvp=uvinfo_v1; break; case 2: case 11: uvp=uvinfo_v2; break;
    case 3: uvp=uvinfo_v3; break; case 4: uvp=uvinfo_v4; break;
    case 8: uvp=uvinfo_v8; break; case 9: uvp=uvinfo_v9; break;
    case 10: uvp=uvinfo_vz; break; default: uvp=uvinfo_v0; break;
    }
    uvp += op->ct0;'''
                adapted = adapted.replace('uvp = (UV_WORK*)op->exp0 + op->ct0;', selector)
            if name == 'bhEff159':
                # O_WRK.exp0 is a PS2 pointer and is not persisted in the
                # host scalar owner. Re-select the source-local UV bank from
                # the retained type on every frame.
                selector = '''if (op->type == 1) uvp = uvinfo_exp_1 + op->ct0;
    else uvp = uvinfo_exp_0 + op->ct0;'''
                adapted = adapted.replace('uvp = (UV_WORK*)op->exp0 + op->ct0;', selector)
            launcher_joint_replacements = []
            if name == 'bhEff027':
                token = '&plp->mlwP->owP[9].mtx'
                adapted = adapted.replace('    NJS_POINT3 ps;', '    NJS_POINT3 ps;\n    const float *joint;')
                for before in (
                    '        njCalcPoint(' + token + ', (NJS_POINT3*)&WpnTab[20].wp_fps2, (NJS_POINT3*)&op->px);',
                    '            njSetMatrix(NULL, ' + token + ');',
                    '        njCalcPoint(' + token + ', (NJS_POINT3*)&WpnTab[20].wp_fps2, (NJS_POINT3*)&sys->ef.px);',
                ):
                    indent = before[:len(before) - len(before.lstrip())]
                    after = (indent + 'if (!(joint = recvx_weapon_launcher_joint())) return;\n' +
                             before.replace(token, 'joint'))
                    if adapted.count(before) != 1:
                        raise ValueError('Linear launcher joint operand drift')
                    adapted = adapted.replace(before, after, 1)
                    launcher_joint_replacements.append((before, after))
                adapted = adapted.replace('(void*)bhDraw027', 'bhDraw027')
                adapted = adapted.replace('*(int*)op->exp0 = 0;', 'recvx_weapon_extra_release(op->exp0);')
                inverse = adapted
                for before, after in reversed(launcher_joint_replacements):
                    inverse = inverse.replace(after, before, 1)
                inverse = inverse.replace('    const float *joint;\n', '')
                inverse = inverse.replace('op->func = bhDraw027;', 'op->func = (void*)bhDraw027;')
                inverse = inverse.replace('recvx_weapon_extra_release(op->exp0);', '*(int*)op->exp0 = 0;')
                if inverse != body:
                    raise ValueError('Linear launcher joint inverse drift')
            emitter_replacements = []
            if name in ('bhSetGunFire', 'bhSetYakkyou'):
                # Preserve light/vibration/table prefixes. Resolve each matrix
                # only where the original expression consumes its operand.
                for before, after, count in [
                    ('&pp->mlwP->owP[jno].mtx', 'recvx_weapon_emitter_matrix(pp, jno)',
                     15 if name == 'bhSetGunFire' else 2),
                    ('pp->mlwP->owP[jno].mtx[', 'recvx_weapon_emitter_matrix(pp, jno)[',
                     3 if name == 'bhSetGunFire' else 0),
                    ('pp->mlwP->owP->mtx[', 'recvx_weapon_emitter_matrix(pp, 0)[',
                     0 if name == 'bhSetGunFire' else 2),
                ]:
                    if adapted.count(before) != count: raise ValueError('Emitter matrix source operand drift: ' + name)
                    if count:
                        adapted = adapted.replace(before, after)
                        emitter_replacements.append((before, after))
            cursor_replacements = []
            if 'sys->yk_ct' in adapted:
                before, after = 'sys->yk_ct', '(*sys->casing_cursor)'
                adapted = adapted.replace(before, after)
                cursor_replacements.append((before, after))
            request_parent_replacements = []
            if name in ('bhEff158', 'bhEff164', 'bhEff165'):
                # Original callers ignore exhausted -1. Missing request owner
                # is distinct: preserve their earlier prefix and stop.
                calls = re.findall(r'^( +)(setentry\([^;]+\));', adapted, re.M)
                if len(calls) != 1:
                    raise ValueError(name + ' setentry caller drift')
                indent, call = calls[0]
                before, after = call + ';', 'if (' + call + ' == -2) return;'
                if adapted.count(before) != 1:
                    raise ValueError(name + ' setentry operand drift')
                adapted = adapted.replace(before, after, 1)
                request_parent_replacements.append((before, after))
            magazine_replacements = []
            if name == 'bhEff007':
                for before, after in (
                    ('sys->obwp->mlwP->objP[2].evalflags |= 0x8;',
                     'if (!recvx_weapon_hide_magazine_hand_node()) return;'),
                    ('CallPlayerWeaponSeEx((NJS_POINT3*)&op->px, 259, 0);',
                     'if (!recvx_weapon_magazine_sound((NJS_POINT3*)&op->px)) return;'),
                ):
                    if adapted.count(before) != 1:
                        raise ValueError('Magazine helper operand drift')
                    adapted = adapted.replace(before, after, 1)
                    magazine_replacements.append((before, after))
                inverse = adapted
                for before, after in reversed(magazine_replacements):
                    inverse = inverse.replace(after, before, 1)
                if inverse != body:
                    raise ValueError('Magazine helper inverse drift')
            adapted, request_owner = adapt_effect_request(adapted, name)
            parts.append(adapted)
            row = {'name': name, 'sha256': hashlib.sha256(body.encode()).hexdigest(),
                   'portability_patch': adapted != body}
            if magazine_replacements:
                row.update(complete=True, source_file='src/ps2/veronica/prog/effsub1.c',
                    original_sha256=row['sha256'], generated_symbol=name,
                    generated_sha256=hashlib.sha256(adapted.encode()).hexdigest(),
                    helper_inverse_matches_source=True, helper_replacements=magazine_replacements,
                    caller='bhCPM2_act_rld -> bhSetMagazine -> bhControlEffect/ID7 -> bhDrawPolEffect',
                    owner='generation-bound weapon work in shared512, live right-hand flags and ARMS audio')
            if name in ('bhEff027', 'bhDraw027'):
                row.update(complete=True, source_file='src/ps2/veronica/prog/effsub1.c',
                    original_sha256=row['sha256'], generated_symbol=name,
                    generated_sha256=hashlib.sha256(adapted.encode()).hexdigest(),
                    inverse_matches_source=True, joint_replacements=launcher_joint_replacements,
                    caller='bhSetGunFire case 20 -> bhControlEffect/ID27 -> bhDraw027',
                    owner='generation-bound weapon work and ExtraPayload in shared512, current player joint9')
            if name == 'bhEff014':
                before, after = '(op->ct1 << 24)', '((uint32_t)op->ct1 << 24)'
                if body.count(before) != 4 or adapted != body:
                    raise ValueError('Shotgun effect alpha operand drift')
                adapted = body.replace(before, after)
                if adapted.replace(after, before) != body:
                    raise ValueError('Shotgun effect original inverse drift')
                parts[-1] = adapted
                row.update(complete=True, source_file='src/ps2/veronica/prog/effsub1.c',
                    original_sha256=row['sha256'], generated_symbol=name,
                    generated_sha256=hashlib.sha256(adapted.encode()).hexdigest(),
                    portability_patch=True, inverse_matches_source=True, replacements=[[before, after]],
                    caller='bhSetGunFire case 11 -> bhControlEffect/ID14 -> bhDrawTrsEffect3D',
                    owner='generation-bound weapon work in the shared 512-slot pool')
            if slow_replacements:
                row.update({'generated_sha256': hashlib.sha256(adapted.encode()).hexdigest(),
                    'slow_replacements': slow_replacements, 'slow_inverse_matches_source': True,
                    'slow_owner': 'live signed SYS.ef_slow borrowed only at reached source branch',
                    'slow_failure': 'required preserves mode0 RNG/field prefix; each division checked in source order; current-slot mirror retained'})
            if name == 'bhEff122':
                row.update({'generated_sha256': hashlib.sha256(adapted.encode()).hexdigest(),
                    'inverse_matches_source': True, 'artifact_replacements': decal_replacements,
                    'artifact': {'name': 'SLUS_201.84',
                        'sha1': 'f6c26ed664c2de72627fea5323b0d6a931601e13',
                        'function': '0x233c90+0x11c', 'table': '0x326b60+0x30',
                        'adjacent_record': '0x326b90+0x10',
                        'adjacent_bytes_le': '000000000000603f0000803d0000803d'},
                    'caller': 'existing shared room-detail tick; RM4020 EVT mode1=3',
                    'owner': 'existing generation-bound persistent weapon O_WRK/shared512; static UV token unchanged',
                    'boundary': 'only shipped mode1 0..3 is materialized; reached UV rejection preserves initialization/ani_ct prefix; higher cross-object reads remain unsupported; no new source identity'})
            if name == 'bhEff_Sub398':
                if not request_owner or request_owner['pre_request_sha256'] != hashlib.sha256(body.encode()).hexdigest():
                    raise ValueError('bhEff_Sub398 must remain identical before request-owner adaptation')
                row.update({'complete': True, 'source': filename,
                    'generated_sha256': hashlib.sha256(adapted.encode()).hexdigest(),
                    'source_equal': False, 'source_equal_before_request_adaptation': True,
                    'caller': 'bhHEffectSet -> shared weapon effect tick',
                    'owner': 'persistent O_WRK in generation-bound shared 512-slot pool'})
            if cursor_replacements:
                row['generated_sha256'] = hashlib.sha256(adapted.encode()).hexdigest()
                row['shared_casing_cursor_replacements'] = cursor_replacements
                row['shared_casing_cursor_owner'] = 'call-scoped shared effect-pool borrow; no copyback'
            if emitter_replacements:
                row.update({'generated_sha256': hashlib.sha256(adapted.encode()).hexdigest(),
                    'emitter_matrix_replacements': emitter_replacements,
                    'emitter_matrix_owner': 'call-scoped original player descriptor/actual O_WORK node; explicit snapshot APIs retain their independent parent',
                    'emitter_matrix_failure': 'returned provider error unwinds only to weapon cleanup; original light/table/effect prefixes retained'})
            if request_owner:
                row['shared_request_owner'] = request_owner
                row['generated_sha256'] = hashlib.sha256(adapted.encode()).hexdigest()
            if request_parent_replacements:
                row['request_parent_replacements'] = request_parent_replacements
                row['request_parent_failure'] = 'only new owner refusal -2 stops; original allocation -1 still ignored'
            evidence.append(row)
            if adapted != body:
                patches.extend(difflib.unified_diff(body.splitlines(True), adapted.splitlines(True),
                    fromfile='upstream/' + filename + ':' + name,
                    tofile='native/' + filename + ':' + name))
    out = WORKSPACE / 'source/build/generated'
    out.mkdir(parents=True, exist_ok=True)
    notice = '/* Generated from recvx-decomp ' + PIN + '.\n' + (UP / 'LICENSE').read_text(encoding='utf-8').replace('*/', '* /') + '\n*/\n'
    (out / 'weapon_fire_source.c').write_text(notice + '\n\n'.join(parts) + '\n', encoding='utf-8', newline='\n')
    (out / 'weapon_fire_portability.patch').write_text(''.join(patches), encoding='utf-8', newline='\n')
    (WORKSPACE / 'source/build/reports/data/weapon_fire_source.json').write_text(json.dumps({
        'upstream': PIN, 'functions_and_tables': evidence,
        'functions': [row for row in evidence if row['name'] in ('bhEff007', 'bhEff014')],
        'ownership': 'Original weapon, fragment, valve water115/type0 with015 children, pickup123, room indicator230, room explosion158/164/165->159, explosion23/24/25, room detail122/125->126 and240..249 with221 child, bhObj006 spotlight and light types0..13,100 families own continuous control; case7 borrows the bhEff105-produced live SYS.thunder. Persistent effects and extra payloads share the 512-slot allocation domain; host draw packets are derived. Item aspd pulse, spotlight pose/event-light fields and lamp mode/counters/angles remain authoritative in room state and are projected only for original source execution.',
        'acceptance_scope': 'Event weapons4/21/22 (Alfred authored effect3 flash and effect2/type6/model1 smoke), HEffect113/types0..2 with114 children, resident water115/type0 with015/type0,1 registration33, room/script allocated123 with authored colors, indicator230 with room414 palette/UV selection, room explosion159 with authored UV/palette and165 wall/floor reflection, item aspd model lighting, bhSetExplosionEffect with complete23/24/25 consumers, and room detail122/125->126 and240..249/221 with35/41/421..427 room registrations, including RM0050 water245->246. Runtime acceptance remains pending; damaging bhSetExplosion and enemy0 remain separate required dependencies.'
    }, indent=2) + '\n', encoding='utf-8', newline='\n')
    write_room_light_table(out, notice)
    write_player_weapon_object(out, notice)
    write_player_weapon_action(out, notice)
    write_player_weapon_install(out, notice)



if __name__ == '__main__':
    main()
