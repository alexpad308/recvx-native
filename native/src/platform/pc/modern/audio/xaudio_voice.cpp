#include "platform/pc/modern/audio/xaudio_voice.h"
#include "host/audio/output_settings.h"
#include <windows.h>
#include <xaudio2.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <array>
#include <new>
#include <mutex>

namespace recvx
{
namespace {
struct PcmDevice {
    IXAudio2 *engine=nullptr;
    IXAudio2MasteringVoice *master=nullptr;
    IXAudio2SubmixVoice *mix=nullptr;
    uint64_t generation=0;
    ~PcmDevice() {
        if(mix)mix->DestroyVoice();
        if(master)master->DestroyVoice();
        if(engine){engine->StopEngine();engine->Release();}
    }
};
std::mutex pcm_device_mutex;
std::weak_ptr<PcmDevice> pcm_device;
uint64_t pcm_device_generation;
int pcm_sound_mode;
int native_output=-1; // No host preference for isolated source consumers.
bool scene_muted=false;

HRESULT apply_sound_mode(PcmDevice &device,int mode)
{
    const float stereo[4]={1,0,0,1},mono[4]={0.5f,0.5f,0.5f,0.5f};
    return device.mix->SetOutputMatrix(device.master,2,2,mode ? mono : stereo);
}

std::shared_ptr<PcmDevice> acquire_pcm_device(HRESULT &result)
{
    std::lock_guard<std::mutex> lock(pcm_device_mutex);
    if(auto current=pcm_device.lock()){result=S_OK;return current;}
    auto device=std::make_shared<PcmDevice>();
    result=XAudio2Create(&device->engine);
    if(SUCCEEDED(result))result=device->engine->CreateMasteringVoice(&device->master,2,48000);
    if(SUCCEEDED(result))result=device->engine->CreateSubmixVoice(&device->mix,2,48000);
    if(SUCCEEDED(result))result=apply_sound_mode(*device,native_output<0?pcm_sound_mode:native_output);
    if(SUCCEEDED(result) && scene_muted)result=device->mix->SetVolume(0.0f);
    if(FAILED(result))return {};
    device->generation=++pcm_device_generation;
    pcm_device=device;
    fprintf(stderr,"PCM shared device created: generation=%llu master=stereo48000 source-voices=independent\n",
        (unsigned long long)device->generation);
    return device;
}
}
struct PcmVoice::State : IXAudio2VoiceCallback, IXAudio2EngineCallback
{
    std::shared_ptr<PcmDevice> device;
    IXAudio2 *engine = nullptr;
    IXAudio2Voice *master = nullptr;
    IXAudio2SourceVoice *voice = nullptr;
    HANDLE event = nullptr;
    bool com = false, registered = false;
    std::vector<int16_t> buffer;
    struct QueuedBuffer {
        std::vector<int16_t> pcm;
        std::atomic<bool> done{true};
    };
    std::array<QueuedBuffer,16> queue;
    bool queued_mode = false, queue_started = false;
    unsigned rate = 0;
    std::atomic<unsigned> completed{0};
    unsigned submitted = 0;
    unsigned channels = 1;
    std::atomic<HRESULT> failure{S_OK};
    void STDMETHODCALLTYPE OnVoiceProcessingPassStart(UINT32) override
    {
    }
    void STDMETHODCALLTYPE OnVoiceProcessingPassEnd() override
    {
    }
    void STDMETHODCALLTYPE OnStreamEnd() override
    {
    }
    void STDMETHODCALLTYPE OnBufferStart(void *) override
    {
    }
    void STDMETHODCALLTYPE OnLoopEnd(void *) override
    {
    }
    void STDMETHODCALLTYPE OnBufferEnd(void *context) override
    {
        ++completed;
        if (context)
            static_cast<QueuedBuffer *>(context)->done.store(true, std::memory_order_release);
        SetEvent(event);
    }
    void STDMETHODCALLTYPE OnVoiceError(void *, HRESULT code) override
    {
        failure = code;
        SetEvent(event);
    }
    void STDMETHODCALLTYPE OnProcessingPassStart() override
    {
    }
    void STDMETHODCALLTYPE OnProcessingPassEnd() override
    {
    }
    void STDMETHODCALLTYPE OnCriticalError(HRESULT code) override
    {
        failure = code;
        SetEvent(event);
    }
    ~State()
    {
        if (voice)
            voice->DestroyVoice();
        if (engine && registered) engine->UnregisterForCallbacks(this);
        device.reset();
        if (event)
            CloseHandle(event);
        if (com)
            CoUninitialize();
    }
};
PcmVoice::PcmVoice() = default;
PcmVoice::~PcmVoice() = default;
uint64_t PcmVoice::device_generation() const { return state && state->device ? state->device->generation : 0; }
bool PcmVoice::open(uint32_t rate, std::string &error, unsigned channels)
{
    error.clear();
    if (state || rate < 8000 || rate > 48000 || (channels != 1 && channels != 2))
    {
        error = "PCM voice already open or invalid source rate";
        return false;
    }
    auto next = std::make_unique<State>();
    next->channels = channels;
    next->rate = rate;
    const HRESULT com_result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    next->com = SUCCEEDED(com_result);
    if (FAILED(com_result) && com_result != RPC_E_CHANGED_MODE)
    {
        error = "Audio COM initialization failed";
        return false;
    }
    next->event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HRESULT result = next->event ? S_OK : E_FAIL;
    if(SUCCEEDED(result))next->device=acquire_pcm_device(result);
    if(next->device) {
        next->engine=next->device->engine;
        next->master=next->device->mix;
    }
    if (SUCCEEDED(result))
    {
        result = next->engine->RegisterForCallbacks(next.get());
        next->registered = SUCCEEDED(result);
    }
    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = static_cast<WORD>(channels);
    format.nSamplesPerSec = rate;
    format.wBitsPerSample = 16;
    format.nBlockAlign = static_cast<WORD>(2 * channels);
    format.nAvgBytesPerSec = rate * 2 * channels;
    if (SUCCEEDED(result)) {
        XAUDIO2_SEND_DESCRIPTOR send={0,next->master};
        XAUDIO2_VOICE_SENDS sends={1,&send};
        result = next->engine->CreateSourceVoice(&next->voice, &format, 0, 1.0f, next.get(),&sends);
    }
    if (SUCCEEDED(result))
    {
        const float center[2] = {1.0f, 1.0f};
        const float stereo[4] = {1.0f, 0.0f, 0.0f, 1.0f};
        result = next->voice->SetOutputMatrix(next->master, channels, 2,
                                              channels == 1 ? center : stereo);
    }
    if (FAILED(result))
    {
        char message[100];
        snprintf(message, sizeof(message), "XAudio2 open failed: 0x%08lx", result);
        error = message;
        return false;
    }
    state = std::move(next);
    return true;
}
bool PcmVoice::play(const std::vector<int16_t> &pcm, float gain, std::string &error)
{
    return play_impl(pcm, gain, error, true);
}
bool PcmVoice::play_paused(const std::vector<int16_t> &pcm, float gain, std::string &error)
{
    return play_impl(pcm, gain, error, false);
}
bool PcmVoice::play_loop(const std::vector<int16_t> &pcm, float gain, uint32_t begin,
                         uint32_t end, std::string &error)
{
    if (begin >= end) { error="Invalid PCM loop range"; return false; }
    return play_impl(pcm,gain,error,true,begin,end);
}
bool PcmVoice::play_impl(const std::vector<int16_t> &pcm, float gain,
                         std::string &error, bool start, uint32_t loop_begin, uint32_t loop_end)
{
    error.clear();
    if (!healthy() || state->queued_mode || pcm.empty() || pcm.size() % state->channels ||
        pcm.size() / state->channels > 48000 * 120 || !std::isfinite(gain) || gain < 0 || gain > 1 ||
        (loop_end && (loop_begin >= loop_end || loop_end > pcm.size()/state->channels)))
    {
        error = "Invalid PCM submission or unavailable output device";
        return false;
    }
    XAUDIO2_VOICE_STATE status{};
    state->voice->GetState(&status);
    if (status.BuffersQueued)
    {
        error = "Voice buffer is still in use";
        return false;
    }
    state->voice->Stop();
    state->buffer = pcm;
    ResetEvent(state->event);
    XAUDIO2_BUFFER buffer{};
    // Keep the voice stream open for later one-shot buffers. END_OF_STREAM
    // resets XAudio2 SamplesPlayed; completion is tracked by OnBufferEnd.
    buffer.Flags = 0;
    buffer.AudioBytes = static_cast<UINT32>(pcm.size() * sizeof(int16_t));
    buffer.pAudioData = reinterpret_cast<const BYTE *>(state->buffer.data());
    if (loop_end) {
        buffer.LoopBegin=loop_begin; buffer.LoopLength=loop_end-loop_begin;
        buffer.LoopCount=XAUDIO2_LOOP_INFINITE;
    }
    HRESULT result = state->voice->SetVolume(gain);
    if (SUCCEEDED(result))
        result = state->voice->SubmitSourceBuffer(&buffer);
    if (SUCCEEDED(result))
        ++state->submitted;
    if (SUCCEEDED(result) && start)
        result = state->voice->Start();
    if (FAILED(result))
    {
        error = "XAudio2 submit/start failed";
        state->failure = result;
        return false;
    }
    return true;
}
bool PcmVoice::resume(std::string &error)
{
    error.clear();
    if (!healthy())
    {
        error = "Unavailable output device";
        return false;
    }
    const HRESULT result = state->voice->Start();
    if (FAILED(result))
    {
        state->failure = result;
        error = "XAudio2 resume failed";
        return false;
    }
    return true;
}
bool PcmVoice::pause(std::string &error)
{
    error.clear();
    if (!healthy()) { error="Unavailable output device";return false; }
    const HRESULT result=state->voice->Stop();
    if (FAILED(result)) {
        state->failure=result;error="XAudio2 pause failed";return false;
    }
    return true;
}
bool PcmVoice::queue(const std::vector<int16_t> &pcm, std::string &error)
{
    return queue_result(pcm, error) == PcmSubmitResult::accepted;
}
PcmSubmitResult PcmVoice::queue_result(const std::vector<int16_t> &pcm, std::string &error)
{
    error.clear();
    if (!healthy()) {
        error = "Invalid queued PCM submission or unavailable output device";
        return PcmSubmitResult::failed;
    }
    if ((!state->queued_mode && state->submitted) || pcm.empty() ||
        pcm.size() % state->channels || pcm.size()/state->channels > state->rate*10u) {
        error = "Invalid queued PCM submission or unavailable output device";
        return PcmSubmitResult::invalid;
    }
    State::QueuedBuffer *slot = nullptr;
    for (auto &candidate : state->queue)
        if (candidate.done.load(std::memory_order_acquire)) {slot=&candidate; break;}
    if (!slot) {error="PCM queue full"; return PcmSubmitResult::waiting;}
    try {slot->pcm=pcm;}
    catch (const std::bad_alloc &) {error="PCM queue allocation failed"; return PcmSubmitResult::failed;}
    XAUDIO2_BUFFER buffer{};
    buffer.AudioBytes=static_cast<UINT32>(slot->pcm.size()*sizeof(int16_t));
    buffer.pAudioData=reinterpret_cast<const BYTE *>(slot->pcm.data());
    buffer.pContext=slot;
    slot->done.store(false,std::memory_order_release);
    const HRESULT result=state->voice->SubmitSourceBuffer(&buffer);
    if (FAILED(result)) {
        slot->done.store(true,std::memory_order_release);
        state->failure=result;
        error="XAudio2 queue submission failed";
        return PcmSubmitResult::failed;
    }
    ++state->submitted;
    state->queued_mode=true;
    return PcmSubmitResult::accepted;
}
bool PcmVoice::start_queue(float gain, std::string &error)
{
    error.clear();
    if (!healthy() || !state->queued_mode || state->queue_started ||
        !std::isfinite(gain) || gain<0 || gain>1) {
        error="Invalid PCM queue start";
        return false;
    }
    HRESULT result=state->voice->SetVolume(gain);
    if (SUCCEEDED(result)) result=state->voice->Start();
    if (FAILED(result)) {
        state->failure=result;
        error="XAudio2 queue start failed";
        return false;
    }
    state->queue_started=true;
    return true;
}
bool PcmVoice::set_volume(float gain, std::string &error)
{
    error.clear();
    if (!healthy() || !std::isfinite(gain) || gain < 0 || gain > 1)
    {
        error = "Invalid PCM volume or unavailable output device";
        return false;
    }
    const HRESULT result = state->voice->SetVolume(gain);
    if (FAILED(result))
    {
        state->failure = result;
        error = "XAudio2 volume update failed";
        return false;
    }
    return true;
}
bool PcmVoice::set_stereo_gain(float left, float right, std::string &error)
{
    error.clear();
    if (!healthy() || state->channels != 2 || !std::isfinite(left) ||
        !std::isfinite(right) || left < 0 || right < 0 || left > 16 || right > 16) {
        error = "Invalid stereo gain or unavailable output device";
        return false;
    }
    const float matrix[4] = {left, 0, 0, right};
    const HRESULT result = state->voice->SetOutputMatrix(state->master, 2, 2, matrix);
    if (FAILED(result)) {
        state->failure = result;
        error = "XAudio2 stereo gain update failed";
        return false;
    }
    return true;
}
bool PcmVoice::wait(uint32_t milliseconds, std::string &error)
{
    error.clear();
    if (!healthy() || milliseconds > 10000)
    {
        error = "Invalid PCM wait or device failure";
        return false;
    }
    const auto start = GetTickCount64();
    for (;;)
    {
        XAUDIO2_VOICE_STATE status{};
        state->voice->GetState(&status);
        if (!healthy())
        {
            error = "XAudio2 device failed during playback";
            return false;
        }
        if (!status.BuffersQueued && state->completed.load() >= state->submitted)
            return true;
        const auto elapsed = GetTickCount64() - start;
        if (elapsed >= milliseconds ||
            WaitForSingleObject(state->event, milliseconds - static_cast<DWORD>(elapsed)) !=
                WAIT_OBJECT_0)
        {
            error = "PCM playback completion timeout";
            return false;
        }
    }
}
void PcmVoice::stop()
{
    // DestroyVoice waits for the audio thread to release the buffer. Do not
    // clear/replace storage immediately after asynchronous FlushSourceBuffers.
    if (state && state->voice)
    {
        state->voice->DestroyVoice();
        state->voice = nullptr;
        state->buffer.clear();
        for (auto &slot : state->queue) slot.pcm.clear();
    }
}
uint64_t PcmVoice::played_samples() const
{
    XAUDIO2_VOICE_STATE status{};
    if (state && state->voice)
        state->voice->GetState(&status);
    return status.SamplesPlayed;
}
unsigned PcmVoice::completed_buffers() const
{
    return state ? state->completed.load() : 0;
}
bool PcmVoice::healthy() const
{
    return state && state->voice && SUCCEEDED(state->failure.load());
}
} // namespace recvx

extern "C" int recvx_pcm_scene_mute(int muted)
{
    std::lock_guard<std::mutex> lock(recvx::pcm_device_mutex);
    if(recvx::scene_muted==(muted!=0))return 0;
    if(auto device=recvx::pcm_device.lock())
        if(FAILED(device->mix->SetVolume(muted?0.0f:1.0f)))return -1;
    recvx::scene_muted=muted!=0;
    return 0;
}

extern "C" int recvx_pcm_native_output(int mono)
{
    if(mono!=0 && mono!=1)return -1;
    std::lock_guard<std::mutex> lock(recvx::pcm_device_mutex);
    if(mono==recvx::native_output)return 0;
    if(auto device=recvx::pcm_device.lock())
        if(FAILED(recvx::apply_sound_mode(*device,mono)))return -1;
    recvx::native_output=mono;
    return 0;
}

extern "C" int recvx_pcm_sound_mode_set(int mode)
{
    if(mode!=0 && mode!=1)return -1;
    std::lock_guard<std::mutex> lock(recvx::pcm_device_mutex);
    if(recvx::native_output<0) {
        if(auto device=recvx::pcm_device.lock())
            if(FAILED(recvx::apply_sound_mode(*device,mode)))return -1;
    }
    recvx::pcm_sound_mode=mode;return 0;
}
extern "C" int recvx_pcm_sound_mode(void)
{
    std::lock_guard<std::mutex> lock(recvx::pcm_device_mutex);
    return recvx::pcm_sound_mode;
}
