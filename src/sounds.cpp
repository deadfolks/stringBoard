#include "sounds.h"

#include <windows.h>
#include <xaudio2.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace sounds
{
    namespace
    {
        constexpr int rate = 48000;
        constexpr float pi = 3.14159265f;
        constexpr int takes = 4;    // versions of each sound, so a run of pins doesn't machine-gun

        // ---- making the sounds ------------------------------------------------

        struct Random
        {
            uint64_t state;
            explicit Random (uint64_t seed) : state (seed * 0x9e3779b97f4a7c15ull + 7) {}
            float next()    // -1..1
            {
                state ^= state << 13; state ^= state >> 7; state ^= state << 17;
                return (float) (state >> 40) / 8388608.0f - 1.0f;
            }
            float unit() { return next() * 0.5f + 0.5f; }
        };

        struct LowPass
        {
            float a, y = 0;
            explicit LowPass (float hz) : a (1 - std::exp (-2 * pi * hz / rate)) {}
            float operator() (float x) { return y += a * (x - y); }
        };

        // A band of noise around one frequency (RBJ band-pass, 0 dB at the peak).
        struct BandPass
        {
            float b0, b2, a1, a2, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
            BandPass (float hz, float q)
            {
                const float w = 2 * pi * hz / rate, alpha = std::sin (w) / (2 * q), a0 = 1 + alpha;
                b0 = alpha / a0; b2 = -alpha / a0; a1 = -2 * std::cos (w) / a0; a2 = (1 - alpha) / a0;
            }
            float operator() (float x)
            {
                const float y = b0 * x + b2 * x2 - a1 * y1 - a2 * y2;
                x2 = x1; x1 = x; y2 = y1; y1 = y;
                return y;
            }
        };

        // A plucked string that dies quickly: Karplus-Strong with heavy damping.
        struct Pluck
        {
            std::vector<float> loop;
            size_t at = 0;
            float damping;
            Pluck (float hz, float damp, Random& r) : damping (damp)
            {
                LowPass soft (1400);
                loop.resize ((size_t) std::max (2.0f, rate / hz));
                for (auto& s : loop) s = soft (r.next());
            }
            float operator() ()
            {
                const float out = loop[at], next = loop[(at + 1) % loop.size()];
                loop[at] = 0.5f * (out + next) * damping;
                at = (at + 1) % loop.size();
                return out;
            }
        };

        float seconds (size_t i) { return (float) i / rate; }
        float decay (float t, float tau) { return std::exp (-t / tau); }
        float rise (float t, float time) { return std::min (1.0f, t / time); }

        void normalise (std::vector<float>& s, float peak)
        {
            float top = 0;
            for (auto v : s) top = std::max (top, std::abs (v));
            if (top > 0) for (auto& v : s) v *= peak / top;
            for (size_t i = 0; i < 96 && i < s.size(); ++i)    // no click at the very end
                s[s.size() - 1 - i] *= (float) i / 96;
        }

        // A pin pushed into cork: a low, quick thump with a little crunch and a tick.
        void addThud (std::vector<float>& s, size_t start, float pitch, float level, Random& r)
        {
            LowPass crunch (1800), body (6000);
            float phase = 0, last = 0;
            for (size_t i = start; i < s.size(); ++i)
            {
                const float t = seconds (i - start);
                phase += 2 * pi * pitch * (0.7f + 0.3f * decay (t, 0.02f)) / rate;
                const float n = r.next();
                const float thump = std::sin (phase) * decay (t, 0.04f) * rise (t, 0.0015f) * 0.55f;
                const float grit = crunch (n) * decay (t, 0.01f) * 0.4f;
                const float tick = (n - last) * decay (t, 0.0012f) * 0.12f;
                last = n;
                s[i] += body (thump + grit + tick) * level;
            }
        }

        std::vector<float> pin (Random& r, float v)
        {
            std::vector<float> s ((size_t) (0.14f * rate));
            addThud (s, 0, 92 * (1 + 0.08f * v), 1, r);
            normalise (s, 0.5f);
            return s;
        }

        // Yarn drawn off a pin: a soft fibrous rasp, grainy where the fibres catch.
        std::vector<float> pull (Random& r, float v)
        {
            std::vector<float> s ((size_t) (0.24f * rate));
            BandPass fibre (2000 * (1 + 0.1f * v), 0.9f);
            LowPass catches (30);
            float phase = 0;
            for (size_t i = 0; i < s.size(); ++i)
            {
                const float t = seconds (i);
                const float grain = 0.4f + 0.6f * std::min (1.0f, catches (std::abs (r.next())) * 3);
                const float shape = rise (t, 0.04f) * (t < 0.06f ? 1 : decay (t - 0.06f, 0.06f));
                phase += 2 * pi * 150 / rate;
                s[i] = fibre (r.next()) * grain * shape + std::sin (phase) * decay (t, 0.03f) * 0.15f;
            }
            normalise (s, 0.22f);
            return s;
        }

        // A string pulled taut onto a pin: a low, damped twang over a light swish and a soft thud.
        std::vector<float> tie (Random& r, float v)
        {
            std::vector<float> s ((size_t) (0.4f * rate));
            Pluck yarn (120 * (1 + 0.06f * v), 0.975f, r);
            BandPass swish (3000, 1.0f);
            LowPass wool (2200);
            for (size_t i = 0; i < s.size(); ++i)
            {
                const float t = seconds (i);
                s[i] = wool (yarn() * decay (t, 0.12f)) * 0.9f + swish (r.next()) * decay (t, 0.02f) * 0.1f;
            }
            addThud (s, 0, 110, 0.35f, r);
            normalise (s, 0.42f);
            return s;
        }

        // A string cut: a dry snap and a tiny high pluck.
        std::vector<float> cut (Random& r, float v)
        {
            std::vector<float> s ((size_t) (0.12f * rate));
            BandPass snap (3000 * (1 + 0.08f * v), 1.5f);
            Pluck end (260, 0.9f, r);
            for (size_t i = 0; i < s.size(); ++i)
            {
                const float t = seconds (i);
                s[i] = snap (r.next()) * decay (t, 0.008f) * 0.6f + end() * decay (t, 0.04f) * 0.25f;
            }
            normalise (s, 0.38f);
            return s;
        }

        // Tape: little cracks coming faster as it tears off the roll, then pressed down.
        std::vector<float> crackle (Random& r, float v, float length, float startRate, float endRate, bool press)
        {
            std::vector<float> s ((size_t) ((length + (press ? 0.08f : 0)) * rate));
            BandPass crack (2600 * (1 + 0.1f * v), 1.4f), hiss (4200, 0.8f);
            for (size_t i = 0; i < s.size(); ++i)
            {
                const float t = seconds (i);
                float x = 0;
                if (t < length)
                {
                    const float along = t / length;
                    const float perSecond = startRate + (endRate - startRate) * along;
                    if (r.unit() < perSecond / rate) x = (0.3f + 0.7f * r.unit()) * (r.next() < 0 ? -1 : 1);
                    x += r.next() * 0.04f;    // the hiss of glue letting go
                }
                s[i] = crack (x) * 2 + hiss (x) * 0.5f;
            }
            if (press) addThud (s, (size_t) (length * rate), 150, 0.5f, r);
            normalise (s, 0.36f);
            return s;
        }

        std::vector<float> make (Cue cue, Random& r, float v)
        {
            switch (cue)
            {
                case Cue::pin:  return pin (r, v);
                case Cue::pull: return pull (r, v);
                case Cue::tie:  return tie (r, v);
                case Cue::cut:  return cut (r, v);
                case Cue::tape: return crackle (r, v, 0.24f, 300, 2500, true);
                case Cue::peel: return crackle (r, v, 0.16f, 1800, 900, false);
            }
            return {};
        }

        // ---- playing them -------------------------------------------------------

        constexpr int cueCount = 6;
        std::array<std::array<std::vector<float>, takes>, cueCount> made;
        ComPtr<IXAudio2> engine;
        IXAudio2MasteringVoice* master = nullptr;
        std::vector<IXAudio2SourceVoice*> playing;
        bool running = false, enabled = true;
        ULONGLONG lastPlayed = 0;
        Random chooser (42);

        const wchar_t* settingsKey = L"Software\\DeadFolks\\stringBoard";
    }

    void init()
    {
        DWORD value = 1, size = sizeof value;
        if (RegGetValueW (HKEY_CURRENT_USER, settingsKey, L"sounds", RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS)
            enabled = value != 0;

        if (FAILED (XAudio2Create (&engine, 0, XAUDIO2_DEFAULT_PROCESSOR))
            || FAILED (engine->CreateMasteringVoice (&master, 1, rate)))
        {
            engine.Reset();    // no sound device: the board just stays quiet
            return;
        }
        engine->StopEngine();    // asleep until something plays
        master->SetVolume (0.8f);

        static const float spread[takes] { -1.0f, -0.33f, 0.33f, 1.0f };
        for (int c = 0; c < cueCount; ++c)
            for (int k = 0; k < takes; ++k)
            {
                Random r ((uint64_t) (c * 16 + k + 1));
                made[(size_t) c][(size_t) k] = make ((Cue) c, r, spread[k]);
            }
    }

    void shutdown()
    {
        for (auto* v : playing) v->DestroyVoice();
        playing.clear();
        if (master != nullptr) master->DestroyVoice();
        master = nullptr;
        engine.Reset();
    }

    void play (Cue cue)
    {
        if (engine == nullptr || ! enabled || playing.size() > 16) return;

        const auto& take = made[(size_t) cue][(size_t) (chooser.unit() * takes) % takes];
        WAVEFORMATEX format {};
        format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
        format.nChannels = 1;
        format.nSamplesPerSec = rate;
        format.wBitsPerSample = 32;
        format.nBlockAlign = 4;
        format.nAvgBytesPerSec = rate * 4;

        IXAudio2SourceVoice* voice = nullptr;
        if (FAILED (engine->CreateSourceVoice (&voice, &format))) return;
        XAUDIO2_BUFFER buffer {};
        buffer.AudioBytes = (UINT32) (take.size() * sizeof (float));
        buffer.pAudioData = reinterpret_cast<const BYTE*> (take.data());
        buffer.Flags = XAUDIO2_END_OF_STREAM;
        if (FAILED (voice->SubmitSourceBuffer (&buffer))) { voice->DestroyVoice(); return; }

        if (! running) { engine->StartEngine(); running = true; }
        voice->Start();
        playing.push_back (voice);
        lastPlayed = GetTickCount64();
    }

    void tick()
    {
        std::erase_if (playing, [] (IXAudio2SourceVoice* v)
        {
            XAUDIO2_VOICE_STATE state {};
            v->GetState (&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
            if (state.BuffersQueued > 0) return false;
            v->DestroyVoice();
            return true;
        });
        if (running && playing.empty() && GetTickCount64() - lastPlayed > 1500)
        {
            engine->StopEngine();
            running = false;
        }
    }

    bool on() { return enabled; }

    void setOn (bool yes)
    {
        enabled = yes;
        const DWORD value = yes ? 1 : 0;
        RegSetKeyValueW (HKEY_CURRENT_USER, settingsKey, L"sounds", REG_DWORD, &value, sizeof value);
    }
}
