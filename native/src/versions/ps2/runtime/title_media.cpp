#include "versions/ps2/runtime/title_media.h"
#include "versions/ps2/runtime/runtime_fault.h"
#include "versions/ps2/runtime/title_state.h"
extern "C" {
#include "versions/ps2/input/pad_original.h"
}
#include "versions/ps2/runtime/title_state_host.h"
#include "versions/ps2/input/vibration.h"
#include "versions/ps2/content/title_adx.h"
#include "versions/ps2/content/adx_lifecycle.h"
#include "platform/pc/modern/audio/xaudio_voice.h"
#include "platform/pc/modern/input/vibration.h"
#include "platform/pc/modern/input/input.h"
#include <cstdio>
#include <memory>

namespace
{
RecvxDisc *source;
std::unique_ptr<recvx::PcmVoice> voice;
bool volume_set;
RecvxTitleVoiceSource plate_source;
const void *plate_owner;
uint64_t title_frames;
RecvxPs2Vibration vibration;
bool motor_owned;
int native_vibration=-1;
unsigned vibration_input_revision;

void motor(uint16_t level)
{
    const int result = recvx_pc_vibration_output(level);
    if (result < 0) {
        if(recvx_fault_decide(RECVX_FAULT_PAD_WRITE,unsigned(level!=0))!=RECVX_FAULT_OMIT)
            recvx_title_required("Controller actuator output failed");
        if(level && motor_owned && recvx_pc_vibration_output(0)<0)
            (void)recvx_fault_decide(RECVX_FAULT_PAD_WRITE,0);
        motor_owned=false;
        return;
    }
    motor_owned = result == 1 && level != 0;
}
} // namespace

int recvx_title_media_open(RecvxDisc *disc)
{
    if (source || !disc)
        return 0;
    source = disc;
    volume_set = false;
    vibration = {};
    motor_owned = false;
    return 1;
}
void recvx_title_media_plate(RecvxTitleVoiceSource resolve, const void *owner)
{
    plate_source = resolve;
    plate_owner = owner;
}
void recvx_title_media_close(void)
{
    // Clear ownership before device calls so fail-fast cleanup cannot recurse.
    voice.reset();
    recvx_title_media_plate(nullptr, nullptr);
    source = nullptr;
    recvx_title_vibration_stop();
    recvx_pc_vibration_sync();
    volume_set = false;
}
void SetVolumeAdx2(int slot, int volume)
{
    if (!source || slot != 0 || volume != 0 || voice)
        recvx_title_required("SetVolumeAdx2 unsupported slot/volume/state");
    // AdxVolTbl[0] == 0 dB; do not confuse it with silence.
    volume_set = true;
}
void PlayAdx(int slot, int partition, int file)
{
    if (recvx_adx_runtime_sleeping())
        recvx_title_required("PlayAdx while ADX streams sleeping; wakeup required");
    if (!source || !volume_set || voice || slot != 0 || partition != 3 || file != 3)
        recvx_title_required("PlayAdx unsupported slot/partition/file/state");
    std::vector<int16_t> pcm;
    std::string error;
    auto next = std::make_unique<recvx::PcmVoice>();
    size_t plate_size = 0;
    const auto *plate_adx = plate_source ? plate_source(plate_owner, &plate_size) : nullptr;
    const bool japan = plate_adx != nullptr;
    const bool decoded = japan ?
        (plate_size == 191322u && recvx::decode_title_japanese(
            std::vector<uint8_t>(plate_adx, plate_adx + plate_size), pcm, error)) :
        recvx::load_title_adx(*source, pcm, error);
    if (!decoded || !next->open(48000, error, 2) ||
        !next->play(pcm, 1.0f, error))
    {
        fprintf(stderr, "Title ADX failed: %s\n", error.c_str());
        recvx_title_required("PlayAdx native decode/output failed");
    }
    voice = std::move(next);
    title_frames = pcm.size() / 2u;
    fprintf(stderr, "Title ADX: ADV.AFS[3] frames=%llu channels=2 rate=48000 gain=1 region=%s; "
                    "TEMPORARY scheduling: one decode batch; PS2 chunk/float parity unverified\n",
                    static_cast<unsigned long long>(title_frames), japan ? "jpn" : "usa");
}
void StopAdx(int slot)
{
    if (!source || slot != 0)
        recvx_title_required("StopAdx unsupported slot/state");
    if (voice)
        fprintf(stderr, "Title ADX stopped: frames=%llu buffers=%u\n",
                static_cast<unsigned long long>(voice->played_samples()),
                voice->completed_buffers());
    voice.reset();
}
int recvx_title_adx_wait(void)
{
    std::string error;
    if (!voice || !voice->wait(6000, error) || voice->completed_buffers() != 1 ||
        voice->played_samples() != title_frames)
        return 0;
    fprintf(stderr, "Title ADX completed: frames=%llu buffers=1\n",
            static_cast<unsigned long long>(title_frames));
    return 1;
}
int recvx_title_media_healthy(void)
{
    return source && (!voice || voice->healthy());
}
int recvx_title_media_has_voice(void)
{
    if (!voice)
        return 0;
    if (!voice->healthy())
        return 1;
    const uint64_t played = voice->played_samples();
    const unsigned completed = voice->completed_buffers();
    return played < title_frames || completed == 0 ? 1 : 0;
}
// One preference for Title, events, weapons and actors. Keep the old
// serialized field separate from the host and retain it for source-only runs.
void recvx_title_vibration_enable(int enabled)
{
    native_vibration=enabled!=0;
    if(!native_vibration)recvx_title_vibration_stop();
}
int recvx_title_vibration_enabled(void)
{
    return native_vibration<0 ? sys->vibration!=0 : native_vibration;
}
void recvx_title_vibration_start(void)
{
    if (!source)
        recvx_title_required("Vibration outside Title media session");
    if(!recvx_title_vibration_enabled())return;
    const int ready = recvx_pc_vibration_ready();
    if (ready < 0) {
        if(recvx_fault_decide(RECVX_FAULT_PAD_QUERY,0)!=RECVX_FAULT_OMIT)
            recvx_title_required("Controller actuator query failed");
        return;
    }
    if (!ready) return;
    if (vibration_input_revision != recvx_input_actuator_revision())
        recvx_title_vibration_stop();
    vibration_input_revision = recvx_input_actuator_revision();
    // Audited VibP[16]: flag0 -> VibFlag1, power80; pdVibMxStart
    // chooses level250, time9. Only the large motor is written by act_start.
    // Native policy: isolated Title enables rumble, large motor maps linearly
    // to the selected strong motor. Physical response and 30Hz timing are unverified.
    if (recvx_ps2_vibration_start(&vibration, 16) < 0)
        recvx_title_required("Title vibration pattern invalid");
    fprintf(stderr, "Title vibration: pattern16 large=250 ticks=9; "
                    "Controller mapping/host timing; physical parity unverified\n");
}
void recvx_title_vibration_tick(void)
{
    // Retire the old pad's tail only on actuator change or disconnect.
    if (vibration_input_revision != recvx_input_actuator_revision() ||
        (recvx_input_vibration_port() >= 4 && !recvx_input_worker_motor_ready())) {
        recvx_title_vibration_stop();
        return;
    }
    const unsigned level = recvx_ps2_vibration_tick(&vibration);
    if (level)
        motor(static_cast<uint16_t>(level * 257));
    else if (motor_owned)
        motor(0); // Idle output does not retire source slot19; explicit Stop does.
}
unsigned recvx_title_vibration_active(unsigned slot)
{
    return slot < 20u ? vibration.active[slot] : 0u;
}
void recvx_title_vibration_stop(void)
{
    vibration = {};
    const bool stop = motor_owned;
    motor_owned = false;
    if (stop)
        motor(0);
}

static int game_vibration(unsigned attribute, unsigned pattern)
{
    if (attribute > 2 || pattern >= 32) return -2;
    if (!source || CurrentPortId != 0) return -1;
    // Source attribute2 bypasses EventVibrationMode. The system suppression
    // and configured enable still apply. No connected actuator is nonfatal:
    // StartVibrationEx ignores StartVibration's not-ready return value.
    const char *delivery = "suppressed";
    if (!(sys->ss_flg & 0x400000u) &&
        (EventVibrationMode == 0 || attribute == 2) && recvx_title_vibration_enabled()) {
        const int result = recvx_pc_vibration_ready();
        if (result < 0 && recvx_fault_decide(RECVX_FAULT_PAD_QUERY,1)!=RECVX_FAULT_OMIT)
            return -1;
        delivery = result < 0 ? "device-error" : "no-device";
        if (result == 1) {
            if (vibration_input_revision != recvx_input_actuator_revision())
                recvx_title_vibration_stop();
            vibration_input_revision = recvx_input_actuator_revision();
            const int queued = recvx_ps2_vibration_start(&vibration, pattern);
            if (queued < 0) return -2;
            delivery = queued ? "source-pool-full" : "queued";
        }
    }
    fprintf(stderr, "Gameplay vibration accepted: attribute=%u pattern=%u delivery=%s "
        "owner=shared-title-game-actuator physical-parity=unverified\n", attribute, pattern, delivery);
    return 0;
}

int recvx_title_event_vibration(void *context, unsigned attribute, unsigned pattern)
{
    (void)context;
    if (attribute != 2) return -2;
    return game_vibration(attribute, pattern);
}

int recvx_title_actor_vibration(void *context, unsigned attribute, unsigned pattern)
{
    (void)context;
    if (!((attribute==1 && pattern>=9 && pattern<=12) || (attribute==0 && (pattern==7 || pattern==8)))) return -2;
    return game_vibration(attribute, pattern);
}
int recvx_title_weapon_vibration(void *context,unsigned attribute,unsigned pattern)
{
    (void)context;
    if(attribute!=0)return -2;
    return game_vibration(attribute,pattern);
}
