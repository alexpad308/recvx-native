"""Generate the pinned production box-collision body."""
from project_paths import WORKSPACE
from source_inputs import source_pin


def main():
    from make_pad_source import ROOT,UP,PIN,source,function
    if source_pin()!=PIN:
        raise ValueError("Review collision pin")
    body=function(source("src/ps2/veronica/prog/hitchk.c"),"bhCheckBox")


    # Execute the complete original body with explicit native geometry/math operands.
    import difflib
    import hashlib
    import json
    replacements=[
        ('int bhCheckBox(ATR_WORK* hp, NJS_POINT3* pos, float ar, float ah, unsigned int aflg)',
         'static int source_bhCheckBox(const PlayerBoxWork* hp, PlayerBoxPoint* pos, float ar, float ah, unsigned int aflg, float room_height)'),
        ('h = rom->h;', 'h = room_height;'),
        ('njSqrt(', 'sqrtf('),
        ('ln = sqrtf((px * px) + (pz * pz));',
         'ln = sqrtf((px * px) + (pz * pz));\n                    if (!isfinite(ln)) return -1;'),
        ('r = 10430.381f * atan2f(px, pz);', 'r = (int)(10430.381f * atan2f(px, pz));'),
        ('njSinCos(', 'player_box_sincos('),
        ('aflg & 0x1)', 'aflg & 0x1u)'),
        ('aflg & 0x2)', 'aflg & 0x2u)'),
        ('aflg & 0x4)', 'aflg & 0x4u)'),
        ('aflg & 0x8)', 'aflg & 0x8u)')]
    adapted=body
    for before,after in replacements:
        if before not in adapted:raise ValueError('Box source operand drift: '+before)
        adapted=adapted.replace(before,after)
    inverse=adapted
    for before,after in reversed(replacements):
        if after not in inverse:raise ValueError('Box inverse operand absent: '+after)
        inverse=inverse.replace(after,before)
    if inverse!=body:raise ValueError('Box complete-body inverse drift')
    notice='/* Pinned recvx-decomp '+PIN+'\n'+(UP/'LICENSE').read_text(encoding='utf-8')+'*/\n'
    out=WORKSPACE/'source/build/generated'
    (out/'player_box.inc').write_text(notice+adapted+'\n',encoding='utf-8')
    (out/'player_box.patch').write_text(''.join(difflib.unified_diff(body.splitlines(True),adapted.splitlines(True),
        fromfile='hitchk.c:bhCheckBox',tofile='player_box.inc:source_bhCheckBox')),encoding='utf-8')
    (out/'player_box.json').write_text(json.dumps({'upstream':PIN,'functions':[{
        'function':'bhCheckBox','source_file':'hitchk.c','complete':True,
        'source_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(adapted.encode()).hexdigest(),
        'generated_symbol':'source_bhCheckBox','replacements':replacements,'inverse_matches_source':True,
        'owner':'call-local typed geometry/position; existing room collision records; no persistent work',
        'boundary':'unchanged public admission/finite overflow guard; source signed extents/corner order and old libm math seam; sqrt failure leaves public output/hit untouched'}]},indent=2)+'\n',encoding='utf-8')


def floor_source():
    from make_pad_source import ROOT, UP, PIN, source, function
    import difflib
    import hashlib
    import json
    if source_pin() != PIN:
        raise ValueError("Review floor collision pin")
    original = function(source("src/ps2/veronica/prog/hitchk.c"), "bhCheckFloorP")
    replacements = [
        ("void bhCheckFloorP(BH_PWORK* pp)",
         "static int source_bhCheckFloorP(const RecvxRoomCollisionView *static_records, const RecvxRoomCollisionView *dynamic_records, int8_t floor, const float position[3], int32_t angle_y, float radius, float forward_x, float forward_z, float radius_current, RecvxPlayerFloorState *state)"),
        ("ATR_WORK* fp;", "const RecvxRoomCollisionRecord* fp;"),
        ("float* dp;", "int query_result = RECVX_ROOM_OK;"),
        ("njSinCos(pp->ay, &spx, &spz);", "player_box_sincos(angle_y, &spx, &spz);"),
        ("dp = (float*)plp->exp0;", "/* Same EXP0 fields supplied by the caller. */"),
        ("dp[9]", "forward_x"), ("dp[11]", "forward_z"), ("dp[7]", "radius_current"),
        ("    pp->stflg &= ~0x100000;", "    if (!isfinite(spx) || !isfinite(spz)) return RECVX_ROOM_BAD_ARGUMENT;\n    pp->stflg &= ~0x100000;"),
        ("rom->flr_n + sys->mflr_n", "(int)(static_records->counts[2] + dynamic_records->counts[2])"),
        ("i < rom->flr_n", "i < (int)static_records->counts[2]"),
        ("&rom->flrp[i]", "&static_records->records[2][i]"),
        ("&sys->mflrp[i - rom->flr_n]", "&dynamic_records->records[2][i - (int)static_records->counts[2]]"),
        ("        if ((fp->flg & 0x1)) \n        {", "        if ((fp->flg & 0x1)) \n        {\n            if (!player_floor_record_valid(fp)) return RECVX_ROOM_BAD_ARGUMENT;"),
        ("(pp->ay + 8192) & 0xC000", "(int)(((uint32_t)angle_y + 8192u) & 0xC000u)"),
        ("sys->cb_flg", "state->callback_flags"), ("sys->flr_idx", "state->floor_index"),
        ("pp->stflg", "state->status"), ("pp->flg2", "state->flags2"),
        ("plp->flg", "state->flags"), ("pp->flg", "state->flags"),
        ("pp->flr_snd", "state->sound"), ("pp->footeff", "state->foot_effect"),
        ("pp->flr_no", "floor"), ("pp->ar", "radius"),
        ("pp->px", "position[0]"), ("pp->py", "position[1]"), ("pp->pz", "position[2]"),
    ]
    for before, after in [("flg", "flags"), ("attr", "attributes"), ("flr_no", "floor"),
                          ("px", "position[0]"), ("py", "position[1]"), ("pz", "position[2]"),
                          ("w", "extent[0]"), ("h", "extent[1]"), ("d", "extent[2]"), ("prm0", "parameters[0]")]:
        replacements.append(("fp->" + before, "fp->" + after))
    for x, z in [("px", "pz"), ("px", "pz - radius"), ("px + radius", "pz"),
                 ("px", "pz + radius"), ("px - radius", "pz")]:
        replacements.append(("bhCheckDansaAtari(floor, " + x + ", " + z + ") != NULL",
            "player_floor_step(static_records, dynamic_records, floor, " + x + ", " + z + ", &query_result) != 0"))
    replacements.append(("return;", "return query_result;"))
    adapted = original
    for before, after in replacements:
        if before not in adapted:
            raise ValueError("Floor operand drift: " + before)
        adapted = adapted.replace(before, after)
    adapted = adapted[:-1] + "    return query_result;\n}"
    spans = []
    for tag, a, b, c, d in difflib.SequenceMatcher(None, original, adapted, autojunk=False).get_opcodes():
        if tag != "equal": spans.append(dict(source_start=a, source_end=b, generated_start=c,
            generated_end=d, source=original[a:b], generated=adapted[c:d]))
    inverse = adapted
    for span in reversed(spans):
        a, b = span["generated_start"], span["generated_end"]
        if inverse[a:b] != span["generated"]: raise ValueError("Floor inverse span drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != original: raise ValueError("Floor complete-body inverse drift")
    notice = '/* Pinned recvx-decomp ' + PIN + '\n' + (UP/'LICENSE').read_text(encoding='utf-8') + '*/\n'
    out = WORKSPACE/'source/build/generated'
    (out/'player_floor.inc').write_text(notice + adapted + '\n', encoding='utf-8', newline='\n')
    (out/'player_floor.patch').write_text(''.join(difflib.unified_diff(original.splitlines(True), adapted.splitlines(True),
        fromfile='hitchk.c:bhCheckFloorP', tofile='player_floor.inc:source_bhCheckFloorP')), encoding='utf-8', newline='\n')
    (out/'player_floor.json').write_text(json.dumps({'upstream':PIN, 'functions':[{
        'function':'bhCheckFloorP', 'source_file':'src/ps2/veronica/prog/hitchk.c', 'complete':True,
        'classification':'complete-source-production-wired-history-dedup-pending',
        'source_sha256':hashlib.sha256(original.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(adapted.encode()).hexdigest(), 'generated_symbol':'source_bhCheckFloorP',
        'adaptation_spans':spans, 'replacements':replacements, 'inverse_matches_source':True,
        'caller':'shared recvx_player_floor_control: ordinary/stairs/entry/return; prefix entry: actor graph script after contact/wall',
        'owner':'same public floor state and existing static/dynamic floor/misc records; no persistent source facade',
        'boundary':'public atomic wrapper and source prefix entry share one body; original loop/last-write/five early returns; existing libm/checked step-region seam; full player head/model sequencing/runtime open'}]}, indent=2)+'\n', encoding='utf-8', newline='\n')


if __name__ == "__main__":
    main()
    floor_source()
