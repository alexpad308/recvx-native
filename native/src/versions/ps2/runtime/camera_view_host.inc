/* Call-local Ninja services for the complete bhControlCamera body.
 * No live CAM_WORK, NaView, opening/VU register or matrix-stack mutation.
 * XYZ follows the source services; affine W=1 is the D3D host adapter.
 * Hardware clip matrices/register submissions are replaced by the accepted
 * view_projection/depth consumer, as in opening.c; VU rounding is not claimed. */
typedef struct CameraViewVector { float x, y, z; } CameraViewVector;
typedef struct CameraViewWork {
    int32_t pers, ax, ay, az;
    float px, py, pz, ofx, ofy, ofz, ln;
    float *mtx;
    CameraViewVector direction, eye;
} CameraViewWork;
typedef struct CameraViewContext {
    CameraViewWork work;
    float matrix[16];
    RecvxRoomCameraDerived *derived;
    float distance;
    float screen_width, aspect[2];
} CameraViewContext;
static const float camera_view_base[16] = {
    1,0,0,0, 0,-1,0,0, 0,0,-1,0, 0,0,0,1
};
static float *camera_view_target(CameraViewContext *context, float *matrix)
{
    return matrix ? matrix : context->matrix;
}
static void camera_view_unit(CameraViewContext *context, float *matrix)
{
    float *m = camera_view_target(context, matrix);
    memset(m, 0, 16 * sizeof(float));
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}
static void camera_view_set(CameraViewContext *context, float *matrix, const float *source)
{
    memcpy(camera_view_target(context, matrix), source, 16 * sizeof(float));
}
static void camera_view_get(CameraViewContext *context, float *matrix)
{
    memcpy(matrix, context->matrix, 16 * sizeof(float));
}
static void camera_view_translate(CameraViewContext *context, float *matrix,
                                  float x, float y, float z)
{
    float *m = camera_view_target(context, matrix);
    for (unsigned i = 0; i < 3; ++i)
        m[12+i] = ((x*m[i] + y*m[4+i]) + z*m[8+i]) + m[12+i];
}
static void camera_view_rotate(CameraViewContext *context, float *matrix,
                               unsigned a, unsigned b, int32_t angle)
{
    float *m = camera_view_target(context, matrix);
    float s, c;
    recvx_player_sincos(angle, &s, &c);
    for (unsigned i = 0; i < 3; ++i) {
        const float x = m[a*4+i], y = m[b*4+i];
        m[a*4+i] = c*x + s*y;
        m[b*4+i] = -s*x + c*y;
    }
}
static void camera_view_rotate_x(CameraViewContext *c, float *m, int32_t a)
{ camera_view_rotate(c, m, 1, 2, a); }
static void camera_view_rotate_y(CameraViewContext *c, float *m, int32_t a)
{
    float *matrix = camera_view_target(c, m);
    float s, cosine;
    recvx_player_sincos(a, &s, &cosine);
    for (unsigned i = 0; i < 3; ++i) {
        const float x = matrix[i], z = matrix[8+i];
        matrix[i] = cosine*x + (-s)*z;
        matrix[8+i] = s*x + cosine*z;
    }
}
static void camera_view_rotate_z(CameraViewContext *c, float *m, int32_t a)
{ camera_view_rotate(c, m, 0, 1, a); }
static void camera_view_vector(CameraViewContext *context, float *matrix,
                               const CameraViewVector *point, CameraViewVector *output)
{
    const float *m = camera_view_target(context, matrix);
    const CameraViewVector p = *point;
    output->x = (p.x*m[0] + p.y*m[4]) + p.z*m[8];
    output->y = (p.x*m[1] + p.y*m[5]) + p.z*m[9];
    output->z = (p.x*m[2] + p.y*m[6]) + p.z*m[10];
}
static void camera_view_point(CameraViewContext *context, float *matrix,
                              const CameraViewVector *point, CameraViewVector *output)
{
    const float *m = camera_view_target(context, matrix);
    camera_view_vector(context, matrix, point, output);
    output->x += m[12]; output->y += m[13]; output->z += m[14];
}
static void camera_view_perspective(CameraViewContext *context, int32_t angle)
{
    /* njSetPerspective reads the current screen width, including StatusMain's
     * 352-wide preview while an Event resumes before ItemTaskCheck drains.
     * Keep signed half/division order. Ps2CalcScreenCone's corners remain the
     * source's fixed 320x240 even when the current screen is smaller. */
    angle /= 2;
    context->distance = (context->screen_width / 2.0f) / tanf(0.0000958738f * (float)angle);
    const float distance = context->distance;
    static const float corners[4][3] = {
        {-320,-240,0}, {320,-240,0}, {320,240,0}, {-320,240,0}
    };
    /* Ps2SetPlane(cp,next,current): retain normal and position XYZ. The W
     * lanes and VU rsqrt/clip register representation are hardware adapters. */
    for (unsigned i = 0; i < 4; ++i) {
        const float *a = corners[(i+1)%4], *b = corners[i];
        const float normal[3] = {
            a[1]*distance - distance*b[1],
            distance*b[0] - a[0]*distance,
            a[0]*b[1] - a[1]*b[0]
        };
        const float length = sqrtf((normal[0]*normal[0] + normal[1]*normal[1]) +
                                   normal[2]*normal[2]);
        for (unsigned j = 0; j < 3; ++j) {
            context->derived->cone_normal[i][j] = normal[j]/length;
            context->derived->cone_position[i][j] = j == 2 ? -distance : 0.0f;
        }
    }
    float *screen = context->derived->screen_matrix;
    memset(screen, 0, 16 * sizeof(float));
    screen[0] = context->aspect[0]; screen[5] = context->aspect[1]; screen[10] = 1.0f;
    screen[15] = distance;
}

#include "camera_view_source.inc"
