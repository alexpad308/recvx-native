/* Native composition overrides, deliberately independent of PS3 FOV values.
 * Keys are RDX stage/room/case and the zero-based ordinary CUT. Keep source
 * camera/hide/interpolation untouched; all scene draws share the same scope.
 * Add a row only with same-room edge captures and adjacent-view review.
 * At 16:9, x'=zoom*x+shift_x*w and y'=zoom*y+shift_y*w (no image stretching).
 * Evidence: reports/iteration_20261105_native_camera_overrides/README.md;
 * reports/iteration_20261105_display_right_edge/README.md (CUT1 follow areas). */
static uint64_t recvx_native_room_camera_view_key(unsigned cut, bool event_camera, unsigned event_number, bool player_eye_camera, bool shoulder)
{
    if (shoulder) return 0x300000000ull;
    if (event_camera) return uint64_t(event_number) | 0x100000000ull;
    if (player_eye_camera) return uint64_t(cut) | 0x200000000ull;
    return cut;
}

static recvx::QuadRenderer::WorldFraming recvx_native_room_camera_framing(
    unsigned stage, unsigned room, unsigned room_case, unsigned cut, bool event_camera,
    unsigned event_camera_number, bool player_eye_camera, bool shoulder)
{
    if (shoulder || (!event_camera && player_eye_camera)) return {};
    struct Entry {
        unsigned stage, room, room_case, cut;
        recvx::QuadRenderer::WorldFraming framing;
    };
    static constexpr Entry entries[] = {
        // RM0030 entry CUT2: crop the left authored cutaway at 16:9.
        // Evidence: docs/evidence/prison-gate-framing-01-20261116.md.
        {0,3,0,2,{1.16f,-0.14f}},
        // RM0031 return CUT2 has byte-identical camera/hide/follow data.
        // Evidence: docs/evidence/prison-gate-framing-case1-01-20261118.md.
        {0,3,1,2,{1.16f,-0.14f}},
        {1,5,0,1,{1.31f,-0.018f}}, // Both edges across ordinary follow areas; balanced crop.
        {1,5,0,2,{1.10f, 0.10f}}, // Opposite view's right cutaway edge.
        // RM5520 Battle entry CUT3: crop the exposed left edge, keep the right edge fixed.
        // Evidence: docs/evidence/battle-5520-framing-20261217.md.
        {5,52,0,3,{1.10f,-0.10f}},
        // RM6000 entry CUT0: the 16:9 right edge exposes the authored wall end.
        // Uniform crop with a leftward view keeps Claire and the entry ladder.
        // Evidence: docs/evidence/rm6000-entry-framing-01-20261123.md.
        {6,0,0,0,{1.38f,0.36f}},
    };
    if (!event_camera) for (const auto &entry : entries)
        if (entry.stage==stage && entry.room==room && entry.room_case==room_case && entry.cut==cut)
            return entry.framing;
    // RM0020 EVC12, truck explosion. Keep the top of the shot and crop
    // the exposed floor boundary below the case (28684, EVT 0x5b8).
    if (event_camera && stage==0u && room==2u && room_case==0u && event_camera_number==12u)
        return {1.13f,0.0f,-0.12f};
    // RM1050 EVC2 looks through the ceiling. The beams cross the whole
    // image. Bring the draw near plane from 2 to ~16 for this fixed shot.
    if (event_camera && stage==1u && room==5u && room_case==0u && event_camera_number==2u)
        return {1.0f,0.0f,0.0f,8.0f};
    /* RM3080 camera8: the rise from the floor exposes authored hide changes
     * at the 16:9 right edge (keys8/9). One constant uniform crop covers the
     * entire moving shot; source pose, masks and key interpolation stay intact.
     * Renderer applies this only to wider-than-4:3 main scene samples.
     * Evidence: docs/evidence/rm3080-event-framing-01-20261113.md. */
    if (event_camera && stage==3u && room==8u && room_case==0u && event_camera_number==8u)
        return {1.25f,0.0f};
    /* RM5001 camera34 pans across the authored Antarctic BG93 card.
     * User capture shows its top/left/right edges at native16:9. Keep one
     * uniform crop for both keys; preserve source pose, UV animation and hides. */
    if (event_camera && stage==5u && room==0u && room_case==1u && event_camera_number==34u)
        return {1.40f,0.0f};
    return {};
}
