#include "versions/ps2/runtime/player_knife.h"
#include <math.h>
#include <string.h>

int recvx_player_fix_position(const RecvxRoomObjectPose *pose,unsigned count,
    const RecvxRoomObjectWork *previous,const RecvxRoomEntityState *entity,
    unsigned right_leg,float output[3]) {
    if(!pose || !previous || !entity || !output || count<=21u || right_leg>1u)return RECVX_ROOM_BAD_ARGUMENT;
    if(entity->flags&0x80u)return RECVX_ROOM_REQUIRED;
    RecvxRoomEntityState root=*entity;root.flags=0;
    if(recvx_room_entity_matrix(&root,NULL,0,NULL,0))return RECVX_ROOM_BAD_MODEL;
    const unsigned left[6]={0,1,14,15,16,17},right[6]={0,1,18,19,20,21};
    const unsigned *route=right_leg?right:left;
    RecvxRoomObjectPose chain[6];RecvxRoomObjectWork nodes[6]={0};
    for(unsigned i=0;i<6u;++i){chain[i]=pose[route[i]];chain[i].child=i<5u?i+1u:UINT32_MAX;chain[i].sibling=UINT32_MAX;}
    if(recvx_room_calc_tree(chain,6,nodes,root.matrix,NULL,0))return RECVX_ROOM_BAD_MODEL;
    float position[3];memcpy(position,entity->position,sizeof(position));
    position[0]-=nodes[5].matrix[12]-previous[route[5]].matrix[12];
    position[2]-=nodes[5].matrix[14]-previous[route[5]].matrix[14];
    for(unsigned i=0;i<3u;++i)if(!isfinite(position[i]))return RECVX_ROOM_BAD_MODEL;
    memcpy(output,position,sizeof(position));return RECVX_ROOM_OK;
}
