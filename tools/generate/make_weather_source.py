"""Extract the pinned smoke/weather source family; never edit upstream."""
from project_paths import WORKSPACE
from source_inputs import source_pin
from make_pad_source import ROOT, UP, PIN, source, function
import difflib
import hashlib
import json
import re


def adapt_effect_request(body, name):
    """Borrow the actual SYS.ef at the original reached statement only."""
    token = r'sys->ef\b'
    if not re.search(token, body):
        return body, None
    if name not in ('setentry', 'bhEff101', 'bhEff231') or 'recvx_request' in body:
        raise ValueError('Weather request producer drift: ' + name)
    lines, statements = [], []
    for line in body.splitlines(True):
        if re.search(token, line):
            if not line.strip().endswith(';') or line.count(';') != 1 or re.match(
                    r'\s*(?:if|while|for|case|else|switch)\b', line):
                raise ValueError(name + ' request statement drift: ' + line)
            indent = re.match(r' *', line)[0]
            result = ' -2' if name == 'setentry' else ''
            lines.append(indent + 'if (!recvx_request && !(recvx_request = recvx_weather_effect_request())) return' + result + ';\n')
            statements.append(line.rstrip('\n'))
            line = re.sub(token, '(*recvx_request)', line)
        lines.append(line)
    adapted = ''.join(lines)
    opening = adapted.index('{') + 1
    adapted = adapted[:opening] + '\n    EF_WORK *recvx_request = NULL;' + adapted[opening:]
    spans = []
    for tag, a, b, c, d in difflib.SequenceMatcher(None, body, adapted, autojunk=False).get_opcodes():
        if tag != 'equal':
            spans.append(dict(source_start=a, source_end=b, generated_start=c,
                generated_end=d, source=body[a:b], generated=adapted[c:d]))
    inverse = adapted
    for span in reversed(spans):
        c, d = span['generated_start'], span['generated_end']
        if inverse[c:d] != span['generated']:
            raise ValueError(name + ' request inverse span drift')
        inverse = inverse[:c] + span['source'] + inverse[d:]
    if inverse != body or re.search(token, adapted):
        raise ValueError(name + ' request inverse drift')
    return adapted, dict(inverse_matches_pre_request_body=True,
        pre_request_sha256=hashlib.sha256(body.encode()).hexdigest(), spans=spans,
        reached_statements=statements,
        owner='actual actor SYS.ef; compatible tagged13-field type; reciprocal pool/generation borrow',
        failure='NULL latches required before request statement; no copy/reset/copyback; original -1 full-pool drop retained')


def main():
    from make_screen_effects import generate
    generate()
    from make_trs_draw_source import generate as generate_trs_draw
    generate_trs_draw()
    from make_screen_draw_source import generate as generate_screen_draw
    generate_screen_draw()
    generate_weather()


def generate_weather():
    if source_pin() != PIN:
        raise ValueError('Review weather family before updating upstream')
    parts = ['#include "versions/ps2/runtime/weather_source_host.h"']
    uv = re.search(r'typedef struct EFF5UV\s*\{.*?\}\s*EFF5UV;',
                   source('include/ps2/veronica/prog/effsub5.h'), re.S)[0]
    uv_table = re.search(r'typedef struct EFF5UVTBL\s*\{.*?\}\s*EFF5UVTBL;',
                         source('include/ps2/veronica/prog/effsub5.h'), re.S)[0]
    # Original fields and static table data; native pointers only, no disk ABI overlay.
    parts.extend([uv, uv_table, '_Static_assert(sizeof(EFF5UV)==4, "Source spray UV extent");'])
    evidence = []
    diffs = []
    for filename, names in [('effsub0.c', ['setentry', 'effinit', 'effset', 'getuv', 'bhEff154', 'bhEff155', 'bhEff162', 'bhEff163', 'bhEff176', 'bhEff177', 'bhEff178', 'bhEff179', 'bhEff180', 'bhEff181', 'bhEff182', 'bhEff187', 'bhEff188']),
                            ('effsub1.c', ['bhEff008', 'bhEff026', 'bhEff010', 'bhEff103', 'bhEff119', 'bhEffBG', 'bhEff2D', 'bhEff100', 'bhEff101', 'bhEff102', 'bhEff105', 'bhEff106', 'bhDraw107', 'bhEff107']),
                            ('effsub5.c', ['bhEff201', 'bhEff218', 'bhEff222', 'bhEff223', 'bhEff231', 'bhEff232', 'bhEff233', 'bhEff234'])]:
        text = source('src/ps2/veronica/prog/' + filename)
        for name in names:
            body = function(text, name)
            request_sources = {'setentry': '7bc64feb5af8346790d0de887750a569c5734e70723db5c8809d2624e39ba570', 'bhEff181': '97bc1393ba3af41ee15e5c6da77ad9ae1a922ee97a1f82d48d11bef857747cd8', 'bhEff101': 'ccf2955fa80cde383278a71d3b43ba30dba6fa47fefdf51cad150bfd0c48947b', 'bhEff231': '9eaff8a2f1ff6d6cd8f9e55d4994d93f4400bc341fe03c05ac299f906474ff5a'}
            if name in request_sources and hashlib.sha256(body.encode()).hexdigest() != request_sources[name]:
                raise ValueError('Weather request original identity drift: ' + name)
            adapted = body.replace('(void*)bhEff106', 'bhEff106').replace('(void*)bhDraw107', 'bhDraw107')
            particle_replacements = []
            if name in ('bhEff222', 'bhEff223'):
                expected = {'bhEff222': '80c6fd072c262df82f41bd738084d721dc691fe30911cbda25f19be747f8207f', 'bhEff223': '52dc68c15487e7c8b94cb3307aa3c91f17375507c1a154ab9381fee8c734cf57'}
                if hashlib.sha256(body.encode()).hexdigest() != expected[name]:
                    raise ValueError('Particle complete source identity drift: ' + name)
                def particle_replace(before, after, count=1):
                    if adapted_holder[0].count(before) != count:
                        raise ValueError('Particle source seam drift: ' + name + ': ' + before)
                    adapted_holder[0] = adapted_holder[0].replace(before, after)
                    particle_replacements.append((before, after, count))
                adapted_holder = [adapted]
                guard = ' { recvx_weather_source_reject(); return; }'
                increment = '        op->ct0++;'
                particle_replace(increment, '        if (op->ct0 == INT32_MAX)' + guard + '\n' + increment)
                if name == 'bhEff222':
                    particle_replace('EF_WORK* pEffect;', 'RecvxRoomEquipmentEffectFields* pEffect;')
                    particle_replace('pEffect = &sys->ef;',
                        'pEffect = recvx_particle_fields();\n            if (!pEffect) return;')
                    fields = {'flg':'flags', 'id':'id', 'type':'type', 'flr_no':'floor',
                        'mdlver':'model_version', 'ax':'angle_x', 'ay':'angle_y'}
                    for axis, suffix in enumerate(('x','y','z')):
                        fields['p'+suffix]='position['+str(axis)+']'
                        fields['s'+suffix]='scale['+str(axis)+']'
                    for old,new in fields.items():
                        particle_replace('pEffect->'+old, '(*pEffect->'+new+')')
                    particle_replace('(*pEffect->type) = (op->type - 1) % 4;',
                        '(*pEffect->type) = (uint16_t)((op->type - 1) % 4);')
                    for axis in ('x','y'):
                        particle_replace('(*pEffect->angle_'+axis+') = op->a'+axis+';',
                            '(*pEffect->angle_'+axis+') = (int16_t)op->a'+axis+';')
                    line = '            (*pEffect->position[1]) = '
                    particle_replace(line, '            if (!recvx_weather_random_available())' + guard + '\n' + line)
                    particle_replace('bhSetEffectTb(pEffect, NULL, NULL, 0);',
                        'if (recvx_particle_allocate(pEffect)) return;')
                else:
                    particle_replace('op->ct1 = 7.5f / op->sz;',
                        'if (op->sz == 0.0f)' + guard + '\n        if (recvx_particle_assign_int(7.5f / op->sz, &op->ct1)) return;')
                    particle_replace('op->ct2 = 18.0f      * (-rand() / -2.1474836E9f);',
                        'if (!recvx_weather_random_available())' + guard + '\n        op->ct2 = (int)(18.0f * (-rand() / -2.1474836E9f));')
                    particle_replace('op->az = (op->ax  * (-rand() / -2.1474836E9f)) - (op->ax / 2);',
                        'if (recvx_particle_assign_int(((float)op->ax * (-rand() / -2.1474836E9f)) - (float)(op->ax / 2), &op->az)) return;')
                    particle_replace('op->ax = 65536.0f * (-rand() / -2.1474836E9f);',
                        'op->ax = (int)(65536.0f * (-rand() / -2.1474836E9f));')
                    line='        op->ct2 += op->ct3;'
                    particle_replace(line, '        if ((int64_t)op->ct2 + op->ct3 < INT32_MIN ||\n'
                        '            (int64_t)op->ct2 + op->ct3 > INT32_MAX)' + guard + '\n' + line)
                    for old,new in [('njPushMatrixEx()', 'recvx_particle_push()'),
                        ('njUnitMatrix(NULL)', 'recvx_particle_unit()'),
                        ('njRotateX(NULL, op->ax)', 'recvx_particle_rotate_x(op->ax)'),
                        ('njRotateZ(NULL, op->az)', 'recvx_particle_rotate_z(op->az)'),
                        ('njCalcPoint(NULL, (NJS_POINT3*)&op->xn, (NJS_POINT3*)&op->xn)', 'recvx_particle_point(op)'),
                        ('njPopMatrixEx()', 'recvx_particle_pop()')]:
                        particle_replace(old+';', new+';\n        if (recvx_weather_source_failed()) return;')
                    particle_replace('op->az *= 1.0f - (op->ay / 32760.0f);',
                        'if (recvx_particle_assign_int((float)op->az * (1.0f - ((float)op->ay / 32760.0f)), &op->az)) return;')
                    line='    pInfo = &Eff223UvInfo[op->type % 2][op->ct2 % 18];'
                    particle_replace(line, '    if (op->ct2 % 18 < 0)' + guard + '\n' + line)
                    expr='((0xFF - ((op->ct0 * 0xFF) / op->ct1)) << 24) | 0xFFFFFF'
                    line='    op->tv[0].col = op->tv[1].col = op->tv[2].col = op->tv[3].col = '+expr+';'
                    particle_replace(line, '    if (!recvx_particle_alpha_admit(op))' + guard + '\n' +
                        line.replace(expr, '((uint32_t)(0xFF - ((op->ct0 * 0xFF) / op->ct1)) << 24) | 0xFFFFFFu'))
                adapted = adapted_holder[0]
            flame_replacements = []
            if name == 'bhEff008':
                if hashlib.sha256(body.encode()).hexdigest() != '30c2fbd16e084fc03daf5e199d5b7834182e4e6ec0f6aeeb541a49d589f97747':
                    raise ValueError('Flame complete source identity drift')
                pointer = '    uvp = (UV_WORK*)op->exp0 + op->ct0;'
                admission = ('    if (!(recvx_weather_uv_admit(op, uvinfo_f0, sizeof(uvinfo_f0)/sizeof(uvinfo_f0[0])) ||\n'
                    '          recvx_weather_uv_admit(op, uvinfo_fst, sizeof(uvinfo_fst)/sizeof(uvinfo_fst[0])) ||\n'
                    '          recvx_weather_uv_admit(op, uvinfo_f1, sizeof(uvinfo_f1)/sizeof(uvinfo_f1[0])))) {\n'
                    '        recvx_weather_source_reject(); return;\n    }\n')
                increment = '    op->ct0++;'
                queue = '    sys->ef_trs[sys->ef_trsn++] = op;'
                flame_replacements = [
                    (pointer, admission + pointer, 2),
                    (increment, '    if (op->ct0 == INT32_MAX) { recvx_weather_source_reject(); return; }\n' + increment, 1),
                    (queue, '    if (!recvx_weather_trs_queue_admit(op)) { recvx_weather_source_reject(); return; }\n' + queue, 1)]
                for before, after, count in flame_replacements:
                    if adapted.count(before) != count:
                        raise ValueError('Flame reached seam drift: ' + before)
                    adapted = adapted.replace(before, after)
            steam_replacements = []
            if name in ('bhEff010', 'bhEff103', 'bhEff119'):
                expected = {'bhEff010': 'f90a4d0e4b702164fecf789dfa42287fb83e804471469d5a8982bc2d70725012',
                    'bhEff103': '4532c21f778dbdbc06c56540284485416f15df4d2c0c510ee9fad0b81a6ea529',
                    'bhEff119': 'dcec789efbf5627a48e21f656e9322ce0614322cbe60371abeda6087c1ae60bc'}
                if hashlib.sha256(body.encode()).hexdigest() != expected[name]:
                    raise ValueError('Steam complete source identity drift: ' + name)
                def steam_replace(before, after, count=1):
                    nonlocal_steam = steam_holder[0]
                    if nonlocal_steam.count(before) != count:
                        raise ValueError('Steam reached seam drift: ' + name + ': ' + before)
                    steam_holder[0] = nonlocal_steam.replace(before, after)
                    steam_replacements.append((before, after, count))
                steam_holder = [adapted]
                guard = ' { recvx_weather_source_reject(); return; }'
                if name == 'bhEff103':
                    steam_replace('{\n    op->flg', '{\n    RecvxRoomEquipmentEffectFields* request;\n    op->flg')
                    for child in (10,119):
                        old = '            sys->ef.id = '+str(child)+';'
                        steam_replace(old, '            request = recvx_steam_fields();\n'
                            '            if (!request) return;\n' + old, 1 if child==10 else 2)
                    fields = {'flg':'flags','id':'id','type':'type','ay':'angle_y'}
                    for axis,suffix in enumerate(('x','y','z')):
                        fields['p'+suffix]='position['+str(axis)+']'
                        fields['s'+suffix]='scale['+str(axis)+']'
                    for old,new in fields.items():
                        before='sys->ef.'+old
                        steam_replace(before,'(*request->'+new+')',steam_holder[0].count(before))
                    steam_replace('bhSetEffectTb(&sys->ef, NULL, NULL, 0);',
                        'if (recvx_steam_allocate(request)) return;',3)
                    for mask in (3,1):
                        steam_replace('op->ct0 = (op->ct0 + 1) & '+str(mask)+';',
                            'op->ct0 = (int)(((uint32_t)op->ct0 + 1u) & '+str(mask)+'u);')
                    steam_replace('(*request->angle_y) = op->ay + (int)(2048.0f * njSin(op->ct1));',
                        '(*request->angle_y) = (int16_t)recvx_steam_angle_y(op->ay, (int)(2048.0f * njSin(op->ct1)));')
                    steam_replace('op->ct1 += 2048;', 'op->ct1 = recvx_steam_i32_add(op->ct1, 2048);')
                    probability='        if ((-rand() / -2.1474836E9f) < 0.3f)'
                    steam_replace(probability, '        if (!recvx_weather_random_available())'+guard+'\n'+probability)
                else:
                    table='uvinfo_f0' if name=='bhEff010' else 'uvinfo_p0'
                    pointer='    uvp = (UV_WORK*)op->exp0 + op->ct0;'
                    steam_replace(pointer, '    if (!recvx_steam_uv_admit(op, '+table+', sizeof('+table+')/sizeof('+table+'[0])))'+guard+'\n'+pointer,
                        2 if name=='bhEff010' else 1)
                    # A pointer selected at initialization remains authoritative if AD changes type.
                    if name=='bhEff119':
                        random='        op->xn = (0.4f * (-rand() / -2.1474836E9f)) - 0.2f;'
                        steam_replace(random,'        if (!recvx_weather_random_available())'+guard+'\n'+random)
                        for corner in range(4):
                            expr='(op->ct2 << 24) | 0xFFFFFF'
                            before='        op->tv['+str(corner)+'].col = '+expr+';'
                            steam_replace(before,before.replace(expr,'((uint32_t)op->ct2 << 24) | 0xFFFFFFu'))
                        # AD can change type after initialization. Source alpha keeps low8
                        # even for negative ct2; signed32 decrement has explicit EE wrap.
                        steam_replace('op->ct2 -= 8;',
                            'op->ct2 = recvx_steam_i32_add(op->ct2, -8);')
                    steam_replace('    op->ct0++;','    if (op->ct0==INT32_MAX)'+guard+'\n    op->ct0++;')
                    queue='    sys->ef_trs[sys->ef_trsn++] = op;'
                    steam_replace(queue,'    if (!recvx_weather_trs_queue_admit(op))'+guard+'\n'+queue)
                    for corner in range(4):
                        steam_replace('op->tv['+str(corner)+'].col = -1;',
                            'op->tv['+str(corner)+'].col = UINT32_MAX;')
                adapted = steam_holder[0]
            thunder_replacements = []
            if name == 'bhEff105':
                thunder_replacements = [
                    ('CallBackGroundSe(1, 770);', 'if (recvx_weather_thunder_sound(1u, 770)) return;'),
                    ('CallBackGroundSe(1, 771);', 'if (recvx_weather_thunder_sound(1u, 771)) return;'),
                    ('rand()', 'recvx_weather_thunder_random()'),
                    ('op->ct1++;', 'op->ct1 = recvx_weather_thunder_add(op->ct1, 1);'),
                    ('op->ct2++;', 'op->ct2 = recvx_weather_thunder_add(op->ct2, 1);'),
                    ('op->ct0 -= 1536;', 'op->ct0 = recvx_weather_thunder_add(op->ct0, -1536);'),
                    ('-recvx_weather_thunder_random() / -2.1474836E9f', '(float)-recvx_weather_thunder_random() / -2.1474836E9f'),
                    ('sys->thunder = 0;', 'recvx_weather_thunder_write(0.0f);'),
                    ('sys->thunder = fabsf(255.0f * njSin(op->ct0));', 'recvx_weather_thunder_write(fabsf(255.0f * njSin(op->ct0)));')]
                for before, after in thunder_replacements:
                    count = adapted.count(before)
                    expected = 2 if before == 'CallBackGroundSe(1, 770);' else 3 if before in ('rand()', '-recvx_weather_thunder_random() / -2.1474836E9f') else 1
                    if count != expected: raise ValueError('Thunder source seam drift: '+before)
                    adapted = adapted.replace(before, after)
            # Retain each child's original static-table selection through exp0.
            # Validate the selected table/counter before its reached pointer use;
            # source mode0 still initializes and selects before this boundary.
            admission = None
            admission_anchor = None
            service_guards = []
            if name == 'bhEff154':
                admission_anchor = '            switch (op->ct0)'
                admission = ('            if (!recvx_weather_random_available()) {\n'
                    '                recvx_weather_source_reject(); return;\n            }\n\n')
            if name == 'bhEff179':
                admission_anchor = '            op->ct1 = (int) (op->sz);'
                admission = ('            if (!recvx_weather_cadence_admit(op->sz)) {\n'
                    '                recvx_weather_source_reject(); return;\n            }\n\n')
            if name in ('bhEff155', 'bhEff180', 'bhEff188'):
                tables = (('uvinfo_hibana_0', 'uvinfo_hibana_1', 'uvinfo_hibana_2')
                    if name == 'bhEff155' else ('uvinfo_hiba2_0', 'uvinfo_hiba2_1')
                    if name == 'bhEff180' else ('uvinfo_houden_0', 'uvinfo_houden_1'))
                checks = ['recvx_weather_uv_admit(op, ' + table +
                    ', sizeof(' + table + ')/sizeof(' + table + '[0]))' for table in tables]
                admission = ('    if (!(\n        ' + ' ||\n        '.join(checks) +
                    ')) { recvx_weather_source_reject(); return; }\n\n')
                admission_anchor = '    uvp = (UV_WORK*)op->exp0 + op->ct0;'
            if name == 'bhEff176':
                admission_anchor = '    effset(op, (UV_WORK*)op->exp0 + op->ct0, 0);'
                admission = ('    if (!recvx_weather_uv_admit(op, uvinfo_moon, '
                    'sizeof(uvinfo_moon)/sizeof(uvinfo_moon[0]))) {\n'
                    '        recvx_weather_source_reject(); return;\n    }\n\n')
                if hashlib.sha256(body.encode()).hexdigest() != 'e69ec8daafbb6ec8065dfa16a8c4de9e4795b5cb05cd2c513c782e7cd34bac72':
                    raise ValueError('Moon complete source identity drift')
            if admission:
                if adapted.count(admission_anchor) != 1:
                    raise ValueError('Animated reached admission drift: ' + name)
                adapted = adapted.replace(admission_anchor, admission + admission_anchor, 1)
            if name in ('bhEff154', 'bhEff179'):
                call = ('setentry(155, op->ct0, op);' if name == 'bhEff154' else
                    'setentry(0xB4, (unsigned short)op->type - 1, op);')
                guarded = call + '\n            if (recvx_weather_source_failed()) return;'
                count = adapted.count(call)
                if count != (1 if name == 'bhEff154' else 2):
                    raise ValueError('Animated allocation call drift: ' + name)
                adapted = adapted.replace(call, guarded)
                service_guards.append([call, guarded, count])
            if name == 'bhEff187':
                for kind in (0, 1):
                    call = f'setentry(188, {kind}, op);'
                    guarded = call + '\n            if (recvx_weather_source_failed()) return;'
                    if adapted.count(call) != 2:
                        raise ValueError('Discharge allocation drift')
                    adapted = adapted.replace(call, guarded)
                    service_guards.append([call, guarded, 2])
                    # The original float can round INT_MAX to 2^31. Keep the
                    # single draw and refuse index 10 before reading the table.
                    index = '(unsigned char)(10.0f * (-rand() / -2.1474836E9f))'
                    call = f'op->ct1 = dt_interval{kind}[{index}];'
                    guarded = ('if (!recvx_weather_random_available()) { recvx_weather_source_reject(); return; }\n'
                               f'                const unsigned interval = {index};\n'
                               '                if (interval >= 10u) { recvx_weather_source_reject(); return; }\n'
                               f'                op->ct1 = dt_interval{kind}[interval];')
                    if adapted.count(call) != 1:
                        raise ValueError('Discharge interval drift')
                    adapted = adapted.replace(call, guarded)
                    service_guards.append([call, guarded, 1])
            bg_replacements = []
            if name == 'bhEffBG':
                # Source mode0 prefix and fallthrough remain before reached
                # queue admission; a refusal must not roll back those writes.
                white = 'op->tv[3].col = op->tv[2].col = op->tv[1].col = op->tv[0].col = -1;'
                queue = '        sys->ef_opq[sys->ef_opqn++] = op;'
                bg_replacements = [
                    (white, white.replace('= -1;', '= UINT32_MAX;')),
                    (queue, '        if (!recvx_weather_bg_queue_admit(op)) {\n'
                        '            recvx_weather_source_reject(); return;\n        }\n' + queue)]
                for original, replacement in bg_replacements:
                    if adapted.count(original) != 1:
                        raise ValueError('BG source seam drift: ' + original)
                    adapted = adapted.replace(original, replacement, 1)
            if name == 'bhEff026':
                if hashlib.sha256(body.encode()).hexdigest() != '35ca578a01bdbb6038d6ad02b1af5e5a4e7cd92f30a557b4f181e9a7d7bd44f6':
                    raise ValueError('Gas complete source identity drift')
                # Original POINT pnt is uninitialized, but no consumer reads its
                # fields before the screen-only controller overwrites position.
                gas_replacements = [
                    ('POINT pnt;', '/* Original uninitialized POINT is not consumed by screen-only allocation. */'),
                    ('rand()', 'recvx_weather_rand()'),
                    ('        op->gidx = bhGetGidx(op);',
                     '        op->gidx = bhGetGidx(op);\n        if (recvx_weather_source_failed()) return;'),
                    # Preserve truncation, then pack peak alpha 128 without signed overflow.
                    ('argb = ((int)(128.0f * njSin(op->ct0)) << 24) | 0xC8B440;',
                     'argb = ((uint32_t)(int)(128.0f * njSin(op->ct0)) << 24) | 0xC8B440u;'),
                    ('        bhSetEffect(26, &pnt, NULL, 0);',
                     '        if (recvx_weather_gas_spawn() == -2) return;'),
                    ('    sys->ef_trs2d[sys->ef_trs2dn++] = op;',
                     '    if (!recvx_weather_2d_queue_admit(op)) { recvx_weather_source_reject(); return; }\n'
                     '    sys->ef_trs2d[sys->ef_trs2dn++] = op;')]
                for before, after in gas_replacements:
                    if before not in adapted: raise ValueError('Gas source drift: '+before)
                    adapted=adapted.replace(before,after)
            two_d_replacements = []
            if name == 'bhEff2D':
                # Retain source mode0 writes before a reached registry refusal;
                # do not initialize UV/mode or enqueue after that boundary.
                gidx = '        op->gidx = bhGetGidx(op);'
                queue = '        sys->ef_trs2d[sys->ef_trs2dn++] = op;'
                two_d_replacements = [
                    (gidx, gidx + '\n        if (recvx_weather_source_failed()) return;'),
                    (queue, '        if (!recvx_weather_2d_queue_admit(op)) {\n'
                        '            recvx_weather_source_reject(); return;\n        }\n' + queue)]
                for original, replacement in two_d_replacements:
                    if adapted.count(original) != 1:
                        raise ValueError('2D source seam drift: ' + original)
                    adapted = adapted.replace(original, replacement, 1)
            fire_replacements = []
            if name in ('bhEff201', 'bhEff218'):
                # Check only the reached service, arithmetic or table access.
                # Keep accepted flags/color/mode/RNG writes on later refusal.
                random_line = ('        op->ct0 = 16.0f * (-rand() / -2.1474836E9f);'
                    if name == 'bhEff201' else
                    '        op->ct0 = Eff218[lType].lTblMax * (-rand() / -2.1474836E9f);')
                random_guard = ('        if (!recvx_weather_random_available()) {\n'
                    '            recvx_weather_source_reject(); return;\n        }\n')
                # This is the original signed32->float expression and truncation.
                typed_random = random_line.replace('= ', '= (int)(').replace(';', ');')
                increment = '        op->ct0++;'
                increment_guard = ('        if (op->ct0 == INT32_MAX) {\n'
                    '            recvx_weather_source_reject(); return;\n        }\n')
                pointer = ('    pInfo = &Eff201UvInfo[op->ct0];' if name == 'bhEff201' else
                    '    pInfo = &Eff218[lType].pTblTop[op->ct0];')
                extent = ('sizeof(Eff201UvInfo)/sizeof(Eff201UvInfo[0])'
                    if name == 'bhEff201' else '(size_t)Eff218[lType].lTblMax')
                pointer_guard = ('    if (op->ct0 < 0 || (size_t)op->ct0 >= ' + extent + ') {\n'
                    '        recvx_weather_source_reject(); return;\n    }\n')
                white = 'op->tv[3].col = -1;'
                fire_replacements = [(random_line, random_guard + typed_random),
                    (increment, increment_guard + increment),
                    (pointer, pointer_guard + pointer),
                    (white, 'op->tv[3].col = UINT32_MAX;')]
                for original, replacement in fire_replacements:
                    if adapted.count(original) != 1:
                        raise ValueError('Fire source seam drift: ' + name + ': ' + original)
                    adapted = adapted.replace(original, replacement, 1)
            trs_replacements = []
            if name in ('bhEff155', 'bhEff176', 'bhEff180', 'bhEff182', 'bhEff188'):
                # Preserve every earlier helper/animation/retirement write.
                # Other producers already carry their source <512 branch.
                queue = '    sys->ef_trs[sys->ef_trsn++] = op;'
                indent = '        ' if name in ('bhEff155', 'bhEff180', 'bhEff188') else '    '
                queue = indent + queue.lstrip()
                guarded = (indent + 'if (!recvx_weather_trs_queue_admit(op)) {\n' +
                    indent + '    recvx_weather_source_reject(); return;\n' +
                    indent + '}\n' + queue)
                if adapted.count(queue) != 1:
                    raise ValueError('Source TRS queue seam drift: ' + name)
                adapted = adapted.replace(queue, guarded, 1)
                trs_replacements.append((queue, guarded))
            # UV tables are static in the source function. Rebind from the
            # source selector instead of retaining a projected host pointer.
            if name == 'bhEff182':
                adapted = adapted.replace('(UV_WORK*)op->exp0 + op->ct0', 'uvinfo_kemu[kcolor] + op->ct0')
            if name == 'bhEff231':
                adapted = adapted.replace('op->ct1 = op->sz;', 'op->ct1 = (int)op->sz;')
            if name == 'bhEff232':
                adapted = adapted.replace('op->tv[3].col = -1;', 'op->tv[3].col = UINT32_MAX;')
            if name == 'bhEff233':
                if hashlib.sha256(body.encode()).hexdigest() != 'c24c1cc6757478d68122b47063936e98b59798cfe8d8d66de844109cb3ee6249':
                    raise ValueError('Lightning controller source drift')
                # Guard only reached conversions and subscripts. In particular, the
                # original dormant path and full FIFO skip must remain successful.
                reject = ' { recvx_weather_source_reject(); return; }'
                left = '        op->tv[0].x = op->tv[2].x = fLeft[op->lkono  % 3];'
                step = '        op->ct0++;'
                limit = '        if (((int)op->sz * 4) <= op->ct0)'
                atlas = '    pInfo = &Eff233UvInfo[op->ct0 / (int)op->sz];'
                lightning_replacements = [
                    ('op->tv[3].col = -1;', 'op->tv[3].col = UINT32_MAX;'),
                    (left, '        if (op->lkono % 3 < 0)' + reject + '\n' + left),
                    (step, '        if (op->ct0 == INT32_MAX)' + reject + '\n' + step),
                    (limit, '        if (!isfinite(op->sz) || (double)op->sz > INT32_MAX / 4)' + reject + '\n' + limit),
                    (atlas, '    if (!isfinite(op->sz) || (double)op->sz > INT32_MAX ||\n'
                     '        (unsigned)(op->ct0 / (int)op->sz) >= 4u)' + reject + '\n' + atlas),
                ]
                for old, new in lightning_replacements:
                    if adapted.count(old) != 1:
                        raise ValueError('Lightning source seam drift: ' + old)
                    adapted = adapted.replace(old, new)
            if name == 'bhEff234':
                adapted = adapted.replace('EFF5UV* pInfo;', 'EFF5UV* pInfo = NULL;')
                adapted = adapted.replace('op->tv[3].col = -1;', 'op->tv[3].col = UINT32_MAX;')
            bubble_replacements = []
            if name in ('getuv', 'bhEff162', 'bhEff163'):
                expected = {
                    'getuv': 'c06c35c406c76e10533352cc26832118a46095a34efd67406d680dd239e70ff3',
                    'bhEff162': '23869d4335b2ca6db45d7efc0dc2320833d33d7a84a4f6127496e8cbf5cffb79',
                    'bhEff163': '9f2fba578d37aad06964d88193d4a4ae60afbfa60cf95f62eb6f5f23bc3d6ac4',
                }[name]
                if hashlib.sha256(body.encode()).hexdigest() != expected:
                    raise ValueError('Bubble complete source identity drift: ' + name)
                # Preserve initialization, movement, sentinel and accepted helper
                # writes. Validate only the reached service/arithmetic/read.
                if name == 'getuv':
                    loop = '    for (i = 0; i < 4; i++)'
                    call = '        njCalcVector(NULL, &vs, &vd);'
                    bubble_replacements = [
                        (loop, '    if (type >= 2u) {\n'
                            '        recvx_weather_source_reject(); return;\n    }\n\n' + loop, 1),
                        (call, call + '\n        if (recvx_weather_source_failed()) return;', 1),
                    ]
                elif name == 'bhEff162':
                    call = '        setentry(0xA3U, (unsigned short) op->type - 1, op);'
                    bubble_replacements = [
                        (call, call + '\n        if (recvx_weather_source_failed()) return;', 1),
                    ]
                else:
                    uv_admission = ('    if (!(\n'
                        '        recvx_weather_uv_admit(op, uvinfo_bub_0, sizeof(uvinfo_bub_0)/sizeof(uvinfo_bub_0[0])) ||\n'
                        '        recvx_weather_uv_admit(op, uvinfo_bub_1, sizeof(uvinfo_bub_1)/sizeof(uvinfo_bub_1[0]))\n'
                        '    )) { recvx_weather_source_reject(); return; }\n\n')
                    pointer = '    uvp = (UV_WORK*)op->exp0 + op->ct0;'
                    effset_call = '    effset(op, (UV_WORK*)op->exp0 + op->ct0, 0);'
                    negative_angle = '            njRotateXYZ(NULL, 0, op->ay, -op->ax);'
                    cadence = '        op->ct1 = op->sz;'
                    decrement = '        if (--op->ct1 > 0) '
                    repeat_frame = '            op->ct0 = uvp->v;'
                    queue = '    sys->ef_trs[sys->ef_trsn++] = op;'
                    bubble_replacements = [
                        (negative_angle, '            if (op->ax == INT32_MIN) {\n'
                            '                recvx_weather_source_reject(); return;\n            }\n' + negative_angle, 1),
                        (cadence, '        if (!isfinite(op->sz) || trunc((double)op->sz) < -2147483648.0 ||\n'
                            '            trunc((double)op->sz) > 2147483647.0) {\n'
                            '            recvx_weather_source_reject(); return;\n        }\n' +
                            cadence.replace('= op->sz;', '= (int)op->sz;'), 1),
                        (pointer, uv_admission + pointer, 1),
                        (decrement, '        if (op->ct1 == INT32_MIN) {\n'
                            '            recvx_weather_source_reject(); return;\n        }\n' + decrement, 1),
                        (repeat_frame, '            if (!isfinite(uvp->v) || trunc((double)uvp->v) < -2147483648.0 ||\n'
                            '                trunc((double)uvp->v) > 2147483647.0) {\n'
                            '                recvx_weather_source_reject(); return;\n            }\n' +
                            repeat_frame.replace('= uvp->v;', '= (int)uvp->v;'), 1),
                    ]
                    for indent in ('            ', '        ', '    '):
                        increment = indent + 'op->ct0++;'
                        bubble_replacements.append((increment,
                            indent + 'if (op->ct0 == INT32_MAX) {\n' + indent +
                            '    recvx_weather_source_reject(); return;\n' + indent + '}\n' + increment, 1))
                    bubble_replacements.extend([
                        (effset_call, uv_admission + effset_call, 1),
                        (queue, '    if (!recvx_weather_trs_queue_admit(op)) {\n'
                            '        recvx_weather_source_reject(); return;\n    }\n' + queue, 1),
                    ])
                    for indent, call, count in [
                        ('        ', 'effinit(op);', 1),
                        ('            ', 'njUnitMatrix(NULL);', 2),
                        ('            ', 'njRotateXYZ(NULL, 0, op->ay, -op->ax);', 1),
                        ('            ', 'getuv(0, op);', 1),
                        ('            ', 'njRotateXYZ(NULL, op->ax, op->ay, 0);', 1),
                        ('            ', 'njCalcVector(NULL, &vs, &vd);', 1),
                        ('    ', 'effset(op, (UV_WORK*)op->exp0 + op->ct0, 0);', 1),
                    ]:
                        bubble_replacements.append((indent + call,
                            indent + call + '\n' + indent + 'if (recvx_weather_source_failed()) return;', count))
                for original, replacement, count in bubble_replacements:
                    # Anchor complete source lines: differently indented ct0++
                    # sites must remain independent reached arithmetic seams.
                    pattern = r'(?m)^' + re.escape(original) + r'$'
                    if len(re.findall(pattern, adapted)) != count:
                        raise ValueError('Bubble source seam drift: ' + name + ': ' + original)
                    adapted = re.sub(pattern, lambda _: replacement, adapted)
            wind_fields = [('windrb', 'previous_angle'), ('windsb', 'previous_strength'),
                           ('windr', 'angle'), ('winds', 'strength')]
            for field, native in wind_fields:
                adapted = adapted.replace('sys->' + field, 'sys->wind->' + native)
            request_suffix_guards = []
            if name in ('bhEff181', 'bhEff231'):
                call = ('setentry(182, typ, op);' if name == 'bhEff181' else
                    'bhSetEffectTb(pEffect, NULL, NULL, 0);')
                pattern = r'(?m)^( +)' + re.escape(call) + r'$'
                if len(re.findall(pattern, adapted)) != 2:
                    raise ValueError('Weather request suffix drift: ' + name)
                def suffix_guard(match):
                    before = match[0]
                    after = before + '\n' + match[1] + 'if (recvx_weather_source_failed()) return;'
                    request_suffix_guards.append((before, after, 1))
                    return after
                adapted = re.sub(pattern, suffix_guard, adapted)
                grouped = {}
                for before, after, count in request_suffix_guards:
                    grouped[(before, after)] = grouped.get((before, after), 0) + count
                request_suffix_guards = [(before, after, count)
                    for (before, after), count in grouped.items()]
            request_width_replacements = []
            if name in ('setentry', 'bhEff231'):
                for axis in ('x', 'y'):
                    left = 'sys->ef.a' + axis if name == 'setentry' else 'pEffect->a' + axis
                    before = left + ' = op->a' + axis + ';'
                    after = left + ' = recvx_weather_request_angle(op->a' + axis + ');'
                    if adapted.count(before) != 1:
                        raise ValueError('Weather signed16 request seam drift: ' + name)
                    adapted = adapted.replace(before, after, 1)
                    request_width_replacements.append((before, after, 1))
                if name == 'bhEff231':
                    before = 'pEffect->type = (op->type - 1) % 4;'
                    after = 'pEffect->type = (unsigned short)((op->type - 1) % 4);'
                    if adapted.count(before) != 1:
                        raise ValueError('Weather unsigned16 request seam drift')
                    adapted = adapted.replace(before, after, 1)
                    request_width_replacements.append((before, after, 1))
            plane_replacements = []
            if name in ('bhEff177', 'bhEff178'):
                def plane_replace(before, after, count=1):
                    nonlocal adapted
                    if adapted.count(before) != count:
                        raise ValueError('Plane source seam drift: '+name+': '+before)
                    adapted = adapted.replace(before, after)
                    plane_replacements.append((before, after, count))
                if name == 'bhEff177':
                    plane_replace('    int lNumber;', '    int lNumber;\n    RecvxEffectInstance *child;')
                    plane_replace('lNumber = setentry(0xB2, (unsigned short)op->type - 1, op);',
                        'lNumber = setentry(0xB2, (unsigned short)op->type - 1, op);\n        if (recvx_weather_source_failed()) return;')
                    plane_replace('            eff[lNumber].lkono = op->lkono;',
                        '            child = recvx_plane_child(lNumber);\n            if (!child) return;\n            child->link_node = (uint32_t)op->lkono;')
                else:
                    plane_replace('    op->ct1++;',
                        '    if (op->ct1 == INT32_MAX) { recvx_weather_source_reject(); return; }\n    op->ct1++;')
                    plane_replace('\n        uvp = (UV_WORK*)op->exp0 + op->ct0;',
                        '\n        if (!recvx_weather_uv_admit(op, uvinfo_hiko, 7u)) { recvx_weather_source_reject(); return; }\n        uvp = (UV_WORK*)op->exp0 + op->ct0;', 1)
                    plane_replace('        sys->ef_trs[sys->ef_trsn++] = op;',
                        '        if (!recvx_weather_trs_queue_admit(op)) { recvx_weather_source_reject(); return; }\n        sys->ef_trs[sys->ef_trsn++] = op;')
            adapted, request_owner = adapt_effect_request(adapted, name)
            parts.append(adapted)
            if adapted != body:
                diffs.extend(difflib.unified_diff(body.splitlines(True), adapted.splitlines(True),
                    fromfile='upstream/'+filename+':'+name, tofile='native/'+filename+':'+name))
            row = {'function': name, 'sha256': hashlib.sha256(body.encode()).hexdigest(),
                   'portability_patch': adapted != body,
                   'generated_sha256': hashlib.sha256(adapted.encode()).hexdigest()}
            if name in ('bhEff177', 'bhEff178'):
                inverse = adapted
                for before, after, count in reversed(plane_replacements):
                    if inverse.count(after) != count: raise ValueError('Plane inverse seam drift: '+name)
                    inverse = inverse.replace(after, before)
                if inverse != body: raise ValueError('Plane full source inverse drift: '+name)
                row.update(complete=True, source_file=filename, source_sha256=row['sha256'],
                    generated_symbol='recvx_weather_eff'+name[5:], inverse_matches_source=True,
                    replacements=plane_replacements,
                    caller='RM1001 effect8/9/10 -> Event EffTypeSet -> ascending NONE177 -> setentry178',
                    owner='same shared512 pool/request; source type/mode1/lkono; static hiko UV; existing TRS FIFO',
                    boundary='full-pool -1 retains source clears; required retains prefix; source retirement/UV sentinel retained; runtime open')
            if name == 'bhEff233':
                inverse = adapted
                for old, new in reversed(lightning_replacements):
                    if inverse.count(new) != 1:
                        raise ValueError('Lightning inverse seam drift')
                    inverse = inverse.replace(new, old)
                if inverse != body:
                    raise ValueError('Lightning complete source inverse drift')
                row.update(complete=True, source_file=filename, source_sha256=row['sha256'],
                    generated_symbol='recvx_weather_eff233', inverse_matches_source=True,
                    replacements=lightning_replacements,
                    caller='bhControlEffect / bhJumpEffect0[83], RM_1100 event 2 EffTypeSet records 7+8, 9+10, 6',
                    owner='shared512 NONE instance; ef_trs FIFO, bhDrawTrsEffect3D, room texture 416',
                    boundary='Source restart, az=ax, four UV rows, retirement and full queue drop retained; GPU parity open')
            if request_owner or request_suffix_guards:
                inverse = adapted
                if request_owner:
                    for span in reversed(request_owner['spans']):
                        c, d = span['generated_start'], span['generated_end']
                        if inverse[c:d] != span['generated']:
                            raise ValueError('Weather request metadata inverse drift: ' + name)
                        inverse = inverse[:c] + span['source'] + inverse[d:]
                    row['shared_request_owner'] = request_owner
                for before, after, count in reversed(request_width_replacements):
                    if inverse.count(after) != count:
                        raise ValueError('Weather width inverse drift: ' + name)
                    inverse = inverse.replace(after, before, count)
                for before, after, count in reversed(request_suffix_guards):
                    if inverse.count(after) != count:
                        raise ValueError('Weather suffix inverse drift: ' + name)
                    inverse = inverse.replace(after, before, count)
                if name == 'bhEff231':
                    inverse = inverse.replace('op->ct1 = (int)op->sz;', 'op->ct1 = op->sz;', 1)
                if inverse != body:
                    raise ValueError('Weather complete request inverse drift: ' + name)
                row.update(source_file=filename, source_sha256=row['sha256'],
                    inverse_matches_source=True, request_suffix_guards=request_suffix_guards,
                    request_width_replacements=request_width_replacements,
                    owner='actual actor SYS.ef and live shared512 effect slot; request borrow is call-local',
                    boundary='source branches/order/partial request fields retained; required stops suffix, exhausted -1 keeps suffix; dynamic acceptance open')
            if name == 'bhEff008':
                inverse = adapted
                for before, after, count in reversed(flame_replacements):
                    if inverse.count(after) != count:
                        raise ValueError('Flame inverse seam drift')
                    inverse = inverse.replace(after, before)
                if inverse != body: raise ValueError('Flame full source inverse drift')
                row.update(complete=True, source_file=filename, source_sha256=row['sha256'],
                    generated_symbol='recvx_weather_eff008', inverse_matches_source=True,
                    replacements=flame_replacements,
                    classification='complete-source-production-wired-history-dedup-pending',
                    caller='RM2000 record0 type0 and RM2010 records0..5 type1; bhControlEffect ascending shared512',
                    owner='same NONE slot flags/type/mode/ct0/static exp0 token/quad; actual ef_trs slot and generation',
                    boundary='all authored UV tables and type2 sentinel-to-f1/type0 retained; reached UV/inc/queue guards preserve prefixes; source draw uses real SYSTEM texture8; runtime/natural route open')
            if name in ('bhEff010', 'bhEff103', 'bhEff119'):
                inverse = adapted
                for before, after, count in reversed(steam_replacements):
                    if inverse.count(after) != count:
                        raise ValueError('Steam inverse seam drift: ' + name)
                    inverse = inverse.replace(after, before)
                if inverse != body: raise ValueError('Steam full source inverse drift: ' + name)
                row.update(complete=True, source_file=filename, source_sha256=row['sha256'],
                    generated_symbol='recvx_weather_eff'+name[5:], inverse_matches_source=True,
                    replacements=steam_replacements,
                    classification='complete-source-production-wired-history-dedup-pending',
                    caller='RM6000 table records5/type0,6/type2,7/type1 -> original103 ->010/type1,119/type1,119/type0',
                    owner='same NONE shared512 slot; gpy/yn/counters/spd/quad/static exp0 token and live persistent SYS.ef borrowed at reached writes',
                    boundary='original RNG/order/partial/full-pool drop and queue; actual SYSTEM19/room39, exact11/3 material through immutable frame/OT; runtime/natural acceptance open',
                    source_matching='100% source annotation; not full native/PS2 parity')
            if name in ('bhEff222', 'bhEff223'):
                inverse = adapted
                for before, after, count in reversed(particle_replacements):
                    if inverse.count(after) != count:
                        raise ValueError('Particle inverse seam drift: ' + name)
                    inverse = inverse.replace(after, before)
                if inverse != body: raise ValueError('Particle full source inverse drift: ' + name)
                row.update(complete=True, source_file=filename, source_sha256=row['sha256'],
                    generated_symbol='recvx_weather_eff'+name[5:], inverse_matches_source=True,
                    replacements=particle_replacements,
                    classification='complete-source-production-wired-history-dedup-pending',
                    caller='bhControlEffect ascending NONE shared512 walk; RM5010 record11/type1/lkono130 and record12/type4/lkono100 -> child223',
                    owner='same live effect slot ct0..3/spd/ax-ay-az/velocity/quad; reached222 writes borrow actual persistent SYS.ef; no scratch copy',
                    boundary='source RNG/order/partial prefixes/full-pool drop; original Rx*Rz matrix; actual retained ef_trs slot -> original transparent draw; runtime/natural route/PS2 parity open',
                    source_matching=('100% source annotation' if name=='bhEff222' else '99.43% source annotation; matches NGC; not PS2 exact parity'))
            if name == 'bhEff105':
                inverse = adapted
                for before, after in reversed(thunder_replacements): inverse = inverse.replace(after, before)
                if inverse != body: raise ValueError('Thunder inverse drift')
                row.update(complete=True, source_file=filename, source_sha256=row['sha256'],
                    generated_symbol='recvx_weather_eff105', inverse_matches_source=True,
                    replacements=thunder_replacements,
                    classification='complete-source-production-wired-history-dedup-pending',
                    caller='Monitor shared ascending NONE slot walk',
                    owner='same effect slot mode0/1/2 ct0/1/2; live SYS thunder and RNG; original background-SE service',
                    remaining='historical dedup; cross-family scheduling/runtime/visual/audio parity')
            if name in ('bhEff154', 'bhEff155', 'bhEff176', 'bhEff179', 'bhEff180', 'bhEff187', 'bhEff188'):
                inverse = adapted
                for original, replacement in reversed(trs_replacements):
                    if inverse.count(replacement) != 1:
                        raise ValueError('Source TRS queue inverse drift: ' + name)
                    inverse = inverse.replace(replacement, original, 1)
                inverse = inverse.replace(admission, '', 1) if admission else inverse
                for call, guarded, count in reversed(service_guards):
                    if inverse.count(guarded) != count:
                        raise ValueError('Animated service guard inverse drift: ' + name)
                    inverse = inverse.replace(guarded, call)
                if inverse != body:
                    raise ValueError('Animated full source inverse drift: ' + name)
                row.update(complete=True, source_file=filename,
                    source_sha256=row['sha256'], generated_symbol='recvx_weather_eff'+name[5:],
                    inverse_matches_source=True, inserted_admission=admission, service_guards=service_guards,
                    trs_queue_replacements=trs_replacements,
                    owner='live shared512 RecvxEffectInstance; call-local O_WRK projection; static exp0 token borrowed by155/176/180/188 only; actual ef_trs tokens retained as slot indices',
                    boundary='source RNG/order/full-pool partial writes retained; original static UV selection and sentinel retained; runtime/device parity open')
            if name in ('getuv', 'bhEff162', 'bhEff163'):
                inverse = adapted
                for original, replacement, count in reversed(bubble_replacements):
                    pattern = r'(?m)^' + re.escape(replacement) + r'$'
                    if len(re.findall(pattern, inverse)) != count:
                        raise ValueError('Bubble inverse seam drift: ' + name)
                    inverse = re.sub(pattern, lambda _: original, inverse)
                if inverse != body:
                    raise ValueError('Bubble complete source inverse drift: ' + name)
                row.update(complete=True, source_file=filename,
                    source_sha256=row['sha256'],
                    generated_symbol=('recvx_weather_getuv' if name == 'getuv' else 'recvx_weather_eff'+name[5:]),
                    inverse_matches_source=True, replacements=bubble_replacements,
                    caller=('bhEff163 type1 mode0 -> getuv(0)' if name == 'getuv' else
                        'bhControlEffect ascending shared512 NONE slots -> bhJumpEffect0[162/163-150]; 162 setentry163'),
                    owner='live shared512 RecvxEffectInstance; call-local O_WRK; source xn/yn/zn retained; id163 static exp0 token; actual ef_trs token retained as slot index',
                    boundary='reached matrix/UV/conversion/counter/queue refusals retain source prefixes; setentry full-pool retains parent clears; sentinel -1/-2/-3/-4 and source order unchanged; linked/matrix/device/natural-route parity open')
            if name == 'bhEff176':
                row.update(caller='bhControlEffect ascending shared512 -> bhJumpEffect0[176-150]; RM_9090 record6 static source caller',
                    boundary='NONE unlinked authoritative work only; original mode0/effinit/exp0/mode1/effset prefix retained; exact reached UV and queue admission; ef_trs token becomes stable live slot with generation; device/runtime parity open')
            if name == 'bhEff182':
                inverse = adapted
                for original, replacement in reversed(trs_replacements):
                    if inverse.count(replacement) != 1:
                        raise ValueError('Smoke TRS queue inverse drift')
                    inverse = inverse.replace(replacement, original, 1)
                inverse = inverse.replace('uvinfo_kemu[kcolor] + op->ct0', '(UV_WORK*)op->exp0 + op->ct0', 1)
                if inverse != body:
                    raise ValueError('Smoke original source inverse drift')
                row.update(source_file=filename, source_sha256=row['sha256'],
                    inverse_matches_source=True, trs_queue_replacements=trs_replacements,
                    boundary='Existing UV rebind unchanged; reached unbounded queue admission preserves source prefix; actual ef_trs token retained by slot')
            if name in ('bhEff201', 'bhEff218'):
                inverse = adapted
                for original, replacement in reversed(fire_replacements):
                    if inverse.count(replacement) != 1:
                        raise ValueError('Fire inverse seam drift: ' + name)
                    inverse = inverse.replace(replacement, original, 1)
                if inverse != body:
                    raise ValueError('Fire complete source inverse drift: ' + name)
                row.update(complete=True, source_file=filename, source_sha256=row['sha256'],
                    generated_symbol='recvx_weather_eff'+name[5:], inverse_matches_source=True,
                    replacements=fire_replacements,
                    owner='shared512 slot; source ct0/mode/type/corners/UV; animation_index/color derived only',
                    boundary='Reached RNG/inc/index admission preserves prefix; random table-bound result refused without clamp/retry; runtime parity open')
            if name == 'bhEff2D':
                inverse = adapted
                for original, replacement in reversed(two_d_replacements):
                    if inverse.count(replacement) != 1:
                        raise ValueError('2D inverse seam drift: ' + original)
                    inverse = inverse.replace(replacement, original, 1)
                if inverse != body:
                    raise ValueError('2D complete source inverse drift')
                row.update(complete=True, source_file=filename, source_sha256=row['sha256'],
                    generated_symbol='recvx_weather_eff2d', inverse_matches_source=True,
                    replacements=two_d_replacements,
                    owner='live shared512 RecvxEffectInstance; source mode0/mode1/ani_ct/gidx/quad; call-local O_WRK projection and queue',
                    boundary='Checked bhGetGidx service consumes actual registered globalIndex; missing txp owner remains required; reached service/queue refusal retains source prefix; runtime/device parity open')
            if name == 'bhEffBG':
                inverse = adapted
                for original, replacement in reversed(bg_replacements):
                    if inverse.count(replacement) != 1:
                        raise ValueError('BG inverse seam drift: ' + original)
                    inverse = inverse.replace(replacement, original, 1)
                if inverse != body:
                    raise ValueError('BG complete source inverse drift')
                row.update(complete=True, source_file=filename, source_sha256=row['sha256'],
                    generated_symbol='recvx_weather_effbg', inverse_matches_source=True,
                    replacements=bg_replacements,
                    caller='bhControlEffect ascending shared512 slots; bhJumpEffect indices93..99',
                    owner='NONE authoritative shared512 slot; call-local O_WRK and actual ef_opq token become retained slot index with room generation',
                    boundary='Original mode0 initialization/fallthrough and mode1 UV retention; reached queue refusal retains prefix; missing linked prepass rejected before body; generic draw/device/runtime parity open')
            if name == 'bhEff026':
                inverse = adapted
                for before, after in reversed(gas_replacements):
                    inverse = inverse.replace(after, before)
                if inverse != body: raise ValueError('Gas complete source inverse drift')
                row.update(complete=True, source_file=filename, source_sha256=row['sha256'],
                    generated_symbol='recvx_weather_eff026', inverse_matches_source=True,
                    replacements=gas_replacements,
                    caller='bhCheckEvtTimer ev69 timeout -> shared512 ID26; original recursive ID26 at ct1==16',
                    owner='same NONE shared512 slot and RNG; original 2D queue/texture2 gidx services',
                    boundary='source initialization/order/retirement/full-pool drop preserved; GPU/natural route unverified')
            evidence.append(row)
    # Ordinary source2D draw uses a host-width pointer container. Keep each
    # complete body and an exact reversible patch, including reached services.
    from make_title_state import extract
    draw_adoptions = [
        ('effect.c', 'bhDrawTrsEffect2D', 'recvx_weather_draw_trs2d', True),
        ('ps2_NaDraw.c', 'njDrawTexture', 'recvx_weather_draw_texture2d', False),
        ('ps2_NaDraw.c', 'njDrawTextureSub', 'recvx_weather_draw_texture2d_sub', True),
    ]
    for filename, name, symbol, meaningful in draw_adoptions:
        original = extract(source('src/ps2/veronica/prog/' + filename), name)
        expected = {
            'bhDrawTrsEffect2D': '4cf30f834b1869a7b8e135b4a20109de041fa39258a0999b9172f338df6f25ad',
            'njDrawTexture': '2c102102a48993e75c2931f0e41728ef94e59f001d63590db6c4d982aa61f205',
            'njDrawTextureSub': 'd453986ce07743b612ef95abdff6668422c824105c93240f588b170c81e70a4d',
        }[name]
        if hashlib.sha256(original.encode()).hexdigest() != expected:
            raise ValueError('Source2D body identity drift: ' + name)
        replacements = []
        if name == 'bhDrawTrsEffect2D':
            replacements = [
                ('void bhDrawTrsEffect2D(unsigned int* owp, int ct)',
                 'void bhDrawTrsEffect2D(O_WRK* const* owp, int ct)'),
                ('        op = (O_WRK*)*owp++;',
                 '        op = (O_WRK*)*owp++;\n'
                 '        if (!recvx_weather_2d_mirror_admit(op)) {\n'
                 '            recvx_weather_source_reject(); return;\n        }'),
            ]
            # Every checked service can refuse; stop before the next source
            # operation while retaining earlier writes and accepted prefix.
            for call in ['njTextureFilterMode(0);', 'njTextureFilterMode(1);',
                         'njColorBlendingMode(0, op->bl_src);',
                         'njColorBlendingMode(1, op->bl_dst);',
                         'njDrawTexture(op->tvp, op->pn, op->gidx, 1);',
                         'njColorBlendingMode(0, 8);', 'njColorBlendingMode(1, 6);']:
                replacements.append((call, call + '\n            if (recvx_weather_source_failed()) return;'))
        elif name == 'njDrawTexture':
            replacements = [
                ('void    njDrawTexture( NJS_TEXTURE_VTX *polygon, Int count, Int tex, Int flag )',
                 'void njDrawTexture(NJS_TEXTURE_VTX *polygon, int count, uint32_t tex, int flag)'),
                ('Ps2GlobalIndexTexLoad(tex);',
                 'Ps2GlobalIndexTexLoad(tex);\n\tif (recvx_weather_source_failed()) return;'),
            ]
        else:
            replacements = [
                ('    bp = buff;',
                 '    if (!recvx_weather_2d_polygon_admit(polygon, count, flag)) {\n'
                 '        recvx_weather_source_reject(); return;\n    }\n\n    bp = buff;'),
                ('i < count', 'i < (unsigned int)count'),
            ]
            # Portable bit-word stores preserve all four source color formulas.
            for channel in range(4):
                prefix = '*(unsigned int*)&bp[1][' + str(channel) + '] = '
                line = next(line for line in original.splitlines() if prefix in line)
                expression = line.split(prefix, 1)[1].split(';', 1)[0]
                replacements.append((prefix + expression + ';',
                    'recvx_weather_packet_word(&bp[1][' + str(channel) + '], ' + expression + ');'))
            replacements += [
                ('Ps2AddPrim2D(0x2E000000000000, buff, count);',
                 'Ps2AddPrim2D(UINT64_C(0x2E000000000000), buff, count);'),
                ('Ps2AddPrim2D(0xE000000000000, buff, count);',
                 'Ps2AddPrim2D(UINT64_C(0xE000000000000), buff, count);'),
            ]
        adapted = original
        for before, after in replacements:
            if adapted.count(before) != 1:
                raise ValueError('Source2D adaptation seam drift: ' + name + ': ' + before)
            adapted = adapted.replace(before, after, 1)
        inverse = adapted
        for before, after in reversed(replacements):
            if inverse.count(after) != 1:
                raise ValueError('Source2D inverse seam drift: ' + name)
            inverse = inverse.replace(after, before, 1)
        if inverse != original:
            raise ValueError('Source2D full inverse drift: ' + name)
        parts.append(adapted)
        diffs.extend(difflib.unified_diff(original.splitlines(True), adapted.splitlines(True),
            fromfile='upstream/' + filename + ':' + name, tofile='native/' + filename + ':' + name))
        evidence.append(dict(function=name, sha256=expected, source_sha256=expected,
            generated_sha256=hashlib.sha256(adapted.encode()).hexdigest(),
            source_file=filename, generated_symbol=symbol, complete=True,
            meaningful_migration=meaningful, portability_patch=True,
            inverse_matches_source=True, replacements=replacements,
            caller='Monitor retained ef_trs2d slots -> bhDrawTrsEffect2D -> njDrawTexture -> njDrawTextureSub',
            owner='NONE/id20 authoritative shared512 slot; one call-local inline O_WRK; only source-mutated Z writes back',
            boundary='stored gidx/list/generation before Z writes; checked packet consumer; mirror/external-tvp/other owners required; GS OT/device/runtime parity open'))
    parts.append("""int recvx_weather_smoke_frame_valid(unsigned type,int frame) {
    static const unsigned counts[10]={21,23,25,25,17,21,18,17,18,21};
    return type/10u<10u && frame>=0 && (unsigned)frame<counts[type%10u];
}""")
    # Wesker eye emitter/children: same SYS.ef and shared512/TRS owner.
    text = source('src/ps2/veronica/prog/effsub6.c')
    parts.append(re.search(r'static NJS_POINT3 eye_ofs\[2\] =.*?\n};', text, re.S)[0])
    for name in ('bhEff145', 'bhEff146_Init', 'bhEff_Sub146'):
        body = function(text, name)
        adapted = body
        replacements = []
        def eye_replace(before, after, count=1):
            nonlocal_body = holder[0]
            if nonlocal_body.count(before) != count:
                raise ValueError('Eye source seam drift: ' + name + ': ' + before)
            holder[0] = nonlocal_body.replace(before, after)
            replacements.append((before, after, count))
        holder = [adapted]
        if name == 'bhEff146_Init':
            eye_replace('    int eno;', '    int eno;\n    RecvxEffectInstance *child;\n    EF_WORK *recvx_request = recvx_weather_effect_request();\n    if (!recvx_request) return;')
            eye_replace('    if (op->lkwkp != NULL)\n    {\n        njSetMatrix(op->mtx, &((BH_PWORK*)op->lkwkp)->mlwP->owP[op->lkono].mtx);\n    }', '    if (recvx_eye_parent_matrix(op)) return;')
            eye_replace('njCalcPoint(op->mtx, &eye_ofs[i], (NJS_POINT3*)&sys->ef.px);',
                'recvx_eye_point(op->mtx[0], &eye_ofs[i], &sys->ef.px);\n        if (recvx_weather_source_failed()) return;')
            eye_replace('eno = bhSetEffectTb(&sys->ef, NULL, NULL, 0);',
                'eno = bhSetEffectTb(&sys->ef, NULL, NULL, 0);\n        if (recvx_weather_source_failed()) return;')
            eye_replace('if ((eno != -1) || (eno < 512))',
                'if ((child = recvx_eye_child(eno)) != NULL)')
            for old, new in [('ax','angle[0]'),('ay','angle[1]'),('az','angle[2]'),('ct3','counters[3]'),('mode1','mode1'),('tv->col','quad_color[0]')]:
                eye_replace('eff[eno].'+old, 'child->'+new)
            eye_replace('eff[eno].exp0 = (unsigned char*)op;',
                '/* Original exp0 parent is never read by Sub146; no stack pointer escapes. */')
            eye_replace('            child->quad_color[0] = op->tv->col;\n        }',
                '            child->quad_color[0] = op->tv->col;\n        }\n        if (recvx_weather_source_failed()) return;')
            holder[0] = holder[0].replace('sys->ef', '(*recvx_request)')
            replacements.append(('sys->ef', '(*recvx_request)', body.count('sys->ef')))
        elif name == 'bhEff_Sub146':
            eye_replace('        op->ct3--;',
                '        if (op->ct3 == INT32_MIN) { recvx_weather_source_reject(); return; }\n        op->ct3--;')
            eye_replace('            sys->ef_trs[sys->ef_trsn] = op;',
                '            if (!recvx_weather_trs_queue_admit(op)) { recvx_weather_source_reject(); return; }\n            sys->ef_trs[sys->ef_trsn] = op;',2)
        adapted = holder[0]
        # Character spans provide an exact inverse, including same-field mappings.
        spans = [dict(source=body[a:b], generated=adapted[c:d], generated_start=c,
                      generated_end=d) for tag,a,b,c,d in
                 difflib.SequenceMatcher(None,body,adapted,autojunk=False).get_opcodes() if tag!='equal']
        inverse = adapted
        for span in reversed(spans):
            c,d=span['generated_start'],span['generated_end']
            assert inverse[c:d]==span['generated']
            inverse=inverse[:c]+span['source']+inverse[d:]
        assert inverse==body
        parts.append(adapted)
        diffs.extend(difflib.unified_diff(body.splitlines(True),adapted.splitlines(True),
            fromfile='effsub6.c:'+name,tofile='weather_source.c:'+name))
        evidence.append(dict(function=name,source_file='effsub6.c',complete=True,
            source_sha256=hashlib.sha256(body.encode()).hexdigest(),
            generated_sha256=hashlib.sha256(adapted.encode()).hexdigest(),
            inverse_matches_source=True,spans=spans,replacements=replacements,
            owner='live shared512 NONE slot; actual SYS.ef request; original head matrix and retained TRS queue',
            boundary='original invalid OR allocation condition repaired to checked -1 drop; exp0 unused by child not retained; runtime visual parity open'))
    mirror_original = function(source('src/ps2/veronica/prog/effsub1.c'), 'bhEff112')
    mirror_body = mirror_original
    mirror_replacements = [('void bhEff112(O_WRK* op)',
        'static void source_bhEff112(RecvxEffectInstance *op, unsigned mirror_stage, RecvxMirrorPlane *plane, uint32_t *state)'),
        ('NJS_VECTOR vec', 'RecvxMirrorVector vec'), ('op->flg', 'op->flags'),
        ('op->mdflg', 'op->model_flags'), ('sys->stg_no', '(mirror_stage)'),
        ('sys->mr_pl.px', 'plane->position[0]'), ('sys->mr_pl.py', 'plane->position[1]'),
        ('sys->mr_pl.pz', 'plane->position[2]'), ('op->px', 'op->position[0]'),
        ('op->py', 'op->position[1]'), ('op->pz', 'op->position[2]'),
        ('njSetMatrix(NULL, cmat);', 'mirror_cmat();'),
        ('njRotateXYZ(NULL, op->ax, op->ay, op->az);', 'mirror_rotate(op->angle);'),
        ('njCalcVector(NULL, &vec, (NJS_VECTOR*)&sys->mr_pl.vx);', 'mirror_vector(&vec, plane->normal);'),
        ('sys->st_flg', '(*state)')]
    mirror_checked=[]
    for before,after in mirror_replacements:
        count=mirror_body.count(before)
        if not count:raise ValueError('Mirror112 source drift: '+before)
        mirror_body=mirror_body.replace(before,after);mirror_checked.append((before,after,count))
    mirror_inverse=mirror_body
    for before,after,count in reversed(mirror_checked):
        if mirror_inverse.count(after)!=count:raise ValueError('Mirror112 inverse drift: '+after)
        mirror_inverse=mirror_inverse.replace(after,before)
    if mirror_inverse!=mirror_original:raise ValueError('Mirror112 inverse source drift')
    out = WORKSPACE / 'source/build/generated'
    out.mkdir(parents=True, exist_ok=True)
    notice = '/* Generated from recvx-decomp at ' + PIN + '.\n' + (UP / 'LICENSE').read_text(encoding='utf-8').replace('*/', '* /') + '\n*/\n'
    (out / 'effect_mirror.inc').write_text(notice+'\n'+mirror_body+'\n',encoding='utf-8',newline='\n')
    (out / 'effect_mirror.patch').write_text(''.join(difflib.unified_diff(
        mirror_original.splitlines(True),mirror_body.splitlines(True),
        fromfile='effsub1.c:bhEff112',tofile='effect_mirror.inc:source_bhEff112')),encoding='utf-8',newline='\n')
    (WORKSPACE/'source/build/reports/data/effect_mirror.json').write_text(json.dumps(dict(
        function='bhEff112',complete=True,upstream=PIN,
        source_sha256=hashlib.sha256(mirror_original.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(mirror_body.encode()).hexdigest(),
        replacements=mirror_checked,inverse_matches_source=True,
        owner='live SYS six-float plane and st100; same512 NONE effect work; cmat diag(1,-1,-1)',
        boundary='portable scalar services; mirror consumer and runtime parity separate'),indent=2)+'\n',encoding='utf-8',newline='\n')
    from make_snow_source import append_snow
    append_snow(parts, evidence, diffs)
    (out / 'weather_source.c').write_text(notice + '\n\n'.join(parts) + '\n', encoding='utf-8', newline='\n')
    (out / 'weather_portability.patch').write_text('\n'.join(diffs), encoding='utf-8', newline='\n')
    (WORKSPACE / 'source/build/reports/data/weather_source.json').write_text(json.dumps({
        'upstream': PIN, 'functions': evidence,
        'patches': ['Bubble getuv/162/163 retain full source tables, spawn/full-pool suffix, movement and sentinel order; reached matrix/UV/counter/conversion/queue guards preserve accepted prefixes.',
                    'bhEffBG keeps full mode0/mode1/fallthrough with unsigned white; reached queue capacity guard retains source prefix and actual queue token.',
                    'bhEff2D preserves full initialization/continuous UV-span quad and signed ani_ct; reached gidx service/queue guards retain source prefixes.',
                    'Fire201/218 retain source tables, counter/type order and reached RNG/inc/index admission; explicit int truncation and unsigned white.',
                    'Animated154 RNG and179 float->int validate only at reached service/conversion after source prefixes.',
                    'Animated155/180/188 retain static exp0 selection; reached pointer indexing validates table identity and inclusive sentinel extent.',
                    'Typed host draw callbacks replace void-pointer function casts.',
                    'bhEff182 rebinds its static UV table after host projection.',
                    'bhEff231 explicitly truncates source float cadence to int; bhEff232 uses unsigned white.',
                    'Wind scalars use the borrowed authoritative SYS wind owner.',
                    'bhEff233 retains the source schedule and guards reached arithmetic and UV subscripts.',
                    'bhEff234 initializes its UV pointer and uses UINT32_MAX for source white; the adapter rejects undefined mode/counter arithmetic.'],
        'ownership': 'Original bodies own smoke/spray animation, wind, rain particles and splash lifetime; host adapters own pool allocation and draw snapshots.'
    }, indent=2) + '\n', encoding='utf-8', newline='\n')


    # Shared allocator executes on the same native reservation array used by
    # weather and weapon callers. Payload backing remains with each family.
    from make_title_state import extract
    original=extract(source('src/ps2/veronica/prog/effect.c'),'bhSetExtraEffectWork')
    replacements=[
        ('O_WRK* bhSetExtraEffectWork()',
         'static RecvxEffectInstance* source_bhSetExtraEffectWork(RecvxEffectInstance *eff)'),
        ('O_WRK* op;', 'RecvxEffectInstance* op;'),
        ('op->flg', 'op->flags'),
        ('0x3)', '0x3u)'),
        ('npSetMemoryL(&op->flags, sizeof(O_WRK) / 4, 0);',
         'memset(op, 0, sizeof(*op));')]
    adapted=original
    for before,after in replacements:
        if before not in adapted:raise ValueError('Extra effect source operand drift: '+before)
        adapted=adapted.replace(before,after)
    inverse=adapted
    for before,after in reversed(replacements):
        if after not in inverse:raise ValueError('Extra effect inverse operand absent: '+after)
        inverse=inverse.replace(after,before)
    if inverse!=original:raise ValueError('Extra effect full-body inverse drift')
    (out/'effect_extra_work.inc').write_text(notice+adapted+'\n',encoding='utf-8',newline='\n')
    (out/'effect_extra_work.patch').write_text(''.join(difflib.unified_diff(
        original.splitlines(True),adapted.splitlines(True),fromfile='effect.c:bhSetExtraEffectWork',
        tofile='effect_extra_work.inc:source_bhSetExtraEffectWork')),encoding='utf-8',newline='\n')
    (out/'effect_extra_work.json').write_text(json.dumps({'upstream':PIN,'functions':[{
        'function':'bhSetExtraEffectWork','source_file':'effect.c','complete':True,
        'source_sha256':hashlib.sha256(original.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(adapted.encode()).hexdigest(),
        'generated_symbol':'source_bhSetExtraEffectWork','replacements':replacements,
        'inverse_matches_source':True,
        'owner':'existing RecvxEffectInstancePool.instances512 reservation domain; actor reservations participate through flags',
        'boundary':'source first free flags&3 scan and full native-slot zero before flag2; full pool NULL; payload ABI and retirement remain caller-owned'}]},indent=2)+'\n',encoding='utf-8',newline='\n')


    # One original controller for room, player and cinematic lighter consumers.
    # Static exp0 is derived from immutable type, never a guest pointer.
    original=extract(source('src/ps2/veronica/prog/effsub1.c'),'bhEff009')
    replacements=[
        ('void bhEff009(O_WRK* op)',
         'static void source_bhEff009(RecvxEffectInstance* op, uint32_t system_status,\n'
         '    uint32_t player_flags, uint32_t player_status, uint32_t player_model_flags,\n'
         '    uint32_t point_flags)'),
        ('UV_WORK* uvp;', 'const RecvxLighterUV* uvp;\n    const RecvxLighterUV* table;'),
        ('static UV_WORK ', 'static const RecvxLighterUV '),
        ('    switch (op->mode0)',
         '    table = (op->type >= 1u && op->type <= 3u) ? uvinfo_f1 : uvinfo_f0;\n\n'
         '    switch (op->mode0)'),
        ('op->exp0 = (unsigned char*)uvp;', 'table = uvp;'),
        ('(UV_WORK*)op->exp0 + op->ct0', 'table + op->ct0'),
        ('op->mode0', 'op->mode'), ('op->flg', 'op->flags'),
        ('op->bl_src', 'op->blend_source'), ('op->bl_dst', 'op->blend_destination'),
        ('op->ani_ct', 'op->texture_animation'), ('op->ct0', 'op->animation_index'),
        ('op->tex_id', 'op->texture_id'),
        ('sys->st_flg', '(system_status)'), ('sys->pt_flg', '(point_flags)'),
        ('plp->flg', '(player_flags)'), ('plp->stflg', '(player_status)'),
        ('plp->mdflg', '(player_model_flags)'),
        ('sys->ef_trs[sys->ef_trsn++] = op;', 'op->draw_enabled = 1;'),
    ]
    for corner in range(4):
        for axis,field in enumerate(('x','y','z')):
            replacements.append((f'op->tv[{corner}].{field}',f'op->quad_position[{corner}][{axis}]'))
        for axis,field in enumerate(('u','v')):
            replacements.append((f'op->tv[{corner}].{field}',f'op->quad_uv[{corner}][{axis}]'))
        replacements.append((f'op->tv[{corner}].col',f'op->quad_color[{corner}]'))
    adapted=original
    checked=[]
    for before,after in replacements:
        count=adapted.count(before)
        if not count:raise ValueError('Lighter source operand drift: '+before)
        checked.append((before,after,count))
        adapted=adapted.replace(before,after)
    inverse=adapted
    for before,after,count in reversed(checked):
        if inverse.count(after)!=count:raise ValueError('Lighter inverse operand drift: '+after)
        inverse=inverse.replace(after,before)
    if inverse!=original:raise ValueError('Lighter complete-body inverse drift')
    (out/'effect_lighter.inc').write_text(notice+
        'typedef struct { float u,v,xs,ys; } RecvxLighterUV;\n'+adapted+'\n',encoding='utf-8',newline='\n')
    (out/'effect_lighter.patch').write_text(''.join(difflib.unified_diff(
        original.splitlines(True),adapted.splitlines(True),fromfile='effsub1.c:bhEff009',
        tofile='effect_lighter.inc:source_bhEff009')),encoding='utf-8',newline='\n')
    (out/'effect_lighter.json').write_text(json.dumps({'upstream':PIN,'functions':[{
        'function':'bhEff009','source_file':'effsub1.c','complete':True,
        'source_sha256':hashlib.sha256(original.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(adapted.encode()).hexdigest(),
        'generated_symbol':'source_bhEff009','replacements':checked,'inverse_matches_source':True,
        'owner':'live RecvxEffectInstance fields; production room type1/player type2 share one body; existing isolated cinematic type3 API reuses it',
        'adaptation':'static UV exp0 derived from immutable type each call; native scalar/quad fields written in source order; ef_trs publication becomes draw_enabled; color mirror derives from quad0 after body',
        'boundary':'caller validates identity/mode/frame and link matrix; original absent/hidden/retired paths preserved; no raw O_WRK ABI or whole bhControlEffect/Monitor schedule parity'}]},indent=2)+'\n',encoding='utf-8',newline='\n')


if __name__ == '__main__':
    main()
