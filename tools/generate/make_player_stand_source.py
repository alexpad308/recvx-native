"""Generate the pinned production stand-motion owner."""
from project_paths import WORKSPACE
from source_inputs import source_pin


def main():
    import re
    import hashlib
    import json
    import difflib
    from make_pad_source import ROOT, UP, PIN, source, function

    if source_pin() != PIN:
        raise ValueError("Review stand source before changing the pin")
    original = source("src/ps2/veronica/prog/player.c")
    body = function(original, "bhStandPlayerMotion")
    table = re.search(r"const unsigned short PlMtnAct\[2\]\[3\]\[7\]\s*=\s*\{.*?\};",
                      original, re.S)
    if table is None:
        raise ValueError("Original stand motion table missing")

    # The production caller uses the same complete pinned body and table. Existing
    # actor/action/entity owners are passed explicitly; there is no BH_PWORK copy.
    live = body.replace("void bhStandPlayerMotion()", "static int player_stand_source(PlayerStandContext *ctx)")
    live = re.sub(r'\(\(int\*\)plp->exp0\)\[5\] = ([012]);',
                  r'player_stand_damage(ctx, \1);', live)
    live = live.replace('((int*)plp->exp0)[5]', 'player_stand_word(ctx,20)')
    live = live.replace('((int*)plp->exp0)[0]', 'player_stand_word(ctx,0)')
    live = live.replace('*(int*)&plp->mode0 = 1;',
        'ctx->actor->mode[0]=1; ctx->actor->mode[1]=ctx->actor->mode[2]=ctx->actor->mode[3]=0;')
    live = live.replace('*(float*)&plp->exp0[72] = plp->px;',
        'player_stand_position(ctx,72,0);')
    live = live.replace('*(float*)&plp->exp0[80] = plp->pz;',
        'player_stand_position(ctx,80,2);')
    for old,new in [('plp->hp','ctx->hp'),('plp->stflg','(*ctx->status)'),
                    ('plp->flg','(*ctx->flags)'),('plp->mtn_no','ctx->actor->motion_number'),
                    ('plp->hokan_rate','ctx->actor->interpolation_rate'),
                    ('plp->hokan_count','ctx->actor->interpolation_count'),
                    ('plp->frm_no','ctx->actor->frame')]:
        live=live.replace(old,new)
    live=live.replace('plp->mnwP = plp->mnwPb;', 'ctx->actor->motion_bank = ctx->saved_bank;')
    live=live.replace('bhSetMotion(plp, 0, 0, NULL);',
        'int result=player_stand_motion(ctx);\n    if (result) return result;')
    live=live.replace('bhCalcModel(plp);', 'return player_stand_model(ctx);')
    if re.search(r'\b(plp|bhSetMotion|bhCalcModel)\b',live):raise ValueError('Unmapped stand dependency')
    notice='/* AshfordFamily/recvx-decomp '+PIN+'\n'+(UP/'LICENSE').read_text(encoding='utf-8')+'*/\n'
    out=WORKSPACE/'source/build/generated'
    (out/'player_stand_source.inc').write_text(notice+'static '+table[0]+'\n'+live,encoding='utf-8')
    (out/'player_stand_source.patch').write_text(''.join(difflib.unified_diff(body.splitlines(True),live.splitlines(True),fromfile='player.c:bhStandPlayerMotion',tofile='player_stand_source.inc')),encoding='utf-8')
    (out/'player_stand_source.json').write_text(json.dumps({'pin':PIN,'function':'bhStandPlayerMotion',
        'source_sha256':hashlib.sha256(body.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(live.encode()).hexdigest(),
        'PlMtnAct_sha256':hashlib.sha256(table[0].encode()).hexdigest(),
        'owner':'live actor/action/entity, flags/status and EXP_WORK bytes; checked literal-mode0 motion and model services; no rollback'},indent=2)+'\n',encoding='utf-8')


if __name__ == "__main__":
    main()
