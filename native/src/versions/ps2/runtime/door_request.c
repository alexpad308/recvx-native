#include "versions/ps2/runtime/door_request.h"
#include "door_request.inc"

int recvx_door_request_apply(RecvxDoorRequestState *state, const RecvxDoorRequest *request)
{
    if (!state || !request) return -1;
    source_bhSetDoorDemo(state, request->attributes, request->stage, request->room,
                        request->position, request->type);
    return 0;
}

/* hitchk.c::bhCheckExmAtari case0 requests a door before its room script
 * decides whether to unlock, reject or depart. Unlike bhSetDoorDemo, this
 * prefix must keep Pad sampling and the ordinary special-task mask alive. */
int recvx_door_interaction_apply(RecvxDoorRequestState *state, const RecvxDoorRequest *request)
{
    if (!state || !request) return -1;
    state->player_status |= 0x80000000u;
    state->callback |= 1u;
    state->state |= 4u;
    state->demo_mode = 0;
    state->request = *request;
    state->request.attributes = (uint16_t)request->attributes;
    return 0;
}
