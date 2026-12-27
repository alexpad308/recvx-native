"""Generate pinned bhCheckSubPack over the production state owner."""
from project_paths import WORKSPACE
from source_inputs import source_pin


def main():
    import re
    import hashlib
    import json
    import difflib
    from make_pad_source import ROOT, UP, PIN, source, function

    if source_pin()!=PIN:
        raise ValueError('Review subpack source pin')
    original=function(source('src/ps2/veronica/prog/player.c'),'bhCheckSubPack')
    live=original.replace('void bhCheckSubPack()',
        'static void player_subpack_source(unsigned player_id,const uint32_t *event_flags,uint32_t *game_flags)')
    live=live.replace('ply_id = sys->ply_id;', 'ply_id = (int)player_id;')
    live=live.replace('sys->gm_flg','(*game_flags)').replace('bhCkFlg(sys->ev_flg,','player_subpack_flag(event_flags,')
    if re.search(r'\b(sys|bhCkFlg)\b',live):raise ValueError('Unmapped subpack dependency')
    notice='/* AshfordFamily/recvx-decomp '+PIN+'\n'+(UP/'LICENSE').read_text(encoding='utf-8')+'*/\n'
    out=WORKSPACE/'source/build/generated'
    (out/'player_subpack_source.inc').write_text(notice+live,encoding='utf-8')
    (out/'player_subpack_source.patch').write_text(''.join(difflib.unified_diff(original.splitlines(True),live.splitlines(True),fromfile='player.c:bhCheckSubPack',tofile='player_subpack_source.inc')),encoding='utf-8')
    (out/'player_subpack_source.json').write_text(json.dumps({'pin':PIN,'function':'bhCheckSubPack',
        'source_sha256':hashlib.sha256(original.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(live.encode()).hexdigest(),
        'owner':'borrowed event flag words and live SYS game flag; source player3/default no write'},indent=2)+'\n',encoding='utf-8')


if __name__ == "__main__":
    main()
