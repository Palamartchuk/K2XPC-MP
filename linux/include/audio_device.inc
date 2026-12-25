// The sound device on Linux, part of audio_out.cpp: an SDL audio stream (PipeWire, PulseAudio or ALSA). SDL's own thread takes what the stream holds whenever the device asks for more, in steps of
// `period` frames; what is still in the stream is the padding that the clock follows. SDL changes the stream's format and moves it to another device by itself.
#include "sdl_start.h"
static std::atomic<bool> device_changed{ false }; // SDL moves the stream by itself
struct Devices { bool ok; Devices() : ok(sdl_start(SDL_INIT_AUDIO)) { if (!ok) kz_log("audio: %s", SDL_GetError()); } explicit operator bool() const { return ok; } };
static void sound_thread(bool on) { if (on) SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_TIME_CRITICAL); }
static int channels_of(SDL_AudioDeviceID d, int* period) { SDL_AudioSpec s{}; int n = 0; if (!SDL_GetAudioDeviceFormat(d, &s, &n)) return 0; if (period && n > 0 && s.freq > 0) *period = (int)((long long)n * RATE / s.freq); return s.channels; }
struct Device {
    SDL_AudioStream* s = nullptr; UINT32 size = RATE / 10; int ch = 2, period = 512; double latency = 0; ~Device() { stop(); }
    bool open(Devices&) {
        stop(); SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "512"); const int have = channels_of(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr); ch = have >= 8 ? 8 : have >= 6 ? 6 : have == 4 ? 4 : 2; SDL_AudioSpec want{ SDL_AUDIO_F32, ch, RATE }; // SDL's order of 6 and 8 channels is Windows' order
        s = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &want, nullptr, nullptr); if (!s) return false; channels_of(SDL_GetAudioStreamDevice(s), &period); period = std::clamp(period, 64, 4096); size = (UINT32)std::max(RATE / 10, period * 4);
        latency = (double)period / RATE; const char* n = SDL_GetAudioDeviceName(SDL_GetAudioStreamDevice(s)); kz_log("audio: %s, %s: %d channels, period %.1f ms", SDL_GetCurrentAudioDriver(), n ? n : "?", ch, period * 1e3 / RATE); return true;
    }
    bool start() { return SDL_ResumeAudioStreamDevice(s); } void stop() { if (s) SDL_DestroyAudioStream(s); s = nullptr; }
    bool padding(UINT32& p) { if (!s) return false; const int n = SDL_GetAudioStreamQueued(s); if (n < 0) return false; p = (UINT32)n / (4 * ch); return true; }
    bool write(const float* d, UINT32 n) { static const std::vector<float> none(BLOCK * BUS); const int bytes = (int)n * ch * 4; if (d) return SDL_PutAudioStreamData(s, d, bytes); for (int left = bytes; left > 0;) { const int k = std::min(left, (int)(none.size() * 4) / (ch * 4) * (ch * 4)); if (!SDL_PutAudioStreamData(s, none.data(), k)) return false; left -= k; } return true; }
};
int audio_device_channels() {
    if (static const char* e = getenv("KZ_AUDIO_CHANNELS"); e) return atoi(e) >= 8 ? 8 : atoi(e) >= 6 ? 6 : 2; // tests: what the game is told, whatever the device has
    if (!sdl_start(SDL_INIT_AUDIO)) return 2; const int ch = channels_of(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr); return ch >= 8 ? 8 : ch >= 6 ? 6 : 2;
}
