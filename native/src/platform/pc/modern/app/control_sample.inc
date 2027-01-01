// Panel ownership is resolved before the gameplay pointer scan.
static bool panel_pointer_owner()
{
    return recvx_monitor_options_active();
}

// The pointer scan may run before or after Pad sampling. Resolve ownership
// from the same bindings in both orders, before hit-testing a click or wheel.
static bool pointer_action_bound(const WindowState &state,unsigned code)
{
    using A=RecvxControl;
    const auto &config=state.keyboard;
    if(!config.enabled || !code || panel_pointer_owner())return false;
    const auto &rows=config.controls[config.shoulder_view?1:0];
    const auto bound=[&](A action) {
        for(unsigned vk:rows[unsigned(action)])if(vk==code)return true;
        return false;
    };
    if(bound(A::Cancel) || bound(A::MenuUp) || bound(A::MenuDown) ||
        bound(A::MenuLeft) || bound(A::MenuRight))return true;
    if(recvx_monitor_map_frame() && !recvx_monitor_options_active())
        return bound(A::MapChange) || bound(A::Map) || bound(A::MapIn) || bound(A::MapOut);
    if(bound(A::Confirm))return true;
    if(recvx_monitor_inventory_ui_active() && !recvx_monitor_options_active()) {
        if(bound(A::Inventory) || bound(A::Map))return true;
        const int context=recvx_monitor_inventory_controls();
        if(context==RECVX_INVENTORY_INSPECT)return bound(A::InspectIn) || bound(A::InspectOut);
        if(context==RECVX_INVENTORY_BOX)return bound(A::BoxPrev) || bound(A::BoxNext);
    }
    return bound(A::Prev) || bound(A::Next);
}

// Owned by the window's 30 Hz sample. Never poll a device a second time.
// Translate to one representative bit of the selected PS2 table only after
// resolving the gameplay/menu context and consuming any aim chords.
static bool sample_controls(WindowState &state,const bool (&keys)[256],uint8_t (&packet)[32],
    int &connected,RecvxPhysicalPad physical,bool shoulder,bool gameplay,bool start_only,int *map_pressure,
    bool *lamp,bool lamp_active,unsigned *movie_buttons,bool cards)
{
    using A=RecvxControl;
    auto &memory=state.controls;
    const auto &config=state.keyboard;
    const bool inventory=gameplay && !map_pressure && !recvx_monitor_options_active() &&
        recvx_monitor_inventory_ui_active();
    memory.map_steps=0;
    const bool menu=!gameplay || inventory || map_pressure || recvx_monitor_options_active() ||
        recvx_monitor_pointer_modal() || recvx_monitor_message_input() ||
        recvx_monitor_typewriter_menu() || recvx_monitor_ranking_frame(nullptr);
    const bool movie=movie_buttons!=nullptr
#ifdef RECVX_MOVIE_DECODER
        || (gameplay && !menu && recvx_movie_runtime_active(nullptr))
#endif
        ;
    const bool cinematic_callback=gameplay && !movie && !inventory && !map_pressure &&
        !recvx_monitor_options_active() && recvx_monitor_cinematic_input();
    const auto *input_room=cinematic_callback ? recvx_monitor_room_runtime() : nullptr;
    /* Event callbacks can outlive their camera. Read the live room owner so
     * input follows the camera handoff on the next sampled frame. */
    const bool cinematic_modal=cinematic_callback && (!input_room || input_room->event_camera_active ||
        !recvx_monitor_player_control_available());
    const bool door=gameplay && recvx_monitor_door_active();
    const bool modal=menu || cinematic_modal || movie || door || start_only;
    if(!gameplay || start_only)shoulder=config.shoulder_view;
    const unsigned profile=shoulder?1u:0u;
    const auto &kb=config.controls[profile],&pad=config.controls[profile+2];
    state.prompts.layout(shoulder,state.playing_title_demo);
    const bool keyboard=config.enabled;
    const bool has_pad=connected!=0;
    memory.pad_connected=has_pad;
    // A direct replacement can leave has_pad true. Do not commit a quick
    // weapon on the old D-pad's apparent release, or disturb keyboard holds.
    if(physical.handoff && state.quick.pad_hold && state.quick.held)state.quick.cancel();
    if(!connected)recvx_xinput_packet(XINPUT_GAMEPAD{},packet);
    if(keyboard)connected=1;
    // The legacy controller packet is also used by isolated source callers.
    // This path rebuilds its four axes from the current action layout only.
    packet[4]=packet[5]=packet[6]=packet[7]=128;
    const int notches=memory.wheel/WHEEL_DELTA;
    memory.wheel%=WHEEL_DELTA;
    bool held[258]={};
    for(unsigned vk=1;vk<256;++vk)held[vk]=keyboard && keys[vk];
    if(gameplay && config.terminal_keyboard && recvx_monitor_terminal_open()) {
        // A held movement key from the preceding scene is not a cursor key.
        for(unsigned vk='A';vk<='Z';++vk)held[vk]=false;
        for(unsigned vk='0';vk<='9';++vk)held[vk]=false;
        for(unsigned vk=VK_NUMPAD0;vk<=VK_NUMPAD9;++vk)held[vk]=false;
        held[VK_RETURN]=held[VK_BACK]=held[VK_ESCAPE]=false;
    }
    held[recvx_wheel_up]=keyboard && notches>0;
    held[recvx_wheel_down]=keyboard && notches<0;
    const bool panel=menu && !start_only && !movie && panel_pointer_owner();
    if(panel) {
        // Retain physical buttons for the release quarantine on exit.
        // A click may close a panel before the next mouse-up arrives.
        held[recvx_wheel_up]=held[recvx_wheel_down]=false;
        memory.wheel=0;
    }
    const unsigned context_id=start_only?1u:movie?2u:door?3u:map_pressure?4u:inventory?5u:
        menu?6u:cinematic_modal?7u:recvx_monitor_scope_active()?8u:0u;
    if(memory.context!=context_id) {
        memory.context=context_id;
        memory.wheel=0;
    }
    if(memory.menu!=modal) {
        // Preserve movement levels. Fire additionally requires an
        // uninterrupted trigger hold on the same live weapon.
        if(modal) {
            // Take this snapshot once, at the gameplay-to-modal boundary.
            // Updating it on every modal frame would allow a new hold made
            // inside the menu to turn into fire when the menu closes.
            for(unsigned j=1;j<256;++j)
                memory.pre_menu_key[j]=memory.held[j] && held[j];
            for(unsigned j=1;j<=148;++j)
                memory.pre_menu_pad[j]=memory.previous.pressure[j] && physical.pressure[j];
        }
        for(unsigned j=1;j<256;++j)if(memory.held[j] && held[j])memory.claimed[j]=true;
        for(unsigned j=1;j<=148;++j)
            if(memory.previous.pressure[j] && physical.pressure[j])memory.blocked.pressure[j]=1;
        memory.menu=modal;
        memory.wheel=0;
    }
    for(unsigned j=1;j<=148;++j)if(!physical.pressure[j]) {
        memory.blocked.pressure[j]=0;
        memory.pre_menu_pad[j]=false;
        memory.run_used_pad[j]=false;
    }
    for(unsigned j=1;j<256;++j)if(!held[j] || state.key_pressed[j]) {
        memory.pre_menu_key[j]=false;
        memory.run_used_key[j]=false;
    }
    for(unsigned j=1;j<258;++j)
        if(j>=256 || !held[j] || state.key_pressed[j])memory.claimed[j]=false;
    if(panel) {
        for(unsigned vk:{unsigned(VK_LBUTTON),unsigned(VK_RBUTTON)})if(held[vk]) {
            memory.claimed[vk]=true;
            if(!memory.pre_menu_key[vk])memory.run_used_key[vk]=true;
        }
    }
    // XInput and Sony expose a trigger both as an axis and a button.
    const auto mark_pad=[](auto &flags,unsigned code) {
        flags[code]=true;
        if(code==7 || code==139)flags[7]=flags[139]=true;
        if(code==8 || code==141)flags[8]=flags[141]=true;
    };
    const auto remember=[&]() {
        memory.previous=physical;
        for(unsigned j=1;j<256;++j)memory.held[j]=held[j] && state.key_down[j];
    };
    if(modal || state.binding_capture)memory.fire={};
    if(state.binding_capture) {
        if(state.capture_pad && has_pad) {
            unsigned pressed=0;
            for(unsigned j=1;j<=132;++j)if(physical.pressure[j]) {pressed=j;break;}
            if(!pressed)state.capture_ready=true;
            if(!pressed && state.capture_ready) {
                // Learn a new axis excursion, not a resting one-sided trigger.
                for(unsigned j=133;j<=148;++j)if(physical.pressure[j]>=192 &&
                    memory.previous.pressure[j]<192) {pressed=j;break;}
            }
            if(pressed && state.capture_ready && !state.captured_pad) {
                state.captured_pad=pressed;
            }
        }
        // Quarantine the key that opened the editor and any extra held buttons.
        for(unsigned j=1;j<=148;++j)if(physical.pressure[j]) {
            mark_pad(memory.blocked.pressure,j);
            mark_pad(memory.run_used_pad,j);
        }
        for(unsigned j=1;j<256;++j)if(held[j])memory.claimed[j]=memory.run_used_key[j]=true;
        remember();
        recvx_xinput_packet(XINPUT_GAMEPAD{},packet);
        return true;
    }
    unsigned pad_mask=0,key_mask=0;
    bool pad_edge=false,key_edge=false;
    const auto continuous_action=[](A action) {
        // These actions are sampled as held levels by gameplay. A menu may
        // quarantine their edge, but it must not discard a level still held
        // when gameplay resumes. Confirm and one-shot actions stay guarded.
        switch(action) {
        case A::Aim: case A::Interact: case A::Run:
        case A::Forward: case A::Back: case A::Left: case A::Right:
        case A::MoveUp: case A::MoveDown: case A::MoveLeft: case A::MoveRight:
        case A::AimUp: case A::AimDown: case A::LookUp: case A::LookDown:
        case A::LookLeft: case A::LookRight: case A::ZoomIn: case A::ZoomOut:
            return true;
        default:return false;
        }
    };
    auto &quick=state.quick;
    const bool shoulder_control=gameplay && !modal && shoulder && !state.playing_title_demo &&
        !state.exit_modal && !state.console.open() && !recvx_monitor_terminal_open();
    const bool shortcut=shoulder_control && config.quick_weapons && !recvx_monitor_scope_active();
    bool reserve_pov=false;
    // Rx+ and Ry+ normally alias triggers. A generic DirectInput pad can
    // explicitly assign these centered axes to a stick instead.
    const auto centered_trigger_axis=[&](unsigned code) {
        if(recvx_input_pad_family(config.controller)!=RecvxInputDevice::DirectInput)return false;
        for(const auto &axis:config.controller.axes) {
            if(code==139u ? (axis=="rx" || axis=="-rx") : (axis=="ry" || axis=="-ry"))return true;
        }
        return false;
    };
    // A gameplay dialog may consume a button edge, but the same physical
    // hold must reach movement after control returns. Keep host UI,
    // binding capture, pointer clicks and quick editing quarantined.
    const bool resume_run=gameplay && !movie && !start_only && !state.binding_capture &&
        (door || inventory || map_pressure || (cinematic_callback && !menu) ||
         (menu && !recvx_monitor_options_active() && recvx_monitor_run_dialog()));
    // Only accepted bindings can continue a hold. A latched tap or a
    // release and re-press between two samples is not continuous.
    bool aim_continued=false,fire_continued=false;
    const auto note_hold=[&](A action) {
        if(action==A::Aim)aim_continued=true;
        if(action==A::Fire)fire_continued=true;
    };
    const auto read=[&](A action,unsigned mask=0u,bool press=false,bool consume=false,int *travel=nullptr,
                        bool invert_stick=false) {
        // Preserve held levels across modal input. Edge actions remain
        // quarantined so closing a menu cannot synthesize a fresh command.
        const bool continuous=!modal && !press && continuous_action(action);
        // Keep the original packet quarantine for the shared Run/Cancel
        // bit. The movement owner also gets the current physical level,
        // even if the hold started during a door or a menu transition.
        const bool needs_prior_hold=action==A::Interact || (!shoulder && action==A::Run);
        int strength=0;
        for(unsigned code:pad[unsigned(action)]) {
            if(reserve_pov && code>=129 && code<=132)continue;
            if(!code)continue;
            if(action==A::Run && physical.pressure[code] && !memory.run_used_pad[code]) {
                memory.run_held=true;
                if(!memory.previous.pressure[code] && !memory.blocked.pressure[code])memory.run_pressed=true;
            }
            if(memory.blocked.pressure[code] &&
               (!continuous || (needs_prior_hold && !memory.pre_menu_pad[code])))continue;
            if(travel && code>=133 && ((code!=139 && code!=141) ||
               (invert_stick && centered_trigger_axis(code)))) {
                *travel=(std::max)(*travel,int(physical.travel[code-133]));
                continue;
            }
            if(!physical.pressure[code])continue;
            const bool edge=!memory.previous.pressure[code];
            if(press && !edge)continue;
            if(consume)mark_pad(memory.blocked.pressure,code);
            if((modal || consume) && !(resume_run && (modal || action==A::Skip)))
                mark_pad(memory.run_used_pad,code);
            if(mask && !edge && !physical.handoff)note_hold(action);
            pad_edge|=edge;
            pad_mask|=mask;
            strength=(std::max)(strength,int(physical.pressure[code]));
        }
        for(unsigned vk:kb[unsigned(action)]) {
            if(!vk || !held[vk])continue;
            // A missing previous sample after focus loss is not a new turn.
            const bool pressed=vk>=256 || state.key_pressed[vk];
            const bool edge=pressed || (!memory.held[vk] && action!=A::QuickTurn);
            if(action==A::Run && (vk>=256 || !memory.run_used_key[vk])) {
                memory.run_held=true;
                if(pressed && !memory.claimed[vk])memory.run_pressed=true;
            }
            if(memory.claimed[vk] &&
               (!continuous || (needs_prior_hold && (vk>=256 || !memory.pre_menu_key[vk]))))continue;
            if(press && !edge)continue;
            if(shoulder && cinematic_callback && action==A::Skip) {
                const auto &confirm=kb[unsigned(A::Confirm)];
                if(std::find(confirm.begin(),confirm.end(),vk)!=confirm.end() &&
                   recvx_monitor_event_confirm_wait())continue;
            }
            if((modal || consume) && vk<256 && !(resume_run && (modal || action==A::Skip)))
                memory.run_used_key[vk]=true;
            if(consume) {
                memory.claimed[vk]=true;
                if(movie_buttons && vk<256) {
                    state.key_blocked[vk]=state.key_down[vk];
                    state.key_pressed[vk]=false;
                }
            }
#ifndef RECVX_DISTRIBUTION
            if(edge && mask && shoulder && gameplay && !movie && !recvx_monitor_terminal_open() &&
               (action==A::Confirm || action==A::Skip || action==A::Interact)) {
                const auto &slots=kb[unsigned(action)];
                const auto *events=recvx_monitor_event_runtime();
                const auto *msg=events && recvx_monitor_message_input()?events->message:nullptr;
                fprintf(stderr,"Native modern input: action=%s slot=%u mask=0x%04x context=%u "
                    "cine=%u generation=%llu tick=%u message=%d timer=%d\n",
                    recvx_controls[unsigned(action)].name,
                    unsigned(std::find(slots.begin(),slots.end(),vk)-slots.begin())+1u,
                    mask,context_id,unsigned(cinematic_callback),
                    static_cast<unsigned long long>(recvx_monitor_room_generation()),
                    events?events->timer:0u,msg && msg->valid && msg->index?int(msg->index-1u):-1,
                    msg && msg->valid?msg->timer:-1);
            }
#endif
            if(mask && vk<256 && !edge && state.key_down[vk])note_hold(action);
            key_edge|=edge;
            key_mask|=mask;
            strength=(std::max)(strength,vk>=256?512*std::abs(notches):255);
        }
        return strength;
    };
    const auto bit=[](unsigned action) {
        const unsigned mask=recvx_game_pad_action_mask(action);
        return mask & (0u-mask);
    };
    const auto axis_pair=[&](A minus,A plus,unsigned lane,unsigned low,unsigned high,bool invert=false) {
        int negative=0,positive=0;
        const int down=read(minus,low,false,false,&negative,invert);
        const int up=read(plus,high,false,false,&positive,invert);
        // Only swap analog travel. Digital bindings keep their action and PS2 mask.
        if(invert)std::swap(negative,positive);
        if(!low && down)negative=128;
        if(!high && up)positive=127;
        if(panel && low && high) {
            // Feed the same Pad.Rept path as the D-pad. Keep diagonals
            // from changing a value during a deliberate vertical scroll.
            if(negative-positive>=64)pad_mask|=low;
            if(positive-negative>=64)pad_mask|=high;
            packet[lane]=128;
        } else packet[lane]=uint8_t(std::clamp(128+positive-negative,0,255));
    };
    const auto directions=[&](bool ui,bool vertical) {
        const bool modern_move=shoulder && !ui;
        if(vertical)axis_pair(ui?A::MenuUp:A::Forward,ui?A::MenuDown:A::Back,7,0x1000,0x4000,
                              modern_move && config.stick_move_invert_y);
        axis_pair(ui?A::MenuLeft:A::Left,ui?A::MenuRight:A::Right,6,0x8000,0x2000,
                  modern_move && config.stick_move_invert_x);
    };
    bool quick_modal=false;
    RecvxQuickBag live{};
    const auto *hud=shortcut?recvx_monitor_draw_view_context():nullptr;
    if(hud && hud->shoulder_hud && !hud->event_camera_active && hud->shoulder_hp>0 &&
       recvx_monitor_quick_bag(&live)) {
        quick.refresh(live);
        reserve_pov=true;
        const bool modified=(GetKeyState(VK_CONTROL)&0x8000) || (GetKeyState(VK_MENU)&0x8000) ||
            (GetKeyState(VK_SHIFT)&0x8000) || (GetKeyState(VK_LWIN)&0x8000) || (GetKeyState(VK_RWIN)&0x8000);
        unsigned digits=0,directions_down=0,edges=0;
        for(unsigned j=0;j<4;++j) {
            const unsigned code=129+j,vk='1'+j;
            if(has_pad && physical.pressure[code]) {
                directions_down|=1u<<j;
                if(!memory.previous.pressure[code] && !memory.blocked.pressure[code]) {
                    edges|=1u<<j;pad_edge=true;
                }
            }
            bool bound=false;
            for(unsigned reset_key:config.soft_reset)if(reset_key==vk)bound=true;
            for(const auto &row:kb)for(unsigned mapped:row)if(mapped==vk)bound=true;
            if(keyboard && !bound && !modified && !(state.quick_modified&(1u<<j)) && !state.key_blocked[vk] &&
               !state.state_key_consumed[vk] && native_host_action(state,vk)==native_host_count) {
                if(state.key_down[vk])digits|=1u<<j;
                if(state.key_pressed[vk]) {edges|=1u<<j;key_edge=true;}
                held[vk]=false;
            }
        }
        quick_modal=quick.editing();
        const unsigned down=digits|directions_down;
        const bool conflict=(digits && directions_down) || (edges && (edges&(edges-1))) ||
            (down && (down&(down-1))) || (!has_pad && quick.pad_hold && quick.held);
        if(quick_modal) {
            const bool ok=read(A::Confirm,0,true,true)!=0;
            const bool back=read(A::Cancel,0,true,true)!=0;
            int step=int(read(A::Next,0,true,true)!=0);
            step-=int(read(A::Prev,0,true,true)!=0);
            // 操作页按槽位直接移动，登记页则用同一组按键浏览背包。
            unsigned direction=0;
            // 同一次采样可以同时收到源槽松开和目标槽按下。
            if(!down || (edges && !conflict))quick.locked=false;
            if(!quick.locked && !conflict)for(unsigned j=0;j<4;++j)if(edges==(1u<<j))direction=j+1;
            if(direction)quick.locked=true;
            if(!step) {
                step=int(read(A::MenuRight,0,true,true)!=0);
                step-=int(read(A::MenuLeft,0,true,true)!=0);
            }
            if(quick.panel==QuickWeapons::Panel::Register && direction)step=direction==1 || direction==4?-1:1;
            quick.edit(direction,ok,back,step);
        } else {
            const bool blocked=conflict || (modified && !directions_down) || hud->shoulder_aim ||
                recvx_monitor_quick_busy() ||
                read(A::Aim) || read(A::Fire) || read(A::Interact) || read(A::Reload) ||
                read(A::Inventory) || read(A::Map) || read(A::Options);
            quick.sample(down,edges,directions_down!=0,blocked);
            quick_modal=quick.editing();
        }
    } else quick.hide();
    memory.aiming=false;
    if(quick_modal || (gameplay && !modal && recvx_monitor_quick_busy())) {
        memory.fire={};
        // 隔离仍按住的按键直到松开，避免编辑操作传给角色或背包。
        for(unsigned j=1;j<=148;++j)if(physical.pressure[j]) {
            mark_pad(memory.blocked.pressure,j);memory.pre_menu_pad[j]=false;
        }
        for(unsigned j=1;j<256;++j)if(held[j]) {
            memory.claimed[j]=true;memory.pre_menu_key[j]=false;
        }
        state.menu_mouse={};state.shoulder_mouse={};
        recvx_monitor_weapon_input(0,0,0,0,0,0);
        recvx_xinput_packet(XINPUT_GAMEPAD{},packet);
    } else if(start_only) {
        read(state.playing_title_demo?A::DemoExit:A::TitleStart,0x800u,true,true);
    } else if(movie) {
        read(A::Skip,0x100u,true,true);
        if(cards) {
            for(const auto action:{A::Confirm,A::Cancel,A::TitleStart,A::Interact,A::Fire,A::Options})
                read(action,0x100u,true,true);
        }
        if(movie_buttons)*movie_buttons=pad_mask|key_mask;
        recvx_xinput_packet(XINPUT_GAMEPAD{},packet);
    } else if(door) {
        // A fresh edge after departure. The original task still decides
        // whether manual, full or automatic playback applies.
        read(A::DoorSkip,bit(16),true,true);
    } else if(menu || cinematic_modal) {
        if(cinematic_callback && !recvx_monitor_message_input() && !recvx_monitor_pointer_modal())
            read(A::Skip,bit(16),true,true);
        directions(true,true);
        if(panel && ((pad_mask|key_mask)&0x5000u)) {
            pad_mask&=~0xa000u;
            key_mask&=~0xa000u;
        }
        const unsigned ok=bit(11),back=bit(12);
        read(map_pressure?A::MapChange:A::Confirm,ok?ok:0x40u);
        if(!shoulder && !map_pressure && !panel && recvx_monitor_message_input()) {
            for(unsigned vk:{unsigned(VK_RETURN),unsigned(VK_SPACE)}) {
                if(!held[vk] || memory.claimed[vk] || (memory.held[vk] && !state.key_pressed[vk]))continue;
                key_mask|=ok?ok:0x40u;
                key_edge=true;
                memory.claimed[vk]=true;
                if(!resume_run)memory.run_used_key[vk]=true;
            }
        }
        read(A::Cancel,back?back:0x20u);
        if(map_pressure) {
            const int in=read(A::MapIn),out=read(A::MapOut);
            // The map treats wheel detents and trigger pressure differently.
            memory.map_steps=(in>=512?in/512:0)-(out>=512?out/512:0);
            *map_pressure=(in>=512 || out>=512)?0:in-out;
            read(A::Map,bit(13));
        } else {
            const int context=inventory?recvx_monitor_inventory_controls():RECVX_INVENTORY_TABS;
            if(context==RECVX_INVENTORY_INSPECT) {
                read(A::InspectIn,4u);read(A::InspectOut,8u);
            } else if(context==RECVX_INVENTORY_BOX) {
                read(A::BoxPrev,4u);read(A::BoxNext,8u);
            } else if(!cinematic_callback) {
                read(A::Prev,4u);read(A::Next,8u);
            }
            if(inventory) {
                read(A::Inventory,bit(14));read(A::Map,bit(13));
            }
        }
    } else {
        if(cinematic_callback && !cinematic_modal)read(A::Skip,bit(16),true,true);
        const unsigned weapon=recvx_monitor_aim_weapon();
        const bool aiming=read(A::Aim,bit(4))!=0;
        const bool scoped=recvx_monitor_scope_active()!=0;
        const bool rifle=weapon==13u;
        memory.aiming=aiming;
        bool swap=false,mode=false,scope=false;
        int zoom=0;
        if(aiming && weapon) {
            if(weapon==5u || weapon==10u || weapon==19u)mode=read(A::FireMode,0,true,true)!=0;
            if(shoulder && rifle)scope=read(A::Scope,0,true,true)!=0;
            if(shoulder && !scoped)swap=read(A::Swap,0,true,true)!=0;
            if(scoped) {
                const int in=read(A::ZoomIn),out=read(A::ZoomOut);
                zoom=(in>=512?in:in?160:0)-(out>=512?out:out?160:0);
            } else if(!rifle && weapon!=18u)read(A::Target,bit(7));
        }
        const bool reload=weapon && read(A::Reload,0,true,true);
        if(lamp && lamp_active)*lamp=read(A::Light,0,true,true)!=0;
        const auto room=recvx_monitor_room_generation();
        const unsigned trigger=weapon?weapon:recvx_monitor_raise_weapon();
        const auto prior=memory.fire;
        memory.fire={};
        if(aiming) {
            const bool same_room=room && prior.room==room;
            const bool same_hold=trigger && same_room && prior.weapon==trigger &&
                (!prior.interrupted || aim_continued);
            // Preserve the physical Pad level for struggle actions. Only
            // a live trigger may start a hold or resume ordinary firing.
            const bool fire=read(A::Fire,bit(8),trigger && !same_hold)!=0;
            if(fire && trigger && room)memory.fire={trigger,room,false};
            else if(!trigger && same_room && aim_continued && fire_continued &&
                    recvx_monitor_damage_fire_hold(prior.weapon,prior.interrupted))
                memory.fire={prior.weapon,room,true};
            if(!shoulder && !scoped)axis_pair(A::AimUp,A::AimDown,7,0x1000,0x4000);
        } else {
            const unsigned target=scoped?0u:wardrobe_target(state);
            if(!target)read(A::Interact,bit(9));
            else if(read(A::Interact,0u,true,true))state.wardrobe_request=target;
            read(A::Run,bit(10));
        }
        if(!scoped)directions(false,shoulder || !aiming);
        else if(!shoulder) {
            // D-pad zoom owns the vertical pair in scope. Keep left-stick aim.
            directions(false,false);
            if(!zoom)axis_pair(A::AimUp,A::AimDown,7,0x1000,0x4000);
        }
        if(!shoulder && !aiming && !scoped && !state.playing_title_demo) {
            // Keep digital tank inputs on the original lanes. Classic
            // free movement uses the spare pair on this same pad sample.
            axis_pair(A::MoveLeft,A::MoveRight,4,0,0,config.stick_move_invert_x);
            axis_pair(A::MoveUp,A::MoveDown,5,0,0,config.stick_move_invert_y);
        } else if(!shoulder && aiming) {
            // Keep analog horizontal aim with the factory split stick.
            int left=0,right=0;
            read(A::MoveLeft,0,false,false,&left);
            read(A::MoveRight,0,false,false,&right);
            if(left || right)packet[6]=uint8_t(std::clamp(128+right-left,0,255));
        }
        if(shoulder) {
            axis_pair(A::LookLeft,A::LookRight,4,0,0,config.stick_look_invert_x);
            axis_pair(A::LookUp,A::LookDown,5,0,0,config.stick_look_invert_y);
        }
        read(A::Inventory,bit(14));read(A::Map,bit(13));read(A::Options,bit(15));
        if(state.history.shortcut && config.modern_saves && !state.extra_session &&
           !state.playing_title_demo && recvx_monitor_player_control_available()) {
            // Project the normal Options edge through the current Pad layout.
            key_mask|=bit(15);
            key_edge=true;
            state.history.opening=true;
            state.history.shortcut=false;
        }
        const bool turn=!shoulder && !aiming && read(A::QuickTurn,0,true);
        recvx_monitor_weapon_input(mode?weapon:0u,swap,reload,scope,zoom,turn);
    }
    // 复用本次有效操作，包含持续移动和瞄准。手柄已应用配置死区，空闲中心可能为 127 或 128。
    if(shoulder_control) {
        bool active=pad_mask || key_mask || pad_edge || key_edge;
        for(unsigned lane=4;lane<8;++lane)active|=packet[lane]<127 || packet[lane]>128;
        if(active)state.status_fade.show(GetTickCount64(),true);
    }
    remember();
    if((key_mask&0x5000u)==0x5000u)key_mask&=~0x5000u;
    if((key_mask&0xa000u)==0xa000u)key_mask&=~0xa000u;
    const auto publish=[&](unsigned mask) {
        packet[2]=uint8_t(~(mask>>8));packet[3]=uint8_t(~mask);
        constexpr unsigned pressure[]={0x2000,0x8000,0x1000,0x4000,0x10,0x20,0x40,0x80,4,1,8,2};
        for(unsigned j=0;j<12;++j)packet[8+j]=(mask&pressure[j])?255:0;
    };
    publish(pad_mask);
    recvx_controller_observe(packet,int(has_pad),pad_edge && !pad_mask?1:0);
    if(key_edge)recvx_input_menu_keyboard();
    recvx_input_keyboard_activity(key_mask);
    memory.keyboard_actions=key_mask;
    publish(pad_mask|key_mask);
    return true;
}
