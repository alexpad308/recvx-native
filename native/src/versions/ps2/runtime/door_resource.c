#include "versions/ps2/runtime/door_resource.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <limits.h>
static uint32_t word(const unsigned char *p) {
    return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}
/* Only this evidenced four-node parameterless Door6 profile is admitted. */
static int door_view2_leaf6(const RecvxDoorResource *r) {
    return r->parameters.view_number==2 && r->parameters.door_number==6 &&
        r->parameters.light_number==1 && !r->parameters.puru_number &&
        r->model.object_count==4;
}
/* Original seven-section retracting gate, with six rod models per base. */
static int door_view1_linkage2(const RecvxDoorResource *r) {
    return r->parameters.view_number==1 && r->parameters.door_number==2 &&
        r->parameters.light_number==1 && !r->parameters.puru_number &&
        r->model.object_count==RECVX_DOOR_MOTION_NODES;
}
/* Source-authored ladder view with no moving door leaf (MRY type16/31).
 * Type31 also authors Puru1; the shared source pass owns its timing. */
static int door_view3_ladder(const RecvxDoorResource *r) {
    return r->parameters.view_number==3 && r->parameters.view_chain_count==1 &&
        !r->parameters.door_number && r->parameters.light_number==1 &&
        r->parameters.puru_number<=1 && r->model.object_count==2;
}
/* Source View4 -> View6 -> View5 -> View1 passage. Each original procedure
 * keeps its authored suffix, including the real Door1/Door7 and Puru1 callbacks. */
/* Source View4 -> View3 followed by Door5, MRY entry122/type51. */
static int door_view4_direct3(const RecvxDoorResource *r) {
    return r->parameters.view_number==4 && r->parameters.view_chain_count==2 &&
        r->parameters.view4.change_view==3 && r->parameters.door_number==5 &&
        r->parameters.light_number==1 && !r->parameters.puru_number &&
        r->model.object_count==3;
}
/* Source View4 -> View5 -> View5 -> View1, e.g. MRY entry97 case1.
 * Repeated View5 keeps its own authored fades and advances by sizeof(record). */
static int door_view4_repeat(const RecvxDoorResource *r) {
    return r->parameters.view_number==4 && r->parameters.view_chain_count==4 &&
        r->parameters.view4.change_view==5 && r->parameters.view5.change_view==5 &&
        r->parameters.view5_next.change_view==1 && r->parameters.light_number==1 &&
        r->parameters.puru_number<=1 && r->parameters.door_number==1 &&
        r->model.object_count==5;
}
static int door_view4_passage(const RecvxDoorResource *r) {
    return r->parameters.view_number==4 && r->parameters.view_chain_count==4 &&
        r->parameters.view4.change_view==6 && r->parameters.view6.change_view==5 &&
        r->parameters.view5.change_view==1 &&
        r->parameters.light_number==1 && r->parameters.puru_number<=1 &&
        ((r->parameters.door_number==1 && (r->model.object_count==3 || r->model.object_count==5)) ||
         (r->parameters.door_number==7 && (r->model.object_count==4 || r->model.object_count==5)));
}
/* The elevator uses the end of View6 as View7's starting pose. */
static int door_view4_to_view7(const RecvxDoorResource *r) {
    const RecvxDoorParameters *p=&r->parameters;
    return p->view_number==4 && p->view_chain_count==3 &&
        p->view4.change_view==6 && p->view6.change_view==7 &&
        p->light_number==1 && p->puru_number==1 &&
        ((p->door_number==1 && r->model.object_count==3) ||
         (p->door_number==3 && r->model.object_count==5));
}
int recvx_door_skip_close_prepare(const RecvxDoorResource *resource,
    const RecvxDoorProcedures *state, uint32_t *list)
{
    if (!resource || !state || !list || !resource->pose || !resource->work ||
        resource->model.object_count < 2 || resource->model.object_count > 256)
        return RECVX_ROOM_BAD_ARGUMENT;
    if (state->status & 0x20u) { *list = 0; return 0; }
    RecvxDoorResource isolated = *resource;
    RecvxRoomObjectPose pose[256];
    RecvxRoomObjectWork work[256];
    memcpy(pose, resource->pose, sizeof(*pose) * resource->model.object_count);
    memcpy(work, resource->work, sizeof(*work) * resource->model.object_count);
    isolated.pose = pose; isolated.work = work;
    RecvxDoorProcedures continuation = *state;
    for (unsigned tick = 0; tick < 8192; ++tick) {
        RecvxDoorFrame frame;
        const int result = recvx_door_frame_prepare(&isolated, &continuation, &frame, NULL, 0);
        if (result) return result;
        if (frame.procedures.status & 0x20u) {
            /* Same original closing control as ordinary sound delivery,
               captured on isolated work; no production state or device call. */
            if(recvx_door_sound_close_select(frame.procedures.status,list))
                return RECVX_ROOM_REQUIRED;
            return 0;
        }
        /* Only immediate sound flags are consumed before the closing edge.
           These do not control motion; do not replay their external effects. */
        frame.procedures.status &= ~0xf0000u;
        recvx_door_frame_commit(&isolated, &continuation, &frame);
    }
    return RECVX_ROOM_REQUIRED;
}
int recvx_door_frame_prepare(const RecvxDoorResource *r,
    const RecvxDoorProcedures *state,RecvxDoorFrame *output,char *error,size_t error_size) {
    if(!r || !state || !output || !r->pose || !r->work)return RECVX_ROOM_BAD_ARGUMENT;
    if(r->model.object_count<2 || r->model.object_count>256)return RECVX_ROOM_REQUIRED;
    if(!isfinite(state->clip.near_z) || !isfinite(state->clip.far_z) ||
       state->clip.near_z>=0.0f || state->clip.far_z>=state->clip.near_z)return RECVX_ROOM_REQUIRED;
    const int passage=door_view4_passage(r) || door_view4_repeat(r) ||
        door_view4_direct3(r) || door_view4_to_view7(r);
    const int staircase=door_view3_ladder(r) ||
        ((r->parameters.view_number==4 || r->parameters.view_number==3) &&
         r->parameters.light_number==2 && r->parameters.puru_number<=1);
    const int gate=r->parameters.view_number==4 && r->parameters.view4.change_view==5;
    const int leaf7=r->parameters.view_number==1 && r->parameters.door_number==7 && r->model.object_count==4;
    const int leaf6=door_view2_leaf6(r);
    const int linkage2=door_view1_linkage2(r);
    if(!staircase && !passage && ((r->parameters.view_number!=1 && !gate && !leaf6) || r->parameters.light_number!=1 || r->parameters.puru_number ||
       (!leaf7 && !leaf6 && !linkage2 && r->model.object_count!=3 && r->model.object_count!=5) || (r->model.object_count<5 && (state->status&0x3000u))))return RECVX_ROOM_REQUIRED;
    RecvxDoorFrame f={0};f.entry_status=state->status;f.procedures=*state;
    f.object_count=r->model.object_count;
    memcpy(f.pose,r->pose,sizeof(*f.pose)*f.object_count);memcpy(f.work,r->work,sizeof(*f.work)*f.object_count);
    RecvxDoorResource staged=*r;staged.pose=f.pose;staged.work=f.work;
    float root[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    if(state->status&0x400u)root[0]=root[10]=-1;
    int result;
    if(staircase) {
        if(recvx_door_control_pass(&r->parameters,f.object_count,&f.procedures))return RECVX_ROOM_REQUIRED;
        result=recvx_room_calc_tree(f.pose,f.object_count,f.work,root,error,error_size);
    } else result=recvx_door_resource_tick(&staged,&f.procedures,root,error,error_size);
    if(result)return result;
    memcpy(f.eval_flags,staged.eval_flags,sizeof(*f.eval_flags)*f.object_count);
    memcpy(f.model_source,staged.model_source,sizeof(*f.model_source)*f.object_count);
    for(unsigned node=0;node<f.object_count;++node)
        if(f.model_source[node]>=f.object_count)return RECVX_ROOM_REQUIRED;
    f.puru_sound_number=f.procedures.modulation.sound_requests?10u:0u;
    f.puru_vibration_number=(f.procedures.status&0x20000000u)?13u:
        (unsigned)r->parameters.puru.vibration_number;
    f.puru_vibration_requests=f.procedures.modulation.vibration_requests;
    const RecvxDoorView *view=&f.procedures.view;
    float staircase_position[3]={0};int32_t staircase_angles[3]={0};
    if(staircase || passage) { memcpy(staircase_position,f.procedures.staircase.position,sizeof(staircase_position)); memcpy(staircase_angles,f.procedures.staircase.angles,sizeof(staircase_angles)); }
    /* bhControlDoor: identity, X32768, Z(-az), X(-ax), Y(-ay),
       translate(-view). The room helper's initial diag(1,-1,-1) is X32768;
       supply negative source angles, never the ordinary room camera angles. */
    RecvxRoomCameraView camera={0};camera.valid=1;camera.perspective=12743;
    /* Setup-authored clipping persists across View4/5/6/3 phase changes.
     * The room camera consumes positive distances; source njClipZ is negative. */
    camera.clip_near=-f.procedures.clip.near_z;camera.clip_far=-f.procedures.clip.far_z;
    camera.px=(staircase || passage)?staircase_position[0]:view->position[0];camera.py=(staircase || passage)?staircase_position[1]:view->position[1];camera.pz=(staircase || passage)?staircase_position[2]:view->position[2];
    camera.ax=(int16_t)(0u-(uint32_t)((staircase || passage)?staircase_angles[0]:view->angles[0]));
    camera.ay=(int16_t)(0u-(uint32_t)((staircase || passage)?staircase_angles[1]:view->angles[1]));
    camera.az=(int16_t)(0u-(uint32_t)((staircase || passage)?staircase_angles[2]:view->angles[2]));
    result=recvx_room_camera_project_pose(&camera,&f.camera);if(result)return result;
    f.draw_model=!(f.entry_status&0x40u) && !!(f.procedures.status&0x200u);
    /* No inherited global ambient is fabricated when authored Light has not
     * initialized this private owner. Normal admitted setup enables Light. */
    if(f.draw_model && f.procedures.light.mode!=1)return RECVX_ROOM_REQUIRED;
    /* The full original helper authors a request only for nonzero packed
     * alpha. No device work occurs before the caller accepts this frame. */
    if(f.draw_model && (f.procedures.status&0x100u) &&
       recvx_door_fade_draw_prepare(f.procedures.fade.color,f.procedures.fade.rate,
            &f.fade_draw))return RECVX_ROOM_REQUIRED;
    *output=f;return 0;
}
void recvx_door_frame_commit(RecvxDoorResource *r,RecvxDoorProcedures *state,
    const RecvxDoorFrame *frame) {
    const unsigned count=r->model.object_count;
    memcpy(r->pose,frame->pose,sizeof(*frame->pose)*count);
    memcpy(r->work,frame->work,sizeof(*frame->work)*count);
    memcpy(r->eval_flags,frame->eval_flags,sizeof(*frame->eval_flags)*count);
    memcpy(r->model_source,frame->model_source,sizeof(*frame->model_source)*count);*state=frame->procedures;
}
int recvx_door_resource_tick(RecvxDoorResource *r,RecvxDoorProcedures *state,
    const float root[16],char *error,size_t error_size) {
    if(!r || !state || !root || !r->pose || !r->work)return RECVX_ROOM_BAD_ARGUMENT;
    const int leaf7=r->parameters.view_number==1 && r->parameters.door_number==7 && r->model.object_count==4;
    const int leaf6=door_view2_leaf6(r);
    const int linkage2=door_view1_linkage2(r);
    if((r->parameters.view_number!=1 && !leaf6) || r->parameters.light_number!=1 ||
       r->parameters.puru_number || (!leaf7 && !leaf6 && !linkage2 && r->model.object_count!=3 && r->model.object_count!=5) ||
       (r->model.object_count<5 && (state->status&0x3000u))) {
        if(!door_view4_passage(r) && !door_view4_repeat(r) && !door_view4_direct3(r) &&
           !door_view4_to_view7(r) && !(r->parameters.view_number==4 && r->parameters.view4.change_view==5 &&
             r->parameters.light_number==1 && !r->parameters.puru_number && r->model.object_count==5))return RECVX_ROOM_REQUIRED;
    }
    if(r->parameters.view_number==1 && r->parameters.door_number!=1 &&
       r->parameters.door_number!=2 && r->parameters.door_number!=3 &&
       r->parameters.door_number!=4 && r->parameters.door_number!=7)return RECVX_ROOM_REQUIRED;
    if(r->parameters.view_number==1 && r->parameters.door_number==7 &&
       r->model.object_count!=4 && r->model.object_count!=5)return RECVX_ROOM_REQUIRED;
    RecvxDoorProcedures staged=*state;
    const unsigned count=r->model.object_count;
    if(count>RECVX_DOOR_MOTION_NODES)return RECVX_ROOM_REQUIRED;
    RecvxRoomObjectPose pose[RECVX_DOOR_MOTION_NODES];
    RecvxRoomObjectWork work[RECVX_DOOR_MOTION_NODES];
    memcpy(pose,r->pose,sizeof(*pose)*count);memcpy(work,r->work,sizeof(*work)*count);
    for(unsigned node=0;node<count;++node) {
        memcpy(staged.door.angles[node],pose[node].angles,sizeof(pose[node].angles));
        memcpy(staged.door.positions[node],pose[node].position,sizeof(pose[node].position));
    }
    /* Refresh from the accepted resource every call; this is the same
     * frame-local projection as angles/positions, not another flags owner. */
    memcpy(staged.door.eval_flags,r->eval_flags,sizeof(*r->eval_flags)*count);
    memcpy(staged.door.model_source,r->model_source,sizeof(*r->model_source)*count);
    if(recvx_door_control_pass(&r->parameters,count,&staged))return RECVX_ROOM_REQUIRED;
    for(unsigned node=0;node<count;++node) {
        memcpy(pose[node].angles,staged.door.angles[node],sizeof(pose[node].angles));
        if(r->parameters.door_number>=2 && r->parameters.door_number<=4)
            memcpy(pose[node].position,staged.door.positions[node],sizeof(pose[node].position));
    }
    int result=recvx_room_calc_tree(pose,count,work,root,error,error_size);
    if(result)return result;
    memcpy(r->pose,pose,sizeof(*pose)*count);memcpy(r->work,work,sizeof(*work)*count);
    memcpy(r->eval_flags,staged.door.eval_flags,sizeof(*r->eval_flags)*count);
    memcpy(r->model_source,staged.door.model_source,sizeof(*r->model_source)*count);*state=staged;
    return 0;
}
void recvx_door_resource_destroy(RecvxDoorResource *r) {
    if(!r)return;
    recvx_model_textures_destroy(r->textures,r->texture_count);
    free(r->pose);free(r->work);free(r->geometry);free(r->data);free(r);
}
int recvx_door_resource_create(const unsigned char *data,size_t size,uint32_t attributes,
    RecvxDoorResource **output,char *error,size_t error_size) {
    if(error && error_size)*error=0;
    if(!data || !output || *output || size<8 || size>16u*1024u*1024u)return RECVX_ROOM_BAD_ARGUMENT;
    if(memcmp(data,"MPAC",4))return RECVX_ROOM_BAD_MODEL;
    uint32_t first=word(data+4),offsets[4],lengths[4];
    if(first<4 || first%4 || first>size-4)return RECVX_ROOM_BAD_OFFSET;
    size_t at=4u+first;
    for(unsigned i=0;i<4;++i) {
        if(at>size || size-at<4)return RECVX_ROOM_TRUNCATED;
        uint32_t length=word(data+at);at+=4;
        if(!length || length>size-at)return RECVX_ROOM_TRUNCATED;
        offsets[i]=(uint32_t)at;lengths[i]=length;at+=length;
    }
    if(lengths[2]<4)return RECVX_ROOM_TRUNCATED;
    RecvxDoorResource *r=calloc(1,sizeof(*r));if(!r)return RECVX_ROOM_REQUIRED;
    r->data=malloc(size);if(!r->data){free(r);return RECVX_ROOM_REQUIRED;}
    memcpy(r->data,data,size);r->size=size;r->sound_bank=word(data+offsets[2]);
    int result=RECVX_ROOM_BAD_MODEL;
    if(recvx_door_parameters_decode(data+offsets[3],lengths[3],attributes,&r->parameters))goto failed;
    if(recvx_effect_parse_mld(r->data+offsets[0],lengths[0],&r->model) ||
       r->model.object_count<2 || r->model.object_count>256)goto failed;
    /* bhSetDoor uses the same original flat-off body before texture loading.
     * MPAC bytes already belong to this isolated resource owner. */
    result=recvx_room_model_flat_off(r->data+offsets[0],lengths[0],&r->model,error,error_size);
    if(result)goto failed;
    const unsigned count=r->model.object_count;
    /* Source bhSetDoor clears alternate-leaf flags for models below five
       nodes. This resource owner does not derive or publish those flags. */
    r->pose=calloc(count,sizeof(*r->pose));r->work=calloc(count,sizeof(*r->work));
    r->geometry=calloc(count,sizeof(*r->geometry));
    if(!r->pose || !r->work || !r->geometry){result=RECVX_ROOM_REQUIRED;goto failed;}
    result=recvx_room_model_pose(&r->model,r->pose,count,error,error_size);if(result)goto failed;
    RecvxRoomResourceView view={0};view.data=r->data;view.size=size;view.model=r->model;
    for(unsigned i=0;i<count;++i) {
        RecvxMldObjectView object;
        if(recvx_effect_mld_object(&r->model,i,&object)){result=RECVX_ROOM_BAD_MODEL;goto failed;}
        r->eval_flags[i]=object.eval_flags;r->model_source[i]=i;
        /* Concrete default draw: room-tree transforms are valid only when
           Ninja translation/rotation/scale controls do not change them. */
        if((object.eval_flags&~0x18u) ||
           ((object.eval_flags&0x10u) && object.child_offset!=UINT32_MAX)) {
            result=RECVX_ROOM_REQUIRED;goto failed;
        }
        const unsigned char *raw=r->model.data+16u+r->model.object_offset+i*52u;
        for(unsigned axis=0;axis<3;++axis) {
            uint32_t bits=word(raw+32u+axis*4u);float scale;memcpy(&scale,&bits,4);
            /* DoorProc4 assets scale an indicator leaf. The presenter applies
             * this local scale after the rigid tree, with no descendants to update. */
            if(!isfinite(scale) || scale<=0.0f ||
               (scale!=1.0f && (r->parameters.door_number!=4 || object.child_offset!=UINT32_MAX))) {
                result=RECVX_ROOM_REQUIRED;goto failed;
            }
            r->draw_scale[i][axis]=scale;
        }
        if(object.model_offset==UINT32_MAX)continue;
        result=recvx_room_decode_geometry(&view,i,&r->geometry[i],error,error_size);if(result)goto failed;
    }
    result=recvx_model_textures_create(&r->model,r->data,size,offsets[1],lengths[1],
        &r->textures,&r->texture_count,error,error_size);if(result)goto failed;
    /* Serialized Monitor resource lifetime; pointer reuse is not identity. */
    static uint64_t generation;
    r->generation=++generation;
    *output=r;return 0;
failed:
    if(error && error_size && !*error)snprintf(error,error_size,"door resource malformed or unsupported");
    recvx_door_resource_destroy(r);return result;
}
