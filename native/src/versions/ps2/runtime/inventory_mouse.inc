/* Pointer input is sampled in logical PS2 UI coordinates. The original
 * menu owns every command, inventory mutation, sound and transition. */
static unsigned inventory_pointer_choice(MonitorInventoryWork *st)
{
    if(!st->pointer_moved || !recvx_monitor_inventory_ui_active() ||
       (st->subscreenmode&0xbfu)!=8u || (st->testmode!=1u && st->testmode!=4u) ||
       (st->statusflg&0x50u)!=0x10u || (sys->ts_flg&0x200u) ||
       ((sys->pad_on|sys->pad_ps)&0x589fu) || (sys->state_flags&0xa208u)!=0x8208u ||
       !message_runtime.valid || message_runtime.timer || !message_draws.count ||
       message_runtime.selection_count!=2 || message_draws.choice_count!=2 ||
       message_runtime.selection<0 || message_runtime.selection>1)return 0;
    /* Use the previous visible FF04 anchors. Event and GetItem must see
     * the same press, but only bhControlMessage may commit the choice. */
    int selected=st->pointer_click==2 ? 1 : -1;
    if(selected<0)for(unsigned i=0;i<2u;++i) {
        const float dx=st->pointer_x-recvx_monitor_inventory_offset(6u,st->pointer_side)-message_draws.choice_x[i];
        const float dy=st->pointer_y-message_draws.choice_y[i];
        if(dx>=0.0f && dx<92.0f && dy>=-6.0f && dy<26.0f)selected=(int)i;
    }
    if(selected<0)return 0;
    if(selected!=message_runtime.selection)message_runtime.flash=0;
    message_runtime.selection=selected;
    return st->pointer_click ? 0x800u : 0u;
}

static unsigned inventory_pointer_file(const MonitorInventoryWork *st,unsigned click)
{
    if(click!=0x800u)return click;
    if(file_selection_active && fvwork.mode_01==2) {
        if(st->pointer_y<160.0f)return 1u;
        if(st->pointer_y>=320.0f)return 2u;
    } else if(file_view_active || (file_selection_active && fvwork.mode_01==1)) {
        /* Match the visible parts_22b[4] before the broad page-right zone. */
        const RecvxInventoryShutterDraw *exit_draw=&file_parts_frame.parts[3];
        const float x=st->pointer_x-roundf(st->pointer_side*0.625f);
        if(file_view_active && file_page_visible && !ViewCnt && file_gpu_count && file_resource &&
           !(st->statusflg&0x80000u) && file_parts_frame.generation==file_resource_generation &&
           exit_draw->submitted && x>=exit_draw->x && x<exit_draw->x+exit_draw->width &&
           st->pointer_y>=exit_draw->y && st->pointer_y<exit_draw->y+exit_draw->height)return 0x1000u;
        if(st->pointer_x<160.0f)return 4u;
        if(st->pointer_x>=480.0f)return 8u;
    }
    return click;
}

static unsigned inventory_pointer_box(MonitorInventoryWork *st,unsigned click)
{
    const RecvxFilePart *exit_part=&parts_15b[22];
    if(st->testmode==3u && !st->wait)
        return click; /* Selected transfer, including confirmation away from its row. */
    if(st->testmode!=2u || st->number || st->wait || (sys->state_flags&0x200u) ||
       st->ips1!=st->ipsdisp || (unsigned)st->ips1>=monitor_box_capacity() || !click)return 0;
    if(click==0x1000u || inventory_pointer_hit(exit_part,&parts_10[0]))return 0x1000u;
    if(inventory_pointer_hit(&parts_15b[20],&parts_09[18]))return 1u;
    if(inventory_pointer_hit(&parts_15b[21],&parts_09[18]))return 2u;
    /* ItemBox displays the names at +16, the icons at +296. Never
     * recenter on hover, which would scroll under a stationary pointer. */
    const float x=st->pointer_x-cen_pos[10][0]-recvx_monitor_inventory_offset(10u,st->pointer_side);
    if(x<16.0f || x>=380.0f)return click;
    for(unsigned row=1;row<=5u;++row) {
        const RecvxFilePart *part=&parts_20b[row];
        const float y=st->pointer_y-cen_pos[10][1]-part->pos[1];
        if(!(part->atr&0x20u) || part->cen_no!=10u || y<0.0f || y>=38.0f)continue;
        const unsigned capacity=monitor_box_capacity();
        st->ips1=st->ipsdisp=(int16_t)(((unsigned)st->ipsdisp+capacity+row-3u)%capacity);
        return click;
    }
    return click;
}
