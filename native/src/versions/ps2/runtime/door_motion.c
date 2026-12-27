#include "versions/ps2/runtime/door_motion.h"
#include <limits.h>
#include <string.h>
#include <math.h>

static uint32_t disk_word(const unsigned char *p)
{
    return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}
static int32_t disk_int(const unsigned char *p)
{
    uint32_t word=disk_word(p);int32_t value;memcpy(&value,&word,4);return value;
}
static float disk_float(const unsigned char *p)
{
    uint32_t word=disk_word(p);float value;memcpy(&value,&word,4);return value;
}
static void decode_view1(const unsigned char *p,RecvxDoorViewParams *v)
{
        v->wait_push=disk_int(p);v->wait_pull=disk_int(p+16);
        for(unsigned i=0;i<3;++i) {
            v->push[i]=disk_float(p+4+i*4);v->pull[i]=disk_float(p+20+i*4);
            v->angles[i]=disk_int(p+32+i*4);
        }
        v->yaw=disk_int(p+44);v->pitch=disk_int(p+48);
        v->speed=disk_float(p+52);v->acceleration=disk_float(p+56);v->goal_z=disk_float(p+60);
        v->compare_z=disk_int(p+64);v->goal_yaw=disk_int(p+68);
        v->speed_yaw=disk_int(p+72);v->compare_yaw=disk_int(p+76);
}
static int decode_view5(const unsigned char *p,RecvxDoorView5Params *v)
{
    for(unsigned i=0;i<3;++i) {
        v->pos_low[i]=disk_float(p+i*4);v->ang_low[i]=disk_int(p+12+i*4);
        v->pos_high[i]=disk_float(p+24+i*4);v->ang_high[i]=disk_int(p+36+i*4);
    }
    v->wait0=disk_int(p+48);v->rate0=disk_float(p+52);v->speed0=disk_float(p+56);
    v->goal0=disk_float(p+60);v->compare0=disk_int(p+64);
    v->wait1=disk_int(p+68);v->rate1=disk_float(p+72);v->speed1=disk_float(p+76);
    v->goal1=disk_float(p+80);v->compare1=disk_int(p+84);v->change_view=disk_int(p+88);
    return (v->change_view!=1 && v->change_view!=5) || v->compare0<-2 || v->compare0>2 ||
        v->compare1<-2 || v->compare1>2 || !isfinite(v->rate0) ||
        !isfinite(v->speed0) || !isfinite(v->goal0) || !isfinite(v->rate1) ||
        !isfinite(v->speed1) || !isfinite(v->goal1) ? -1 : 0;
}
int recvx_door_parameters_decode(const unsigned char *data,size_t size,
    uint32_t attributes,RecvxDoorParameters *output)
{
    if(!data || !output || size<4 || memcmp(data,"PMB",3) || !data[3])return -1;
    const unsigned count=data[3];
    if(count>(size-4)/20)return -1;
    unsigned selected=(attributes&0x180u)>>7;if(selected>=count)selected=0;
    const unsigned char *table=data+4+selected*20;
    unsigned offsets[5]={0}; unsigned numbers[5]={0};
    for(unsigned i=0;i<5;++i) {
        numbers[i]=table[i*4]|(unsigned)table[i*4+1]<<8;
        offsets[i]=table[i*4+2]|(unsigned)table[i*4+3]<<8;
        if(offsets[i] && (offsets[i]<4+count*20 || offsets[i]%4 || offsets[i]>size))return -1;
    }
    RecvxDoorParameters staged={0};staged.selected_case=selected;staged.attributes=attributes;
    staged.door_number=numbers[2];staged.view_number=numbers[1];staged.light_number=numbers[3];staged.puru_number=numbers[4];
    if(numbers[0]!=1)return -1;
    if(!offsets[0] || offsets[0]>size || 52u>size-offsets[0])return -1;
    const unsigned char *p=data+offsets[0];
    staged.fade.wait0=disk_int(p);staged.fade.color0=disk_word(p+4);
    staged.fade.rate0=disk_float(p+8);staged.fade.speed0=disk_float(p+12);staged.fade.goal0=disk_float(p+16);
    staged.fade.compare0=disk_int(p+20);staged.fade.wait1=disk_int(p+24);staged.fade.color1=disk_word(p+28);
    staged.fade.rate1=disk_float(p+32);staged.fade.speed1=disk_float(p+36);staged.fade.goal1=disk_float(p+40);
    staged.fade.compare1=disk_int(p+44);staged.fade.wait2=disk_int(p+48);
    if(numbers[1]==1) {
        if(!offsets[1] || offsets[1]>size || 80u>size-offsets[1])return -1;
        decode_view1(data+offsets[1],&staged.view);
        staged.view_chain_count=1;staged.view_chain[0]=(RecvxDoorViewChainEntry){1,offsets[1],0};
    } else if(numbers[1]==2) {
        if(!offsets[1] || offsets[1]>size || 0x5cu>size-offsets[1])return -1;
        p=data+offsets[1];
        for(unsigned i=0;i<3;++i) {
            staged.view2.pos_low[i]=disk_float(p+i*4);
            staged.view2.tgt_low[i]=disk_float(p+0x0c+i*4);
            staged.view2.pos_high[i]=disk_float(p+0x2c+i*4);
            staged.view2.tgt_high[i]=disk_float(p+0x38+i*4);
            if(!isfinite(staged.view2.pos_low[i]) || !isfinite(staged.view2.tgt_low[i]) ||
               !isfinite(staged.view2.pos_high[i]) || !isfinite(staged.view2.tgt_high[i]))return -1;
        }
        staged.view2.roll_low=disk_int(p+0x18);staged.view2.yaw_low=disk_int(p+0x1c);
        staged.view2.pitch_low=disk_int(p+0x20);staged.view2.speed_low=disk_float(p+0x24);
        staged.view2.accel_low=disk_float(p+0x28);
        staged.view2.roll_high=disk_int(p+0x44);staged.view2.yaw_high=disk_int(p+0x48);
        staged.view2.pitch_high=disk_int(p+0x4c);staged.view2.speed_high=disk_float(p+0x50);
        staged.view2.accel_high=disk_float(p+0x54);staged.view2.wait=disk_int(p+0x58);
        if(!isfinite(staged.view2.speed_low) || !isfinite(staged.view2.accel_low) ||
           !isfinite(staged.view2.speed_high) || !isfinite(staged.view2.accel_high) ||
           staged.view2.wait==INT32_MIN)return -1;
        staged.view_chain_count=1;staged.view_chain[0]=(RecvxDoorViewChainEntry){2,offsets[1],0};
    } else if(numbers[1]==4 || numbers[1]==3) {
        unsigned view3_offset=offsets[1];
        int32_t view6_change=0;
        if(numbers[1]==4) {
        if(!offsets[1] || offsets[1]>size || 56u>size-offsets[1])return -1;
        p=data+offsets[1];staged.view_chain_count=1;
        staged.view_chain[0]=(RecvxDoorViewChainEntry){4,offsets[1],(uint32_t)disk_int(p+52)};
        unsigned view6_offset=offsets[1]+56;
        if(view6_offset>size)return -1;
        if(staged.view_chain[0].change_view==5) {
            if(172u>size-view6_offset)return -1;
            if(decode_view5(data+view6_offset,&staged.view5))return -1;
            staged.view_chain[staged.view_chain_count++]=(RecvxDoorViewChainEntry){5,view6_offset,(uint32_t)staged.view5.change_view};
            unsigned tail=view6_offset+92;
            if(staged.view5.change_view==5) {
                if(tail>size || 172u>size-tail ||
                   decode_view5(data+tail,&staged.view5_next) ||
                   staged.view5_next.change_view!=1)return -1;
                staged.view_chain[staged.view_chain_count++]=(RecvxDoorViewChainEntry){5,tail,1};
                tail+=92;
            }
            staged.view_chain[staged.view_chain_count++]=(RecvxDoorViewChainEntry){1,tail,0};
            decode_view1(data+tail,&staged.view);
            goto view4_fields;
        }
        if(staged.view_chain[0].change_view==3) {
            view3_offset=view6_offset;
            if(148u>size-view3_offset)return -1;
            staged.view_chain[staged.view_chain_count++]=(RecvxDoorViewChainEntry){3,view3_offset,0};
            goto view4_fields;
        }
        if(staged.view_chain[0].change_view!=6 || 88u>size-view6_offset)return -1;
        view6_change=disk_int(data+view6_offset+84);
        if(view6_change!=3 && view6_change!=5 && view6_change!=7)return -1;
        staged.view_chain[staged.view_chain_count++]=(RecvxDoorViewChainEntry){6,view6_offset,(uint32_t)view6_change};
        view3_offset=view6_offset+88;
        if(view6_change==5) {
            /* Source ViewProc6 advances by its own 88-byte record before
             * dispatching View5; it does not imply a trailing View3. */
            if(view3_offset>size || 172u>size-view3_offset)return -1;
            if(decode_view5(data+view3_offset,&staged.view5) || staged.view5.change_view!=1)return -1;
            staged.view_chain[staged.view_chain_count++]=(RecvxDoorViewChainEntry){5,view3_offset,1};
            staged.view_chain[staged.view_chain_count++]=(RecvxDoorViewChainEntry){1,view3_offset+92,0};
            decode_view1(data+view3_offset+92,&staged.view);
            goto view4_fields;
        }
        if(view6_change==7) {
            /* View7 shares the View1 record, but keeps the preceding camera pose. */
            if(offsets[2]<view3_offset || 80u>offsets[2]-view3_offset)return -1;
            decode_view1(data+view3_offset,&staged.view);
            staged.view_chain[staged.view_chain_count++]=(RecvxDoorViewChainEntry){7,view3_offset,0};
            goto view4_fields;
        }
        if(view3_offset>size || 148u>size-view3_offset)return -1;
        staged.view_chain[staged.view_chain_count++]=(RecvxDoorViewChainEntry){3,view3_offset,0};
view4_fields:
        p=data+offsets[1];
        for(unsigned i=0;i<3;++i) { staged.view4.pos_low[i]=disk_float(p+i*4); staged.view4.ang_low[i]=disk_int(p+12+i*4); staged.view4.pos_high[i]=disk_float(p+24+i*4); staged.view4.ang_high[i]=disk_int(p+36+i*4); }
        staged.view4.wait=disk_int(p+48); staged.view4.change_view=disk_int(p+52);
        if(staged.view4.change_view==5)goto view_decoded;
        if(staged.view4.change_view==3)goto view3_fields;
        p=data+view6_offset;
        for(unsigned i=0;i<3;++i) { staged.view6.dst_pos_low[i]=disk_float(p+i*4); staged.view6.dst_ang_low[i]=disk_int(p+12+i*4); staged.view6.dst_pos_high[i]=disk_float(p+24+i*4); staged.view6.dst_ang_high[i]=disk_int(p+36+i*4); }
        staged.view6.wait_pos=disk_int(p+48); staged.view6.wait_ang=disk_int(p+52);
        for(unsigned i=0;i<3;++i) { staged.view6.pos_rate[i]=disk_float(p+56+i*4); staged.view6.ang_rate[i]=disk_float(p+68+i*4); }
        staged.view6.total_time=disk_int(p+80); staged.view6.change_view=disk_int(p+84);
        if(staged.view6.change_view==5 || staged.view6.change_view==7) {
            for(unsigned i=0;i<3;++i)
                if(!isfinite(staged.view6.dst_pos_low[i]) || !isfinite(staged.view6.dst_pos_high[i]) ||
                   !isfinite(staged.view6.pos_rate[i]) || !isfinite(staged.view6.ang_rate[i]))return -1;
            goto view_decoded;
        }
        } else {
            if(!view3_offset || view3_offset>size || 148u>size-view3_offset)return -1;
            staged.view_chain_count=1;
            staged.view_chain[0]=(RecvxDoorViewChainEntry){3,view3_offset,0};
        }
view3_fields:
        p=data+view3_offset;
        for(unsigned i=0;i<3;++i) { staged.view3.pos_low[i]=disk_float(p+i*4); staged.view3.ang_low[i]=disk_int(p+12+i*4); staged.view3.dst_ang_low[i]=disk_int(p+24+i*4); }
        staged.view3.ang_rate_low=disk_float(p+36); staged.view3.yaw_low=disk_int(p+40); staged.view3.pitch_low=disk_int(p+44); staged.view3.speed_low=disk_float(p+48); staged.view3.accel_low=disk_float(p+52); staged.view3.speed_dx_low=disk_int(p+56); staged.view3.accel_dx_low=disk_int(p+60); staged.view3.loop_wait_low=disk_int(p+64);
        for(unsigned i=0;i<3;++i) { staged.view3.pos_high[i]=disk_float(p+68+i*4); staged.view3.ang_high[i]=disk_int(p+80+i*4); staged.view3.dst_ang_high[i]=disk_int(p+92+i*4); }
        staged.view3.ang_rate_high=disk_float(p+104); staged.view3.yaw_high=disk_int(p+108); staged.view3.pitch_high=disk_int(p+112); staged.view3.speed_high=disk_float(p+116); staged.view3.accel_high=disk_float(p+120); staged.view3.speed_dx_high=disk_int(p+124); staged.view3.accel_dx_high=disk_int(p+128); staged.view3.loop_wait_high=disk_int(p+132); staged.view3.pos_wait=disk_int(p+136); staged.view3.ang_wait=disk_int(p+140); staged.view3.slope_ax=disk_int(p+144);
        /* View4/View6/View3 remain source-owned procedure data. The native
           staircase owner consumes their scalar interpolation below; audio,
           vibration and source task publication stay with their callers. */
    } else return -1;
view_decoded:
    if(numbers[1]==4 && (staged.view4.change_view==5 || staged.view6.change_view==5 ||
       staged.view6.change_view==7)) {
        RecvxDoorView validation={0};
        if(staged.view6.change_view==7 && (staged.view.wait_push==INT32_MIN ||
           staged.view.wait_pull==INT32_MIN || staged.view6.wait_pos<0 ||
           staged.view6.wait_ang<0))return -1;
        if(recvx_door_view_tick(&staged.view,&validation))return -1;
        for(unsigned i=0;i<3;++i)
            if(!isfinite(staged.view4.pos_low[i]) || !isfinite(staged.view4.pos_high[i]) ||
               !isfinite(staged.view5.pos_low[i]) || !isfinite(staged.view5.pos_high[i]))return -1;
    }
    /* DoorProc6 reads no parameter bytes; its PMB offset may alias LightProc1
     * (as in MRY type39/81) or be zero. Header offset admission still applies. */
    if(numbers[2] && numbers[2]!=6) {
        const unsigned words=numbers[2]==2?7u:numbers[2]==3?16u:numbers[2]==4?12u:numbers[2]==5?13u:20u;
        if((numbers[2]!=1 && numbers[2]!=2 && numbers[2]!=3 && numbers[2]!=4 && numbers[2]!=5 && numbers[2]!=7) ||
           !offsets[2] || offsets[2]>size || words*4u>size-offsets[2])return -1;
        p=data+offsets[2];for(unsigned i=0;i<words;++i)staged.door[i]=disk_int(p+i*4);
        if(numbers[2]==2 && (!isfinite(disk_float(p+16)) ||
           !isfinite(disk_float(p+20)) || !isfinite(disk_float(p+24))))return -1;
        if(numbers[2]==4 && (!isfinite(disk_float(p)) || !isfinite(disk_float(p+12)) ||
           !isfinite(disk_float(p+32)) || !isfinite(disk_float(p+36)) ||
           !isfinite(disk_float(p+40)) || staged.door[11]<-2 || staged.door[11]>2))return -1;
    }
    if(numbers[3]==1) {
        staged.light_profile_count=1;
    } else if(numbers[3]==2) {
        staged.light_profile_count=2;
    } else return -1;
    for(unsigned profile=0;profile<staged.light_profile_count;++profile) {
        /* LightProc1 reads only lgt_num records. LightProc2 advances the
         * second header by sizeof(LIGHTPROC_WORK), but unused trailing
         * records need not be serialized (MRY type4 stores one light). */
        const size_t light_offset=(size_t)offsets[3]+profile*0x7cu;
        if(!offsets[3] || light_offset>size || 16u>size-light_offset)return -1;
        const unsigned char *lp=data+light_offset;
        for(unsigned axis=0;axis<3;++axis) {
            staged.light_profiles[profile].ambient[axis]=disk_float(lp+axis*4);
            if(!isfinite(staged.light_profiles[profile].ambient[axis]))return -1;
        }
        staged.light_profiles[profile].light_count=disk_word(lp+12);
        if(staged.light_profiles[profile].light_count>3)return -1;
        if(staged.light_profiles[profile].light_count>(size-light_offset-16u)/0x24u)return -1;
        for(unsigned i=0;i<staged.light_profiles[profile].light_count;++i) {
            const unsigned char *q=lp+16+i*0x24;
            staged.light_profiles[profile].lights[i].mode=disk_word(q);
            for(unsigned axis=0;axis<3;++axis) {
                staged.light_profiles[profile].lights[i].color[axis]=disk_float(q+4+axis*4);
                staged.light_profiles[profile].lights[i].position[axis]=disk_float(q+16+axis*4);
                if(!isfinite(staged.light_profiles[profile].lights[i].color[axis]) ||
                   !isfinite(staged.light_profiles[profile].lights[i].position[axis]))return -1;
            }
            staged.light_profiles[profile].lights[i].near_range=disk_float(q+28);
            staged.light_profiles[profile].lights[i].far_range=disk_float(q+32);
            if(!isfinite(staged.light_profiles[profile].lights[i].near_range) || !isfinite(staged.light_profiles[profile].lights[i].far_range) ||
               staged.light_profiles[profile].lights[i].near_range<0 || staged.light_profiles[profile].lights[i].far_range<staged.light_profiles[profile].lights[i].near_range)return -1;
        }
    }
    if(numbers[4]) {
        if(numbers[4]!=1 || offsets[4]>size || 20u>size-offsets[4])return -1;
        p=data+offsets[4];staged.puru.wait_time=disk_int(p);staged.puru.loop_time=disk_int(p+4);
        staged.puru.sound_number=disk_int(p+8);staged.puru.vibration_number=disk_int(p+12);staged.puru.vibration_wait=disk_int(p+16);
    }
    if(numbers[1]!=1 || numbers[3]!=1 || numbers[4]) {
        *output=staged;return 0;
    }
    RecvxDoorFade fade={0};RecvxDoorView view={0};RecvxDoorMotion door={0};
    if(recvx_door_fade_tick(&staged.fade,&fade) || recvx_door_view_tick(&staged.view,&view) ||
       (staged.door_number==1 && recvx_door_motion_tick(staged.door,&door)))return -1;
    *output=staged;return 0;
}
