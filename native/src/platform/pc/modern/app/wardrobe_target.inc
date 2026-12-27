// Called only for live gameplay, outside aim, movie, door and menu input.
// Use the same XZ direction and two-unit item reach as player_interaction.
static unsigned wardrobe_target(const WindowState &state)
{
    if(!sys || state.extra_session || state.playing_title_demo || state.console.open() ||
        (sys->cb_flg&0x4097u) || (sys->player_flags&0x4000004u) ||
        (sys->player_status_flags&0x1010080u) || !(sys->tk_flg&0x80u) || (sys->ts_flg&0x80u) ||
        (sys->state_flags&0x208u) || !(sys->sp_flg&1u))return 0;
    const auto *view=recvx_monitor_draw_view_context();
    if(!view || !view->valid || view->event_camera_active || view->room_case ||
       view->generation!=recvx_monitor_room_generation())return 0;
    const unsigned point=wardrobe::room_point(*view);
    if(!wardrobe::available(point))return 0;
    const bool form=(point==wardrobe::Island && sys->ply_id==0) ||
        (point==wardrobe::Antarctic && (sys->ply_id==0 || sys->ply_id==1));
    const bool locker=point==wardrobe::Locker && sys->ply_id==1;
    // Recheck ownership after the intervening Game scan. Mirror bit 0x100
    // is a draw property and must not suppress an ordinary interaction.
    if((!form && !locker) || recvx_monitor_message_input() || recvx_monitor_pointer_modal() ||
       recvx_monitor_options_active() || recvx_monitor_inventory_ui_active() ||
       recvx_monitor_typewriter_menu() || recvx_monitor_scope_active())return 0;
    const auto *actor=recvx_monitor_player_actor();
    const auto *room=recvx_monitor_room_runtime();
    if(!actor || !room || actor->floor || actor->mode[0]!=1u || actor->mode[1] ||
        actor->mode[2]>13u || actor->mode[2]==12u)return 0;
    const auto &player=room->player_state;
    const float angle=float(unsigned(player.angles[1])&65535u)*(6.283185307179586f/65536.0f);
    const float x=player.position[0],z=player.position[2];
    const float fx=-std::sin(angle),fz=-std::cos(angle);
    if(form) {
        // RM2040 and RM9230 ATR3, the dress form. Leave the music box and closet alone.
        const float dx=45.0f-x,dz=43.0f-z;
        const float reach=std::sqrt(dx*dx+dz*dz);
        return x>=38.0f && x<=48.0f && z>=36.0f && z<=47.0f && reach<=7.6f &&
            dx*fx+dz*fz>reach*0.62f ? point:0u;
    }
    // RM7090, the hanging suit on the open door. Keep the original reach
    // volumes even after collecting the acid rounds or blue herb.
    const float px=x+2.0f*fx,pz=z+2.0f*fz;
    if(px>=26.0f && px<=32.99f && pz>=3.0f && pz<=9.99f)return 0;
    const float hx=x+6.0f*fx,hz=z+6.0f*fz;
    if(hx>=37.0f && hx<=46.99f && hz>=17.0f && hz<=23.99f)return 0;
    const float dx=32.4f-x,dz=10.6f-z;
    const float reach=std::sqrt(dx*dx+dz*dz);
    return x>=29.5f && x<=37.5f && z>=10.0f && z<=16.8f && reach<=6.7f &&
        fx*dx+fz*dz>reach*0.55f ? point:0u;
}
