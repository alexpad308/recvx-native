/* Options is a local practice tool. Do not run pickup scripts, change event
 * progression or write another character's inventory/box. */
static int bag_catalog_key(unsigned key)
{
    /* ItemSet has ten 7-cell rows on each page. The last valid remaps
     * are 142..145. 149/158/159 are names, 152..155 are recipe selectors. */
    switch(key) {
    case RECVX_AXE_TYPE:case 0x8048u:
    case 0x1006u:case 0x2006u:case 0x4006u:case 0x2007u:
    /* Infinite presets from AllItemInit, ExtraGameItemInit and GetItem. */
    case 0x801u:case 0x802u:case 0x80bu:case 0x80cu:case 0x80eu:
    case 0x80fu:case 0x810u:case 0x811u:case 0x81fu:case 0x820u:
    case 0x821u:case 0x822u:case 0x825u:case 0x2807u:return 1;
    }
    return (key>=1u && key<=133u) || key==136u || key==138u ||
           (key>=142u && key<=145u);
}

unsigned recvx_bag_limit(unsigned key,unsigned mode)
{
    if(!bag_catalog_key(key) || mode>3u || (key&0x800u))return 0;
    const unsigned id=key&255u;
    if(id==8u || id==19u || id==33u)return 0;
    if(id==120u)return 4u; /* Combi_05 indexes dbwtbl[][count-1]. */
    if(id==6u || id==7u)return 999u; /* Combi_01 / Combi_02 */
    if(recvx_source_inventory_item_types[id]&0x200u)return 999u;
    const unsigned pickup=recvx_source_getbulletmax[id][mode]&65535u;
    const unsigned maximum=recvx_source_inventory_item_max[id];
    return pickup>maximum?pickup:maximum;
}

unsigned recvx_bag_default(unsigned key,unsigned mode)
{
    if(!bag_catalog_key(key) || mode>3u)return 0;
    const unsigned id=key&255u;
    /* A recipe variant is stored on the base weapon, never as an item id. */
    unsigned row=id;
    if(key==0x1006u)row=152u;
    if(key==0x2006u)row=153u;
    if(key==0x4006u)row=154u;
    if(key==0x2007u)row=155u;
    unsigned amount=recvx_source_getbulletmax[row][mode]&65535u;
    if(!amount)amount=recvx_source_inventory_item_max[row];
    if(key==0x80bu || key==0x81fu)amount=1u;
    if(key==8u)amount=1u; /* The axe keeps GetItem's zero low word. */
    return (key<<16)|amount;
}

static int bag_layout(const uint32_t *words,unsigned capacity,uint8_t *weapon)
{
    if(words[0]>=12u)return 0;
    unsigned used=0;
    for(unsigned i=1;i<12u;++i) {
        const unsigned id=(words[i]>>16)&255u;
        if(!words[i])continue;
        if(!bag_catalog_key(id))return 0;
        const unsigned span=(recvx_source_inventory_item_types[id]&0x100u)?2u:1u;
        if(i==1u) {
            if(span!=1u)return 0;
        } else {
            used+=span;
            if(used>capacity || i>=capacity+2u)return 0;
        }
    }
    *weapon=0;
    return !words[0] || recvx_inventory_weapon_number(words[words[0]],0,weapon)==RECVX_INVENTORY_NAVIGATION_OK;
}

int recvx_monitor_bag_snapshot(RecvxBagSnapshot *bag)
{
    /* In-game ADV borrows the inventory backup for room textures. Only
     * this read is legal during that borrow, never a shortcut or commit. */
    if(!bag || !monitor_bag_owner() ||
       (inventory_active && !(options_active && options_work.AppMode && options_room_save &&
          options_generation==room_resource_generation)) || merc_title_session ||
       merc_route.game.phase==RECVX_MERC_ACTIVE || merc_route.game.phase==RECVX_MERC_LOADING ||
       (sys->gm_mode==3 && (battle_view<0 || sys->stg_no!=5 || sys->rom_no==50)) ||
       room_runtime.event_camera_active || door_room_load_pending || sys->door_demo_mode==1u ||
       quick_generation || (sys->cb_flg&0x95u) || player_hp<=0)return 0;
    memset(bag,0,sizeof(*bag));
    bag->generation=room_resource_generation;
    bag->appearance=player_appearance_revision;
    bag->mode=(unsigned)sys->gm_mode;
    bag->hard=sys->hard_story!=0;
    bag->actor=(unsigned char)sys->ply_id;
    bag->costume=(unsigned char)sys->costume;
    bag->capacity=(sys->gm_flg&0x8000000u)?10u:8u;
    memcpy(bag->words,inventory_work.pip,sizeof(bag->words));
    uint8_t weapon=0;
    if(!bag_layout(bag->words,bag->capacity,&weapon) || weapon!=(uint8_t)player_weapon)return 0;
    bag->weapon=weapon;
    return 1;
}

/* Existing items can carry source-only flags/amounts. Match each original
 * word at most once after sorting, without allowing new flags via the draft. */
static int bag_changes_valid(const RecvxBagSnapshot *live,const uint32_t *draft)
{
    unsigned matched=0;
    for(unsigned i=1;i<12u;++i) {
        const unsigned word=draft[i];
        if(!word)continue;
        const unsigned slot_id=(word>>16)&255u;
        if(i==1u && word!=live->words[1] && slot_id!=50u && slot_id!=55u && slot_id!=138u)return 0;
        if(i!=1u && slot_id==55u && live->words[i]!=word)return 0;
        unsigned j=1;
        for(;j<12u;++j)if(!(matched&(1u<<j)) && live->words[j]==word)break;
        if(j<12u) {
            matched|=1u<<j;
            continue;
        }
        const unsigned key=word>>16,id=key&255u,amount=word&65535u;
        if(!bag_catalog_key(key))return 0;
        const unsigned limit=recvx_bag_limit(key,live->mode);
        if(!limit) {
            if(word!=recvx_bag_default(key,live->mode))return 0;
        } else if(amount>limit ||
                  (!amount && !(recvx_source_inventory_item_types[id]&1u) && id!=82u))return 0;
    }
    return 1;
}

int recvx_monitor_bag_apply(const RecvxBagSnapshot *expected,const uint32_t draft[12])
{
    RecvxBagSnapshot live;
    if(!expected || !draft || inventory_active || !recvx_monitor_bag_snapshot(&live) ||
       memcmp(expected,&live,sizeof(live)) || !memcmp(draft,live.words,sizeof(live.words)) ||
       monitor_teleport.state==2u || monitor_teleport.state==3u || options_active ||
       item_box_resume.active || typewriter_active || recvx_monitor_map_frame() ||
       player_action_work.door_pending || door_arena_request.valid ||
       recvx_monitor_gameover_draw() || recvx_monitor_ranking_frame(NULL))return 0;
    if(!recvx_monitor_room_frame_ready() || !monitor_bag_control())return 2;
    uint8_t next_weapon=0;
    uint32_t sorted[12];
    unsigned boundary=0;
    if(!bag_layout(draft,live.capacity,&next_weapon) || !bag_changes_valid(&live,draft) ||
       recvx_ps2_us_inventory_sort(draft,12u,0,sorted,&boundary) ||
       memcmp(sorted,draft,sizeof(sorted)) ||
       (next_weapon==1u && room_runtime.light_count<2u))return 0;

    const unsigned old=live.words[0],next=sorted[0];
    const unsigned previous_key=old?live.words[old]>>16:0u;
    const unsigned next_key=next?sorted[next]>>16:0u;
    const int change=previous_key!=next_key;
    /* Re-select the old slot before removing it. For a replacement, clear
     * the old index before WeaponSet so equal-number weapons (axe/knife,
     * Glock/EX) never take the toggle-off branch. Publish at most one read. */
    if(change && !next && monitor_bag_weapon(old)<0)return -1;
    memcpy(inventory_work.pip+1,sorted+1,sizeof(sorted)-sizeof(sorted[0]));
    inventory_work.sakai=(uint16_t)boundary;
    inventory_work.pip[0]=change?0u:next;
    if(change && next && monitor_bag_weapon(next)<0)return -1;
    if(inventory_work.pip[0]!=next || (uint8_t)player_weapon!=next_weapon) {
        monitor_failure="inventory.editor.WeaponSet retained source prefix";
        return -1;
    }
    monitor_travel_practice=1;
    fprintf(stderr,"Inventory edited: boundary=inventory.editor caller=Options room=%d/%d frame=%d "
        "generation=%llu actor=%u equipped=%u->%u weapon=%u->%u capacity=%u records=disabled\n",
        sys->stg_no,sys->rom_no,(int)sys->eor_ct,(unsigned long long)live.generation,
        live.actor,old,next,live.weapon,(unsigned)next_weapon,live.capacity);
    return 1;
}
