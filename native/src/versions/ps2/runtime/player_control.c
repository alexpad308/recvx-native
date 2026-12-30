#include "versions/ps2/runtime/player_control.h"
#include <math.h>
#include <string.h>

#include "player_dimensions.inc"
#include "player_motion_remap.inc"
#include "player_pad_owner.inc"
#include "player_frame_remap.inc"

const unsigned char *recvx_player_motion_remap_table(void)
{
    return (const unsigned char *)source_player_flip;
}

int recvx_player_motion_remap(const void *table, const char **bytes, size_t *size)
{
    if (!bytes || !size || table != recvx_player_motion_remap_table()) return -1;
    *bytes = (const char *)source_player_flip;
    *size = sizeof(source_player_flip);
    return 0;
}


int recvx_player_dimensions(unsigned player_id, float *radius, float *height)
{
    if (player_id >= 4u || !radius || !height || radius == height) return -1;
    *radius = source_player_dimensions[player_id][0];
    *height = source_player_dimensions[player_id][1];
    return 0;
}

int recvx_player_control_gate(uint32_t system_flags, uint32_t status_flags)
{
    return (system_flags & 1u) != 0 && (status_flags & 0x01000000u) == 0;
}

int recvx_player_matrix_inverse(const float matrix[16], float output[16])
{
    if(!matrix || !output)return -1;
    for(unsigned i=0;i<16;++i)if(!isfinite(matrix[i]))return -1;
    if(matrix[3]!=0 || matrix[7]!=0 || matrix[11]!=0)return -1;
    float staged[16]={0};
    for(unsigned column=0;column<3;++column)
        for(unsigned row=0;row<3;++row)
            staged[column*4+row]=matrix[row*4+column];
    for(unsigned row=0;row<3;++row) {
        staged[12+row]=-(staged[row]*matrix[12]+
            staged[4+row]*matrix[13]+staged[8+row]*matrix[14]);
        if(!isfinite(staged[12+row]))return -1;
    }
    /* VU .xyz masks preserve the incoming translation's w component. */
    staged[15]=matrix[15];
    memcpy(output,staged,sizeof(staged));return 0;
}

void recvx_player_matrix_multiply(const float destination[16], const float source[16],
    float output[16])
{
    /* Original VU loads both matrices before its stores. Only xyz participate
     * in the products; translation adds destination.xyz independently of w.
     * The source columns' w lanes pass through the masked VU operations. */
    float result[16];
    for(unsigned c=0;c<4u;++c) {
        for(unsigned r=0;r<3u;++r)
            result[c*4+r]=destination[r]*source[c*4]+
                destination[4+r]*source[c*4+1]+
                destination[8+r]*source[c*4+2]+(c==3u?destination[12+r]:0.0f);
        result[c*4+3]=source[c*4+3];
    }
    memcpy(output,result,sizeof(result));
}

static int arm_unit(float vector[3])
{
    const float length=sqrtf(vector[0]*vector[0]+vector[1]*vector[1]+vector[2]*vector[2]);
    if(!isfinite(length) || length<=0)return -1;
    for(unsigned i=0;i<3;++i)vector[i]/=length;
    return 0;
}

static void arm_cross(const float a[3],const float b[3],float output[3])
{
    const float result[3]={a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};
    memcpy(output,result,sizeof(result));
}

/* Finite two-bone targets may lie outside the reachable annulus during
 * motion interpolation. Saturate the cosine at the physical joint limit;
 * keep invalid/nonfinite skeletons distinct from an unreachable target. */
static float arm_unit_domain(float value)
{
    return value < -1.0f ? -1.0f : value > 1.0f ? 1.0f : value;
}

int recvx_player_arm_ik(const float base[16],const float target[3],
    const float joint[3],float upper_length,float forearm_length,int32_t roll,
    int32_t upper_xyz[3],int32_t *elbow_y)
{
    if(!base || !target || !joint || !upper_xyz || !elbow_y ||
        !isfinite(upper_length) || !isfinite(forearm_length) ||
        upper_length<=0 || forearm_length<=0)return -1;
    float inverse[16];if(recvx_player_matrix_inverse(base,inverse))return -1;
    float direction[3];
    for(unsigned i=0;i<3;++i) {
        if(!isfinite(target[i]) || !isfinite(joint[i]))return -1;
        direction[i]=inverse[i]*target[0]+inverse[4+i]*target[1]+
            inverse[8+i]*target[2]+inverse[12+i]-joint[i];
    }
    const float distance=sqrtf(direction[0]*direction[0]+direction[1]*direction[1]+direction[2]*direction[2]);
    if(arm_unit(direction))return -1;
    const float up[3]={0,1,0};float side[3],horizontal[3];
    arm_cross(up,direction,side);
    /* A vertical target has no unique world-up bend plane. The base-local X
     * axis supplies a stable pole; the original authored roll still applies. */
    if(side[0]==0.0f && side[1]==0.0f && side[2]==0.0f) {
        const float pole[3]={1,0,0};arm_cross(pole,direction,side);
    }
    if(arm_unit(side))return -1;
    arm_cross(direction,side,horizontal);if(arm_unit(horizontal))return -1;
    float sine,cosine;if(recvx_player_sincos(roll,&sine,&cosine))return -1;
    for(unsigned i=0;i<3;++i) {
        const float h=horizontal[i],s=side[i];
        horizontal[i]=h*cosine+s*sine;side[i]=s*cosine-h*sine;
    }
    const float shoulder_cos=((distance*distance+upper_length*upper_length)-forearm_length*forearm_length)/
        ((2.0f*distance)*upper_length);
    const float elbow_cos=((distance*distance-upper_length*upper_length)-forearm_length*forearm_length)/
        ((2.0f*upper_length)*forearm_length);
    if(!isfinite(shoulder_cos) || !isfinite(elbow_cos))return -1;
    const int32_t shoulder=(int32_t)(10430.381f*acosf(arm_unit_domain(shoulder_cos)));
    if(recvx_player_sincos(shoulder,&sine,&cosine))return -1;
    float upper[3],normal[3];
    for(unsigned i=0;i<3;++i)
        upper[i]=horizontal[i]*(sine*upper_length)+direction[i]*(cosine*upper_length);
    if(arm_unit(upper))return -1;
    arm_cross(upper,side,normal);if(arm_unit(normal))return -1;
    const float angles[4]={10430.381f*atan2f(side[2],normal[2]),
        10430.381f*asinf(arm_unit_domain(-upper[2])),10430.381f*atan2f(upper[1],upper[0]),
        10430.381f*acosf(arm_unit_domain(elbow_cos))};
    for(unsigned i=0;i<4;++i)if(!isfinite(angles[i]))return -1;
    for(unsigned i=0;i<3;++i)upper_xyz[i]=(int32_t)angles[i];
    *elbow_y=(int32_t)angles[3];return 0;
}

static float arm_dot(const float a[3], const float b[3])
{
    return a[0]*b[0] + a[1]*b[1] + a[2]*b[2];
}

/* Swing the segment basis to the solved direction, preserving the sampled roll. */
static int arm_swing(float matrix[16], const float from[3], const float to[3])
{
    float a[3], b[3], axis[3];
    memcpy(a, from, sizeof(a));
    memcpy(b, to, sizeof(b));
    if (arm_unit(a) || arm_unit(b)) return -1;
    float scalar = 1.0f + arm_dot(a, b);
    arm_cross(a, b, axis);
    if (scalar < 0.000001f) {
        arm_cross(a, matrix + 4, axis);
        if (arm_dot(axis, axis) < 0.000001f) arm_cross(a, matrix + 8, axis);
        scalar = 0.0f;
    }
    const float norm = sqrtf(scalar*scalar + arm_dot(axis, axis));
    if (!isfinite(norm) || norm <= 0.0f) return -1;
    scalar /= norm;
    for (unsigned i = 0; i < 3u; ++i) axis[i] /= norm;
    for (unsigned column = 0; column < 3u; ++column) {
        float *basis = matrix + 4u*column;
        float t[3], u[3];
        arm_cross(axis, basis, t);
        arm_cross(axis, t, u);
        for (unsigned i = 0; i < 3u; ++i) basis[i] += 2.0f*(scalar*t[i] + u[i]);
    }
    return 0;
}

int recvx_player_arm_follow(float shoulder[16], float elbow[16], float wrist[16], const float target[3])
{
    return recvx_player_arm_follow_pole(shoulder, elbow, wrist, target, NULL);
}

int recvx_player_arm_follow_pole(float shoulder[16], float elbow[16], float wrist[16], const float target[3],
    const float *pole)
{
    if (!shoulder || !elbow || !wrist || !target) return -1;
    float upper[3], lower[3], reach[3], move[3];
    for (unsigned i = 0; i < 3u; ++i) {
        upper[i] = elbow[12u+i] - shoulder[12u+i];
        lower[i] = wrist[12u+i] - elbow[12u+i];
        reach[i] = target[i] - shoulder[12u+i];
        move[i] = target[i] - wrist[12u+i];
    }
    if (arm_dot(move, move) <= 0.00000001f) return 0;
    float upper_len = sqrtf(arm_dot(upper, upper)), lower_len = sqrtf(arm_dot(lower, lower));
    const float distance = sqrtf(arm_dot(reach, reach));
    if (!isfinite(upper_len) || !isfinite(lower_len) || !isfinite(distance) ||
        upper_len < 0.0001f || lower_len < 0.0001f) return -1;

    float next_upper[3], next_lower[3];
    if (distance < 0.0001f) {
        const float length = (upper_len + lower_len)*0.5f;
        for (unsigned i = 0; i < 3u; ++i) next_upper[i] = upper[i]*(length/upper_len);
    } else {
        for (unsigned i = 0; i < 3u; ++i) reach[i] /= distance;
        float bend[3];
        const float *guide = pole ? pole : upper;
        const float projection = arm_dot(guide, reach);
        for (unsigned i = 0; i < 3u; ++i) bend[i] = guide[i] - projection*reach[i];
        if (arm_dot(bend, bend) < 0.00000001f) {
            arm_cross(shoulder + 8, reach, bend);
            if (arm_dot(bend, bend) < 0.00000001f) arm_cross(shoulder + 4, reach, bend);
        }
        if (arm_unit(bend)) return -1;

        /* Some target rigs are shorter than the source two-hand reach. Extend
         * both segments proportionally only past their combined length. */
        const float length = upper_len + lower_len;
        float along, height = 0.0f;
        if (distance >= length) {
            along = distance*(upper_len/length);
        } else if (distance <= fabsf(upper_len - lower_len)) {
            const float fold = 0.5f*(length + distance);
            along = upper_len >= lower_len ? fold : distance - fold;
        } else {
            along = (distance*distance + upper_len*upper_len - lower_len*lower_len)/(2.0f*distance);
            const float height_squared = upper_len*upper_len - along*along;
            height = sqrtf(fmaxf(0.0f, height_squared));
        }
        for (unsigned i = 0; i < 3u; ++i) next_upper[i] = along*reach[i] + height*bend[i];
    }
    for (unsigned i = 0; i < 3u; ++i)
        next_lower[i] = target[i] - (shoulder[12u+i] + next_upper[i]);
    float next_shoulder[16], next_elbow[16];
    memcpy(next_shoulder, shoulder, sizeof(next_shoulder));
    memcpy(next_elbow, elbow, sizeof(next_elbow));
    if (arm_swing(next_shoulder, upper, next_upper) || arm_swing(next_elbow, lower, next_lower)) return -1;
    for (unsigned i = 0; i < 3u; ++i) next_elbow[12u+i] = shoulder[12u+i] + next_upper[i];
    memcpy(shoulder, next_shoulder, sizeof(next_shoulder));
    memcpy(elbow, next_elbow, sizeof(next_elbow));
    memcpy(wrist + 12, target, 3u*sizeof(float));
    return 0;
}

int recvx_player_weapon_flags(unsigned weapon, uint32_t *flags)
{
    static const uint32_t table[23] = {
        0x00000000u,0x00000000u,0x44000100u,0x10004086u,0x10004086u,
        0x100042C6u,0x90004014u,0x10004804u,0x10004844u,0x10004804u,
        0x20002108u,0x9B801004u,0x100000C4u,0x100000ACu,0x20000404u,
        0x20000404u,0x20000404u,0x20000404u,0x20000024u,0x20002108u,
        0x23800005u,0x10000040u,0x10000004u
    };
    if (!flags || weapon >= 23u) return -1;
    *flags = table[weapon];
    return 0;
}

int recvx_player_pouch_inactive(uint32_t weapon_flags, uint8_t mode0, uint8_t mode1,
    RecvxPlayerPouchState *pouch, uint32_t node_flags[4])
{
    if(!pouch || !node_flags)return -1;
    if(!(weapon_flags & 0x800u))return 0;
    if(mode0==1 && mode1!=0)return 1;
    for(unsigned i=0;i<4;++i)node_flags[i]&=~2u;
    pouch->arm_dl=pouch->arm_dr=pouch->arm_al=pouch->arm_ar=0;
    pouch->mode=0;
    return 0;
}

int recvx_player_angle_order(const int32_t input[3], int to_yzx, int32_t output[3])
{
    if(!input || !output || (to_yzx!=0 && to_yzx!=1))return -1;
    float s[3],c[3],result[3];
    for(unsigned i=0;i<3;++i)if(recvx_player_sincos(input[i],&s[i],&c[i]))return -1;
    if(to_yzx) {
        const float b=s[2]*s[1];
        result[0]=10430.381f*atan2f(c[2]*s[0]-b*c[0],c[2]*c[0]+b*s[0]);
        result[1]=10430.381f*atan2f(s[1],c[2]*c[1]);
        result[2]=10430.381f*asinf(s[2]*c[1]);
    } else {
        const float b=s[1]*s[2];
        result[0]=10430.381f*atan2f(c[1]*s[0]+b*c[0],c[1]*c[0]-b*s[0]);
        result[1]=10430.381f*asinf(s[1]*c[2]);
        result[2]=10430.381f*atan2f(s[2],c[1]*c[2]);
    }
    int32_t staged[3];
    for(unsigned i=0;i<3;++i){if(!isfinite(result[i]))return -1;staged[i]=(int32_t)result[i];}
    memcpy(output,staged,sizeof(staged));return 0;
}

int recvx_player_sincos(int32_t angle, float *sine, float *cosine)
{
    if(!sine || !cosine || sine==cosine)return -1;
    const uint32_t bits=(uint32_t)angle;
    const unsigned index=bits&16383u;
    /* Evaluate only the two selected entries of _Make_SinTable, avoiding a
     * mutable global cache while preserving its float argument arithmetic. */
    const float low=sinf(0.0000958738f*(float)index);
    const float high=sinf(0.0000958738f*(float)(16383u-index));
    float s=(bits&0x4000u) ? high : low;
    float c=(bits&0x4000u) ? -low : high;
    if(bits&0x8000u){s=-s;c=-c;}
    *sine=s;*cosine=c;return 0;
}

static int player_subpack_flag(const uint32_t *flags,unsigned bit)
{
    return (flags[bit/32u] & (0x80000000u >> (bit&31u))) != 0;
}
#include "player_subpack_source.inc"

int recvx_player_subpack(unsigned player_id, const uint32_t *event_flags,
    unsigned word_count, uint32_t *game_flags)
{
    if(!game_flags || player_id>3)return -1;
    if(player_id!=3u && (!event_flags || !word_count))return -1;
    player_subpack_source(player_id,event_flags,game_flags);
    return 0;
}

int recvx_player_speed_position(const float position[3], int32_t angle_y,
    int32_t relative_angle, float speed, float output[3])
{
    if (!position || !output || !isfinite(speed)) return -1;
    for (unsigned axis = 0; axis < 3; ++axis)
        if (!isfinite(position[axis])) return -1;
    const unsigned angle = ((uint32_t)angle_y + (uint32_t)relative_angle) & 65535u;
    const float radians = (float)angle * 0.00009587379924f;
    float staged[3] = {position[0] - speed * sinf(radians), position[1],
                       position[2] - speed * cosf(radians)};
    for (unsigned axis = 0; axis < 3; ++axis)
        if (!isfinite(staged[axis])) return -1;
    memcpy(output, staged, sizeof(staged));
    return 0;
}

static unsigned player_step_group(const RecvxPlayerPadState *state)
{
    if (state->mode1 != 0u) return 0u;
    if (state->mode2 >= 3u && state->mode2 <= 5u) return 3u; /* bhCPM2_act_wlk */
    if (state->mode2 >= 9u && state->mode2 <= 11u) return 9u; /* bhCPM2_act_bak */
    return 0u;
}

int recvx_player_pad_state(RecvxPlayerPadState *state, uint32_t pad_on, uint32_t pad_old)
{
    if (!state) return -1;
    const unsigned previous = player_step_group(state);
    source_bhControlPlayerPad(state, pad_on, pad_old);
    /* A held direction can survive a modal or scripted handoff. Only
     * variants of the same step may continue the previous motion phase. */
    const unsigned next = player_step_group(state);
    if (next && next != previous) state->mode3 = 0;
    return 0;
}

int recvx_player_basic_turn(uint8_t mode2, int32_t angle_y, uint8_t damage_level,
    uint32_t game_flags, uint32_t status_flags, uint32_t pad_on,
    int32_t pad_dx, int32_t pad_ax, int32_t *output_angle,
    float *output_rate, int32_t *motion_add)
{
    if(!output_angle || !output_rate || !motion_add || damage_level>2 ||
        pad_dx < -128 || pad_dx>127 || pad_ax < -128 || pad_ax>127) return -1;
    if(mode2>5 && (mode2<9 || mode2>11)) return 1;
    float rate;
    if(!(game_flags&0x40u) || (status_flags&0x30u))
        rate=damage_level==2 ? 0.8f : 1.0f;
    else {
        rate=0.0078125f*fabsf((float)((pad_on&0xCu) ? pad_dx : pad_ax));
        if(damage_level==2) rate*=0.8f;
    }
    int delta=0;int32_t add=*motion_add;
    if(mode2==1 || mode2==2) {
        delta=(int)(182.04445f*(7.2f*rate));
        add=mode2==1 ? -65536 : 65536;
    } else if(mode2==4 || mode2==5 || mode2==10 || mode2==11)
        delta=(int)(182.04445f*(4.0f*rate));
    if(mode2==1 || mode2==4 || mode2==10) delta=-delta;
    const int64_t angle=(int64_t)angle_y+delta;
    if(angle<INT32_MIN || angle>INT32_MAX) return -1;
    *output_angle=(int32_t)angle;*output_rate=rate;*motion_add=add;
    return 0;
}

int recvx_player_frame_remap(uint32_t old_count, uint32_t new_count,
    int32_t frame, int32_t *output)
{
    if(!output || !old_count || !new_count || old_count>32767 || new_count>32767)
        return -1;
    return source_bhGetFrameNum(old_count, new_count, frame, output);
}
