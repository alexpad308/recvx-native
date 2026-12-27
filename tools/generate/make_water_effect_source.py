"""Adopt original water impulse/wet-foot producers into the existing actor owner."""
def append_water_effects(source,function,record,receipts):
    old=function(source('src/ps2/veronica/prog/effsub1.c'),'bhEff108')
    changes=[('(!(sys->st_flg & 0x40))','(!recvx_actor_object_water_flag())'),
             ('ox = op->px;', 'ox = recvx_actor_ripple_int(op->px);'),
             ('oy = op->pz;', 'oy = recvx_actor_ripple_int(op->pz);'),
             ('r = op->car;', 'r = recvx_actor_ripple_int(op->car);'),
             ('wty = (float*)sys->wt_wvp;\n                wty += ay + (ax * sys->wt_zp);',
              'wty = recvx_actor_ripple_cell(ax, ay);')]
    new=old
    for a,b in changes:
        assert new.count(a)==(8 if a.startswith('wty') else 1),a
        new=new.replace(a,b)
    inverse=new
    for a,b in reversed(changes):inverse=inverse.replace(b,a)
    assert inverse==old
    record('bhEff108',old,new)
    receipts[-1].update(complete=True,source_file='src/ps2/veronica/prog/effsub1.c',
        replacements=changes,inverse_matches_source=True,
        owner='same actor effects512 and bhObj005 SYS water grid; per-cell checked writes preserve source order')
    for name in ('bhSetWaterSplash','bhSetWaterSplash2','bhSetWaterSplash3'):
        old=function(source('src/ps2/veronica/prog/pwksub.c'),name)
        new=old.replace(name+'(','recvx_raw_'+name+'(',1)
        record(name,old,new)
        receipts[-1].update(complete=True,source_file='src/ps2/veronica/prog/pwksub.c',
            owner='live actor/player pose, ground/water ATR and common weapon effect11 allocator; node0/1/2 retained')

    filename = 'src/ps2/veronica/prog/pwksub.c'
    old = function(source(filename), 'bhSetWaterSplash4')
    record('bhSetWaterSplash4', old, old)
    receipts[-1].update(complete=True, source_file=filename,
        generated_symbol='bhSetWaterSplash4', inverse_matches_source=True,
        classification='complete-source-production-wired',
        caller='bhCheckGunAtari and bhEff013 after the original line/water hit',
        owner='same SYS.ef and shared weapon effect11 owner; type+10, side nodes0/1 in source order')


def append_waterfall(source, function, parts, record, receipts):
    import re

    header = source("include/ps2/veronica/prog/effsub0.h")
    layout = re.search(r"typedef struct EFF0UVWHUC\s*\{.*?\}\s*EFF0UVWHUC;", header, re.S)
    if layout is None:
        raise ValueError("Waterfall UV layout drift")
    parts.append(re.sub(r"//[^\n]*", "", layout[0]))
    filename = "src/ps2/veronica/prog/effsub0.c"
    text = source(filename)
    for name in ("bhEff190", "bhEff191"):
        old = function(text, name)
        changes = [("op->flg &= ~0x1000000;", "op->flg &= ~0x1000000u;")] if name == "bhEff190" else [
            ("rand()", "recvx_actor_source_rand()"),
            ("op->tv[3].col = -1;", "op->tv[3].col = UINT32_MAX;"),
        ]
        new = old
        for before, after in changes:
            if new.count(before) != (2 if before == "rand()" else 1):
                raise ValueError("Waterfall source operand drift: " + before)
            new = new.replace(before, after)
        inverse = new
        for before, after in reversed(changes):
            inverse = inverse.replace(after, before)
        if inverse != old:
            raise ValueError("Waterfall complete-body inverse drift: " + name)
        record(name, old, new)
        receipts[-1].update(complete=True, source_file=filename,
            replacements=changes, inverse_matches_source=True,
            classification="complete-source-production-wired",
            caller="authored room ID190 record -> bhEff190 -> bhSetEffectTb ID191 -> source TRS queue",
            owner="single actor SYS.ef / ascending shared 512 slots / room texture 429",
            boundary="source/static only; natural route, return and visuals unverified")
