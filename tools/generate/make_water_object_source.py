"""Bounded x64 adaptation of the pinned PS2 water-object controller."""
import re


def append_water_object(source, function, parts, record, receipts):
    old = function(source('src/ps2/veronica/prog/objitm.c'), 'bhObj005')
    header = re.search(r'typedef struct HDR_PS\s*\{.*?\}\s*HDR_PS;',
                       source('include/ps2/veronica/prog/njplus.h'), re.S)[0]
    parts.append(header.replace('HDR_PS', 'RecvxWaterHeader'))
    new = old
    changes = []

    def replace(before, after, count=1):
        nonlocal new
        if new.count(before) != count:
            raise ValueError('water source seam drift: ' + before[:80])
        changes.append((before, after, count))
        new = new.replace(before, after)

    replace('NJS_POINT4', 'RecvxActorLaserPoint4', 5)
    replace('HDR_PS', 'RecvxWaterHeader', 5)
    replace('if ((sys->st_flg & 0x40))', 'if (recvx_actor_object_water_flag())')
    replace('npSetMemoryL((unsigned int*)sys->wt_wvp, sys->wt_nbpt, 0);',
            'recvx_actor_object_water_clear();')
    replace('cmd = op->mlwP->objP->model;', 'cmd = recvx_actor_object_water_model(op);')
    replace('wt_xp = (int)(op->xn - op->px) + 2;',
            'wt_xp = recvx_actor_object_water_int(op->xn - op->px) + 2;')
    replace('wt_zp = (int)(op->zn - op->pz) + 2;',
            'wt_zp = recvx_actor_object_water_int(op->zn - op->pz) + 2;\n        recvx_actor_object_water_extent(wt_xp, wt_zp);')
    replace('bhGetFreeMemory(', 'recvx_actor_object_water_allocate(', 2)
    replace('npCopyMemory(op->exp2, op->exp1, (nb * 32) + 72);',
            'memcpy(op->exp2, op->exp1, (size_t)(nb * 32) + 72u);')
    replace('xp = pp->x;', 'xp = recvx_actor_object_water_int(pp->x);')
    replace('zp = pp->z;', 'zp = recvx_actor_object_water_int(pp->z);')
    # Forming an out-of-allocation host pointer is forbidden; validate the
    # signed source index before forming it. No zero halo or edge clamp.
    replace('wty += zp + (xp * sys->wt_zp);',
            'wty += recvx_actor_object_water_index(xp, zp);')
    replace('*(RecvxActorLaserPoint4**)pp = (RecvxActorLaserPoint4*)wty;',
            'recvx_actor_object_water_map(op, i, pp, wty);')
    replace('sys->st_flg |= 0x40;', 'recvx_actor_object_water_flag_set();')
    replace('npSetOffsetUV2(op->mlwP->objP->model,', 'recvx_actor_object_water_uv(op,', 16)
    prefix = new[new.index('        pOrg = (RecvxWaterHeader*)op->exp2;', new.index('    case 1:')):
                 new.index('        asm volatile', new.index('    case 1:'))]
    replace(prefix, '        nb = op->ct2;\n\n')
    a = new.index('        asm volatile')
    b = new.index('        );', a) + len('        );')
    replace(new[a:b], '        recvx_actor_object_water_wave(op, nb, j);')
    a = new.index('        asm volatile')
    b = new.index('        );', a) + len('        );')
    replace(new[a:b], '        recvx_actor_object_water_decay(op);')
    replace('    exit:\n', '    /* Original assembly exit. */\n')
    replace('\n}', '\n    recvx_actor_object_water_publish(op);\n}')
    inverse = new
    for before, after, count in reversed(changes):
        if inverse.count(after) != count:
            raise ValueError('water inverse seam drift: ' + after[:80])
        inverse = inverse.replace(after, before)
    if inverse != old:
        raise ValueError('water inverse mismatch')
    record('bhObj005', old, new)
    receipts[-1].update(complete=False, source_file='src/ps2/veronica/prog/objitm.c',
        classification='partial-source-production-wired', replacements=changes,
        inverse_matches_source=True,
        caller='Monitor ordered ordinary object -> source_scalar_object_index',
        owner='room source O_WRK/SYS grid; actual shared mutable MLD consumer',
        remaining='VU numeric parity; out-of-grid arena byte owner; effect108 writer')
