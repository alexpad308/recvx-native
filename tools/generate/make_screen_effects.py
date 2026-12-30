"""Pinned screen/steam controllers. Imported by the existing weather recipe."""
from project_paths import WORKSPACE
from make_pad_source import ROOT, UP, PIN, source, function
import hashlib, json, difflib, re
from make_title_state import extract

def generate():
    parts=[]; rows=[]; patches=[]
    uv_frames={'bhEff210':20,'bhEff211':10,'bhEff212':16,'bhEff213':3}
    for name, filename in [('bhEff110','effsub1.c'),('bhEff111','effsub1.c'),
                           *((name,'effsub5.c') for name in uv_frames),('bhEff235','effsub5.c')]:
        original=function(source('src/ps2/veronica/prog/'+filename),name)
        text=original
        checked=[]
        def replace(before,after):
            nonlocal text
            if before==after or before not in text:return
            starts=[m.start() for m in re.finditer(re.escape(before),text)]
            delta=len(after)-len(before)
            outputs=[at+i*delta for i,at in enumerate(starts)]
            checked.append(dict(before=before,after=after,offsets=outputs))
            text=text.replace(before,after)
        if name=='bhEff110':
            if hashlib.sha256(original.encode()).hexdigest() != '4a78de367cbb2e82acb92582824c595141f807c99f78e87c210f7b604fcef26a':
                raise ValueError('Screen110 source identity drift')
            replace('void bhEff110(O_WRK* op)',
                'static int source_bhEff110(RecvxEffectInstance* op, RecvxScreenEffects* state, RecvxEffectInstancePool* pool, uint32_t* game_flags, uint32_t callback_flags, uint32_t effect_flags, uint32_t camera_flags, RecvxEffectScreenAspectService aspect_service, void* aspect_context)')
            # The source assignment to BHD_ASPECT_Y stays before its actual
            # NaView service. Refusal retains that prefix and stops this walk.
            for value,count in [('1.0f',4),('1.25f',1)]:
                call='njSetAspect(BHD_ASPECT_X, '+value+');'
                if text.count(call)!=count:
                    raise ValueError('Screen110 reached aspect call drift')
                replace(call,'if (screen_aspect(state, pool, op, aspect_service, aspect_context, '+value+')) return -2;')
            if text.count('\n}')!=1 or 'return;' in text:
                raise ValueError('Screen110 return shape drift')
            replace('\n}', '\n    return 0;\n}')
            start=text.index('                sys->memp =')
            end=text.index('                for (i =',start)
            replace(text[start:end],'                state->full_allocated = 1;\n\n')
        if name=='bhEff111':
            start=text.index('            bhGarbageTexture(')
            end=text.index('            op->bl_src',start)
            replace(text[start:end],'''            state->small_slot = (int)(op - pool->instances);
            state->small_allocated = 1;
            state->refresh = 1;
            op->texture_id = 111;

''')
        if name in ('bhEff210','bhEff212','bhEff213'):
            expected={'bhEff210':'94c1fbd898fea8e697e689ee0a607fc768aa010680a57c45330bb05e4a0e0bce',
                      'bhEff212':'9455bd36812cc60c9f9da9ac66e0914abe7ce3ac4c925b0d130e841b0aafcea6',
                      'bhEff213':'ade3193fbd514b2fa0fe6c0418a75088062e17cfd95a3264e408a800df7d06a0'}
            if hashlib.sha256(original.encode()).hexdigest()!=expected[name]:
                raise ValueError(name+' source identity drift')
        ordinary_trs=name in uv_frames or name=='bhEff235'
        if ordinary_trs:
            # These ordinary controllers share the authoritative room-slot walk,
            # not the independent 110/111 render-resource owner. Keep the source
            # guarded append at its original position and retain prefix writes.
            replace('void '+name+'(O_WRK* op)',
                'static int source_'+name+'(RecvxEffectInstance* op, RecvxEffectInstancePool* pool)')
            replace('return;', 'return 0;')
            replace('sys->ef_trs[sys->ef_trsn] = op;',
                'pool->trs3d_slots[pool->trs3d_count] = (uint16_t)(op - pool->instances);')
            replace('sys->ef_trsn++;', 'pool->trs3d_count++;')
            replace('sys->ef_trsn < 512', 'pool->trs3d_count < 512u')
            replace('\n}', '\n    return 0;\n}')
        if name in uv_frames:
            effect_id=name[5:]
            frames=uv_frames[name]
            replace('        op->ct0++;', f'''        if (op->ct0 == INT32_MAX)
            return screen_trs_required(pool, op, "{effect_id}.counter-increment");
        op->ct0++;''')
            replace('    op->az = (short)((65536.0f * op->sz) / 360.0f);', f'''    {{
        const float source_angle = (65536.0f * op->sz) / 360.0f;
        if (!isfinite(source_angle) || source_angle <= -32769.0f || source_angle >= 32768.0f)
            return screen_trs_required(pool, op, "{effect_id}.angle-short");
        op->az = (short)source_angle;
    }}''')
            # Preserve 213's row selector after the source's type-zero return.
            row='[(op->type - 1) % 3]' if name=='bhEff213' else ''
            lookup=f'    pInfo = &Eff{effect_id}UvInfo{row}[op->ct0];'
            if text.count(lookup)!=1:
                raise ValueError(name+' UV selector drift')
            replace(lookup, f'''    if (op->ct0 < 0 || op->ct0 >= {frames})
        return screen_trs_required(pool, op, "{effect_id}.uv-index");
{lookup}''')
        if name=='bhEff235':
            # Source clamps sz before either float-to-int use. Do not preflight
            # type/mode or erase that write; all nonzero uint16 types use modulo.
            replace('            op->ct1 = (op->ct0 * 3) / (int)op->sz;', '''            if (!isfinite(op->sz) || op->sz >= 2147483648.0f)
                return screen_trs_required(pool, op, "235.scale-int");
            if (op->ct0 < -715827882 || op->ct0 > 715827882)
                return screen_trs_required(pool, op, "235.counter-product");
            op->ct1 = (op->ct0 * 3) / (int)op->sz;''')
            replace('        op->tv[0].u = op->tv[2].u = (op->ct1  * 60)       / 256.0f;', '''        if (op->ct1 < -35791394 || op->ct1 > 35791394)
            return screen_trs_required(pool, op, "235.uv-product");
        op->tv[0].u = op->tv[2].u = (op->ct1  * 60)       / 256.0f;''')
            replace('        op->tv[1].u = op->tv[3].u = ((op->ct1 * 60) + 59) / 256.0f;', '''        if (op->ct1 > 35791393)
            return screen_trs_required(pool, op, "235.uv-offset");
        op->tv[1].u = op->tv[3].u = ((op->ct1 * 60) + 59) / 256.0f;''')
        changes=[('void '+name+'(O_WRK* op)', 'static void source_'+name+'(RecvxEffectInstance* op, RecvxScreenEffects* state, RecvxEffectInstancePool* pool, uint32_t* game_flags, uint32_t callback_flags, uint32_t effect_flags, uint32_t camera_flags)'),
          ('NJS_TEXTUREH_VTX','RecvxScreenVertex'), ('(NJS_TEXTURE_VTX*)op->pv','op->quad_position[0]'),
          ('op->tvp = op->quad_position[0];','/* Native local corners are stored inline. */'),
          ('(RecvxScreenVertex*)op->pvp','op->screen_vertices'),
          ('sys->ef_flg','effect_flags'),('sys->gm_flg','(*game_flags)'),('sys->cb_flg','callback_flags'),('cam.flg','camera_flags'),
          ('sys->ren_n','state->small_allocated'),('sys->rpb','state->grid'),
          ('sys->ef_thl[sys->ef_thln++] = op;','op->draw_enabled = 1;'),
          ('BHD_ASPECT_Y','state->aspect_y'),('njSetAspect(BHD_ASPECT_X, 1.0f);',''),('njSetAspect(BHD_ASPECT_X, 1.25f);',''),
          ('op->mode0','op->mode'),('op->flg','op->flags'),('op->lkono','op->link_node'),
          ('op->aspd','op->screen_phase'),('op->spd','op->screen_speed'),
          ('op->tex_id','op->texture_id'),          ('op->az','op->angle[2]'),('op->ani_ct','op->texture_animation'),('op->bl_src','op->blend_source'),('op->bl_dst','op->blend_destination'),
          ('op->sx','op->scale[0]'),('op->sy','op->scale[1]'),('op->sz','op->scale[2]')]
        for i in range(4):
            changes.append((f'op->ct{i}',f'op->counters[{i}]'))
            for j,field in enumerate(('x','y','z')):changes.append((f'op->tv[{i}].{field}',f'op->quad_position[{i}][{j}]'))
            for j,field in enumerate(('u','v')):changes.append((f'op->tv[{i}].{field}',f'op->quad_uv[{i}][{j}]'))
            changes.append((f'op->tv[{i}].col',f'op->quad_color[{i}]'))
        for before,after in changes:replace(before,after)
        replace(' = -1;', ' = UINT32_MAX;')
        replace('42.66666f * x','42.66666f * (float)x');replace('32.0f     * y','32.0f     * (float)y')
        # Only source-defined integer-to-float conversions; preserve arithmetic.
        replace('njSin(', 'screen_sin(');replace('njCos(', 'screen_cos(')
        inverse=text
        for step in reversed(checked):
            for at in reversed(step['offsets']):
                after=step['after']
                assert inverse[at:at+len(after)]==after,(name,at,after)
                inverse=inverse[:at]+step['before']+inverse[at+len(after):]
        assert inverse==original,(name,'inverse differs from pinned source')
        parts.append(text)
        row=dict(function=name,source_file=filename,source_sha256=hashlib.sha256(original.encode()).hexdigest(),generated_sha256=hashlib.sha256(text.encode()).hexdigest(),complete=ordinary_trs,inverse_matches_source=True,replacements=checked,scope=(
            'complete ordinary CPU controller; guarded original ef_trs append/count projected to stable live shared512 slot' if ordinary_trs else
            'CPU controller; 110/111 PS2 allocation/registry block replaced by native render-resource owner'))
        if name=='bhEff110':
            row.update(aspect_service='each of five original njSetAspect calls reaches the Monitor-owned NaView service after state->aspect_y; zero accepted, refusal stops current controller and later slots with source prefix retained',
                remaining='allocation/texture registry block remains native; full draw phase, capture/clear/composite, immutable heat grid, special scopes and device parity remain open')
        if ordinary_trs:
            row.update(caller='active ascending adopted NONE shared512 room-effect walk; single call per slot',
                owner='live RecvxEffectInstance in pool->instances; trs3d_slots/count/generation retained by existing room owner',
                failure='reached malformed arithmetic/index admission only, retaining source prefix; full512 silently skips original guarded append; no rollback',
                remaining='cross-owner global512 capacity/order, Game/Event draw phase, parent/mirror/backface/general primitive services and natural-route/device parity')
        rows.append(row)
        patches.extend(difflib.unified_diff(original.splitlines(True),text.splitlines(True),fromfile=filename+':'+name,tofile='screen_effects.inc:'+name))
    notice='/* Generated from recvx-decomp '+PIN+'.\n'+(UP/'LICENSE').read_text(encoding='utf-8').replace('*/','* /')+'\n*/\n'
    out=WORKSPACE/'source/build/generated'
    (out/'screen_effects.inc').write_text(notice+'typedef struct { short u,v; } EFF5UV;\n'+'\n'.join(parts),encoding='utf-8',newline='\n')
    (out/'screen_effects.patch').write_text(''.join(patches),encoding='utf-8',newline='\n')
    (out/'screen_effects.json').write_text(json.dumps(dict(upstream=PIN,functions=rows),indent=2)+'\n',encoding='utf-8',newline='\n')
    parts=[]; rows=[]; patches=[]
    for name in ('bhFogParameterCSet','bhFogParameterStart','bhTrapDamageSet'):
        original=extract(source('src/ps2/veronica/prog/event.c'),name)
        text=original; changes=[('unsigned int '+name+'()',
            'static unsigned int source_'+name+'(const unsigned char **cursor, RecvxEventTask *task, uint32_t *fog_color, uint32_t *state_flags, uint32_t *game_flags, uint32_t *player_status)'),
            ('{','{\n    (void)task; (void)fog_color; (void)state_flags; (void)game_flags; (void)player_status;'),
            ('bhScePtr','(*cursor)'),('bhCetask->e_lgt','task->light_points'),
            ('bhCetask->cnt2','task->loop_count2'),('bhCetask->cnt3','task->loop_count3'),
            ('njLinear','event_light_linear'),('sys->fog_col','(*fog_color)'),
            ('sys->st_flg','(*state_flags)'),('sys->gm_flg','(*game_flags)'),('plp->stflg','(*player_status)')]
        if name == 'bhFogParameterStart':
            # Consume the original instruction before reached arithmetic or
            # binding refusal. Each SYS owner is admitted at its source write.
            changes[0] = ('unsigned int '+name+'()',
                'static int source_'+name+'(const unsigned char **cursor, RecvxEventTask *task, RecvxEventRuntime *runtime)')
            changes[1] = ('{', '{')
            changes.extend([
                ('(*cursor) += 2;', '''(*cursor) += 2;
    if (!task->loop_count3) return -1;
    for (unsigned i = 0; i < 2; ++i)
        for (unsigned j = 0; j < 4; ++j)
            if (!isfinite(task->light_points[i][j]) ||
                task->light_points[i][j] < 0 || task->light_points[i][j] > 255)
                return -1;'''),
                ('v0 = ans[0];', 'if (!event_fog_uint_valid(ans[0])) return -1;\n    v0 = ans[0];'),
                ('v1 = ans[1];', 'if (!event_fog_uint_valid(ans[1])) return -1;\n    v1 = ans[1];'),
                ('v2 = ans[2];', 'if (!event_fog_uint_valid(ans[2])) return -1;\n    v2 = ans[2];'),
                ('(*fog_color) =', '''if (!event_fog_uint_valid(ans[0])) return -1;
    if (!runtime->fog_color) return -2;
    (*runtime->fog_color) ='''),
                ('(*state_flags) |=', '''if (!runtime->flags[5].words || !runtime->flags[5].count) return -2;
    (*runtime->flags[5].words) |='''),
                ('(*game_flags) |=', '''if (!runtime->flags[11].words || !runtime->flags[11].count) return -2;
    (*runtime->flags[11].words) |=''')])
        checked=[]
        for before,after in changes:
            count=text.count(before)
            if not count or before == after:continue
            text=text.replace(before,after,1 if before=='{' else count)
            checked.append((before,after,1 if before=='{' else count))
        inverse=text
        for before,after,count in reversed(checked):
            assert inverse.count(after)==count,(name,after)
            inverse=inverse.replace(after,before)
        assert inverse==original,name
        parts.append(text)
        rows.append(dict(function=name,complete=True,source_sha256=hashlib.sha256(original.encode()).hexdigest(),generated_sha256=hashlib.sha256(text.encode()).hexdigest(),inverse_matches_source=True,replacements=checked))
        if name == 'bhFogParameterStart':
            rows[-1].update(
                owner='current task light_points/cnt2/cnt3 and same Monitor SYS fog_color/state_flags/game_flags; no retained facade',
                failure='source consumes two bytes first; arithmetic rejects before reached conversion, each binding rejects at its write; accepted prefixes retained and interpreter wrapper locks reached refusal',
                arithmetic='existing point range retained; each float-to-uint32 conversion finite and within (-1,2^32) after truncation, no clamp or count-ratio rewrite',
                remaining='actual task cadence/EOR/GPU and return/Load/freeze/save unverified')
        patches.extend(difflib.unified_diff(original.splitlines(True),text.splitlines(True),fromfile='event.c:'+name,tofile='screen_event.inc:'+name))
    # Inline tv UV belongs to the accepted ordinary room work. Keep owner
    # lookup after all source cursor increments, before the first UV write.
    name='bhEffUVSet'
    original=extract(source('src/ps2/veronica/prog/event.c'),name)
    text=original
    changes=[('unsigned int bhEffUVSet()',
        'static int source_bhEffUVSet(RecvxEventRuntime *runtime, const unsigned char **cursor)'),
        ('O_WRK* e_ep;', 'RecvxEffectInstance* e_ep;\n    int admission;'),
        ('bhScePtr', '(*cursor)'),
        ('*(unsigned short*)(*cursor)', '(int)read16(*cursor)'),
        ('e_ep = &eff[sys->efid[v0]];',
         'admission = event_effect_uv_work(runtime, (unsigned)v0, &e_ep);\n    if (admission) return admission;')]
    for corner in range(4):
        for axis,field in enumerate(('u','v')):
            changes.append((f'e_ep->tv[{corner}].{field}',f'e_ep->quad_uv[{corner}][{axis}]'))
    checked=[]
    for before,after in changes:
        count=text.count(before)
        assert count,(name,'source operand drift',before)
        text=text.replace(before,after)
        checked.append((before,after,count))
    inverse=text
    for before,after,count in reversed(checked):
        assert inverse.count(after)==count,(name,'inverse operand drift',after)
        inverse=inverse.replace(after,before)
    assert inverse==original,(name,'inverse differs from pinned source')
    parts.append(text)
    rows.append(dict(function=name,source_file='event.c',complete=True,
        source_sha256=hashlib.sha256(original.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(text.encode()).hexdigest(),
        generated_symbol='source_bhEffUVSet',inverse_matches_source=True,replacements=checked,
        caller='event opcode0x88; 27 authored instruction-boundary calls in RM_5001/RM_5500/RM_7240/RM_9090; dynamic reachability unverified',
        owner='accepted room effects[record].slot -> live shared RecvxEffectInstance.quad_uv; borrowed for one instruction; source-owned derived views remain required',
        scope='complete original decoder and eight inline tv UV writes; unsigned16 operands and division by256.0f; no clamp, mode/flags mutation or active gate',
        failure='10-byte preflight before source entry; owner admission follows all operands, retains consumed cursor on refusal, and precedes first UV write; no rollback/retry',
        remaining='non-NONE authoritative source UV bridge, separate bhEffUVSet2 pvp owner, full effect scheduling/draw and natural-route runtime'))
    patches.extend(difflib.unified_diff(original.splitlines(True),text.splitlines(True),fromfile='event.c:'+name,tofile='screen_event.inc:'+name))
    # THL UVs live in pvp, with a 512-pixel source texture domain.
    name='bhEffUVSet2'
    original=extract(source('src/ps2/veronica/prog/event.c'),name)
    text=original
    changes=[
        ('unsigned int bhEffUVSet2()',
         'static int source_bhEffUVSet2(RecvxEventRuntime *runtime, const unsigned char **cursor)'),
        ('NJS_TEXTUREH_VTX* tvp;', 'RecvxScreenVertex* tvp;'),
        ('O_WRK* op; // not from DWARF', 'int admission;'),
        ('bhScePtr', '(*cursor)'),
        ('*(unsigned short*)(*cursor)', '(int)read16(*cursor)'),
        ('op = &eff[sys->efid[v0]];\n\n    tvp = (NJS_TEXTUREH_VTX*)op->pvp;',
         'admission = event_screen_uv_work(runtime, *cursor, (unsigned)v0, &tvp);\n'
         '    if (admission) return admission;'),
    ]
    checked=[]
    for before,after in changes:
        count=text.count(before)
        assert count,(name,'source operand drift',before)
        text=text.replace(before,after)
        checked.append((before,after,count))
    inverse=text
    for before,after,count in reversed(checked):
        assert inverse.count(after)==count,(name,'inverse operand drift',after)
        inverse=inverse.replace(after,before)
    assert inverse==original,(name,'inverse differs from pinned source')
    parts.append(text)
    rows.append(dict(function=name,source_file='event.c',complete=True,
        source_sha256=hashlib.sha256(original.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(text.encode()).hexdigest(),
        generated_symbol='source_bhEffUVSet2',inverse_matches_source=True,replacements=checked,
        caller='opcode0xaa; RM7030 event0 EVT+0x17a record3/id111; user log18652',
        owner='accepted room record -> shared effect111 work -> pvp screen_vertices -> existing THL presenter',
        scope='complete 10-byte decoder and eight UV writes using original unsigned halfwords and /512.0f',
        failure='preflight width; consumed owner refusal locks Event; all UV writes follow owner admission',
        remaining='other pvp layouts require their own source owner; natural-route presentation unverified'))
    patches.extend(difflib.unified_diff(original.splitlines(True),text.splitlines(True),fromfile='event.c:'+name,tofile='screen_event.inc:'+name))
    # The same ordinary owner receives the original byte-wide type writer.
    # Resolve only after its four-byte cursor prefix, including the pad byte.
    name='bhEffTypeSet'
    original=extract(source('src/ps2/veronica/prog/event.c'),name)
    text=original
    changes=[('unsigned int bhEffTypeSet()',
        'static int source_bhEffTypeSet(RecvxEventRuntime *runtime, const unsigned char **cursor)'),
        ('O_WRK* op; // not from DWARF', 'uint16_t *type, *view;\n    int admission;'),
        ('bhScePtr','(*cursor)'),
        ('op = &eff[sys->efid[v0]];',
         'admission = event_effect_type_work(runtime, v0, &type, &view);\n    if (admission) return admission;'),
        ('op->type = v1;', '*type = (uint16_t)v1;\n    *view = *type;')]
    checked=[]
    for before,after in changes:
        count=text.count(before)
        assert count,(name,'source operand drift',before)
        text=text.replace(before,after)
        checked.append((before,after,count))
    inverse=text
    for before,after,count in reversed(checked):
        assert inverse.count(after)==count,(name,'inverse operand drift',after)
        inverse=inverse.replace(after,before)
    assert inverse==original,(name,'inverse differs from pinned source')
    parts.append(text)
    rows.append(dict(function=name,source_file='event.c',complete=True,
        source_sha256=hashlib.sha256(original.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(text.encode()).hexdigest(),
        generated_symbol='source_bhEffTypeSet',inverse_matches_source=True,replacements=checked,
        caller='event opcode0xad; RM5001 event15 RDX0x1bec36 record4/id212; dynamic reachability unverified',
        owner='accepted room record -> authoritative shared512 type and derived native view',
        scope='complete original decoder and byte2 type write; four-byte cursor before owner access',
        failure='four-byte preflight; consumed cursor/prefix retained on owner refusal; Event room failure lock',
        remaining='other effect owners and natural-route runtime'))
    patches.extend(difflib.unified_diff(original.splitlines(True),text.splitlines(True),fromfile='event.c:'+name,tofile='screen_event.inc:'+name))
    name='bhEffLinkOffsetSet'
    original=extract(source('src/ps2/veronica/prog/event.c'),name)
    text=original
    changes=[
        ('unsigned int bhEffLinkOffsetSet()',
         'static int source_bhEffLinkOffsetSet(RecvxEventRuntime *runtime, const unsigned char **cursor)'),
        ('O_WRK* e_ep;', 'RecvxEffectInstance* e_ep;\n    float *axis[3];\n    int admission;'),
        ('bhScePtr','(*cursor)'),
        ('*(unsigned short*)(*cursor)', '(float)read16(*cursor)'),
        ('e_ep = &eff[sys->efid[v0]];',
         'admission = event_effect_link_offset_work(runtime, (unsigned)v0, &e_ep, axis);\n    if (admission) return admission;'),
        ('e_ep->lox','(*axis[0])'),
        ('e_ep->loy','(*axis[1])'),
        ('e_ep->loz','(*axis[2])'),
        ('return 1;', 'if (e_ep->native_owner != RECVX_EFFECT_NATIVE_OWNER_NONE)\n        for (unsigned i=0;i<3u;++i)e_ep->link_offset[i]=*axis[i];\n    return 1;'),
    ]
    checked=[]
    for before,after in changes:
        count=text.count(before)
        assert count,(name,'source operand drift',before)
        text=text.replace(before,after)
        checked.append((before,after,count))
    inverse=text
    for before,after,count in reversed(checked):
        assert inverse.count(after)==count,(name,'inverse operand drift',after)
        inverse=inverse.replace(after,before)
    assert inverse==original,(name,'inverse differs from pinned source')
    parts.append(text)
    rows.append(dict(function=name,source_file='event.c',complete=True,
        source_sha256=hashlib.sha256(original.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(text.encode()).hexdigest(),
        generated_symbol='source_bhEffLinkOffsetSet',inverse_matches_source=True,replacements=checked,
        caller='event opcode 0xd2; RM6100 event19 record31 and other cinematic callers',
        owner='room record -> native NONE offsets or source ACTOR/SOURCE_FIRE lox/loy/loz and derived view',
        failure='ten-byte preflight; four-byte cursor prefix before owner lookup; no writes on refusal'))
    patches.extend(difflib.unified_diff(original.splitlines(True),text.splitlines(True),
        fromfile='event.c:'+name,tofile='screen_event.inc:'+name))
    # Full B0 writes the persistent shared EF_WORK before allocating NONE work.
    name='bhHEffectSet2'
    original=extract(source('src/ps2/veronica/prog/event.c'),name)
    text=original
    changes=[('unsigned int bhHEffectSet2()',
        'static int source_bhHEffectSet2(RecvxEventRuntime *runtime, const unsigned char **cursor, const RecvxRoomEquipmentEffectFields *fields)'),
        ('EF_WORK *eft;','int admission;'),
        ('    eft = &sys->ef;', '    /* The caller already borrowed the authoritative EF_WORK fields. */'),
        ('bhScePtr','(*cursor)'),
        ('*(unsigned short*)(*cursor)','read16(*cursor)'),
        ('eft->ax = v3 * (65536.0f / 360.0f);',
         'eft->ax = (int16_t)(int32_t)(v3 * (65536.0f / 360.0f));'),
        ('eft->ay = v3 * (65536.0f / 360.0f);',
         'eft->ay = (int16_t)(int32_t)(v3 * (65536.0f / 360.0f));'),
        ('bhSetEffectTb(eft, NULL, NULL, v4);',
         'admission = event_animated_allocate(runtime, fields, (unsigned)v4);\n    if (admission) return admission;')]
    for field,mapped in [('flg','flags'),('id','id'),('type','type'),('mdlver','model_version'),
                         ('flr_no','floor'),('ax','angle_x'),('ay','angle_y')]:
        changes.append(('eft->'+field,'(*fields->'+mapped+')'))
    for axis,field in enumerate(('x','y','z')):
        changes.extend([('eft->p'+field,f'(*fields->position[{axis}])'),
                        ('eft->s'+field,f'(*fields->scale[{axis}])')])
    checked=[]
    for before,after in changes:
        count=text.count(before)
        assert count,(name,'source operand drift',before)
        text=text.replace(before,after)
        checked.append((before,after,count))
    inverse=text
    for before,after,count in reversed(checked):
        assert inverse.count(after)==count,(name,'inverse operand drift',after)
        inverse=inverse.replace(after,before)
    assert inverse==original,(name,'inverse differs from pinned source')
    parts.append(text)
    rows.append(dict(function=name,source_file='event.c',complete=True,
        source_sha256=hashlib.sha256(original.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(text.encode()).hexdigest(),
        generated_symbol='source_bhHEffectSet2',inverse_matches_source=True,replacements=checked,
        caller='event opcode0xb0; RM5001 event15 RDX0x1bec1c id210/type1; existing113/211 retained',
        owner='persistent source SYS.ef via call-local fields; final shared512 NONE allocation consumes actual request',
        scope='complete original22-byte decoder; source-order writes; uint16 reads; final flg/floor/model and allocation',
        portability='byte-derived degrees truncate safely to int32 then narrow low16 to signed EF_WORK short, retaining existing native policy; no clamp',
        failure='source prefix/PC retained; malformed versus required; pool-full -1 remains normal drop; Event failure sticky until room bind',
        remaining='other effect control/resource families and natural-route runtime'))
    patches.extend(difflib.unified_diff(original.splitlines(True),text.splitlines(True),fromfile='event.c:'+name,tofile='screen_event.inc:'+name))
    (out/'screen_event.inc').write_text(notice+'\n'.join(parts),encoding='utf-8',newline='\n')
    (out/'screen_event.patch').write_text(''.join(patches),encoding='utf-8',newline='\n')
    (out/'screen_event.json').write_text(json.dumps(dict(upstream=PIN,functions=rows),indent=2)+'\n',encoding='utf-8',newline='\n')

    control=extract(source('src/ps2/veronica/prog/event.c'),'Player_controll')
    old=control[control.index('    case 150:'):control.index('    case 131:')]
    new=old.replace('bhScePtr','(*cursor)').replace('plp->exp1','head').replace('bhCetask->work->exp1','head')
    wrapper='static inline int source_player_screen_head(const unsigned char **cursor, unsigned char *head)\n{\n    switch (**cursor) {\n'
    tail='    default:return -2;\n    }\n    return 0;\n}\n'
    assert new.replace('(*cursor)','bhScePtr').replace('head','HEAD')==old.replace('plp->exp1','HEAD').replace('bhCetask->work->exp1','HEAD')
    # Borrow EXP1 at its first authored dereference, after the source cursor
    # prefix. The caller retains that cursor on REQUIRED and never replays it.
    for statement in ('((int*)head)[0] |= 0x1E0;', '((int*)head)[0] |= 0x14;',
                      '((int*)head)[24] =', '((unsigned char*)head)[120] = 0;'):
        assert new.count(statement)==(2 if statement=='((int*)head)[0] |= 0x1E0;' else 1), ('head admission seam drift', statement)
        new=new.replace(statement, 'if (!head) return -2;\n            '+statement)
    new=new.replace('((int*)head)[0] |= 0x1C;', 'if (!head) return -2;\n        ((int*)head)[0] |= 0x1C;')
    new=new.replace('((int*)head)[16] = v0;', '((int*)head)[16] = (int)v0;')
    new=new.replace('((short*)head)[34] = v1;', '((short*)head)[34] = (short)v1;')
    new=new.replace('((short*)head)[35] = v2;', '((short*)head)[35] = (short)v2;')
    # EVT storage has byte alignment. Retain each original little-endian
    # halfword read at its source use rather than overlaying an unaligned ptr.
    assert new.count('unsigned short *a0;')==1
    new=new.replace('unsigned short *a0;', 'const unsigned char *a0;')
    new=new.replace('a0 = (unsigned short*)(*cursor);', 'a0 = (*cursor);')
    new=new.replace('(*cursor) = (unsigned char*)&a0[3];', '(*cursor) = a0 + 6;')
    new=new.replace('(*a0++ >> 1)', '(((int)a0[0] | ((int)a0[1] << 8)) >> 1)')
    # Only the selected X/Y sign branch advances a0; place each advance
    # after that branch has read its halfword, before the next axis read.
    needle_x='        if ((((unsigned char*)head)[120] & 0x20))'
    assert new.count(needle_x)==1
    new=new.replace(needle_x, '        a0 += 2;\n'+needle_x)
    needle_z='        ((int*)head)[23] ='
    assert new.count(needle_z)==1
    new=new.replace(needle_z, '        a0 += 2;\n'+needle_z)
    new=new.replace('((char*)head)[120] = v0;', 'head[120] = (unsigned char)v0;')
    new=re.sub(r'(\(\(int\*\)head\)\[2[123]\] = )([^;]+);', r'\1(int)(\2);', new)
    head_spans=[dict(source_start=a,source_end=b,adapted_start=c,adapted_end=d,
        source=old[a:b],adapted=new[c:d])
        for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes()
        if tag!='equal']
    inverse=new
    for span in reversed(head_spans):
        a,b=span['adapted_start'],span['adapted_end']
        assert inverse[a:b]==span['adapted']
        inverse=inverse[:a]+span['source']+inverse[b:]
    assert inverse==old, 'head reached-owner inverse drift'
    player_control=extract(source('src/ps2/veronica/prog/player.c'),'bhControlPlayer')
    start=player_control.index('        if (((plp->stflg & 0x281000))')
    end=player_control.index('        if (plp->hp < 0)',start)
    damage_old=player_control[start:end].rstrip()
    damage_new=damage_old.replace('plp->stflg','status').replace('((EXP_WORK*)plp->exp0)->dm_ct','(*count)').replace('plp->hp','(*hp)')
    assert damage_new.replace('status','plp->stflg').replace('(*count)','((EXP_WORK*)plp->exp0)->dm_ct').replace('(*hp)','plp->hp')==damage_old
    damage_body='static inline void source_screen_periodic_damage(uint32_t status,int *count,int *hp)\n{\n'+damage_new+'\n}\n'
    (out/'screen_player.inc').write_text(notice+wrapper+new+tail+damage_body,encoding='utf-8',newline='\n')
    (out/'screen_player.json').write_text(json.dumps(dict(upstream=PIN,functions=[
        dict(function='bhControlPlayer',complete=False,scope='periodic damage slice; existing P identity extended',source_slice_sha256=hashlib.sha256(damage_old.encode()).hexdigest(),generated_slice_sha256=hashlib.sha256(damage_new.encode()).hexdigest()),
        dict(function='Player_controll',complete=False,scope='selectors 150/129/130/141/142; reached aligned 124-byte EXP1 owner; refusal retains source cursor',reversible_spans=head_spans,inverse_matches_source=True,source_slice_sha256=hashlib.sha256(old.encode()).hexdigest(),generated_slice_sha256=hashlib.sha256(new.encode()).hexdigest())]),indent=2)+'\n',encoding='utf-8',newline='\n')
    (out/'screen_player.patch').write_text(''.join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='event.c:Player_controll.150-130',tofile='screen_player.inc'))+''.join(difflib.unified_diff(damage_old.splitlines(True),damage_new.splitlines(True),fromfile='player.c:bhControlPlayer.periodic-damage',tofile='screen_player.inc')),encoding='utf-8',newline='\n')

if __name__=='__main__':generate()
