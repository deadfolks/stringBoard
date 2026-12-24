#include "sounds.h"

#include <windows.h>
#include <xaudio2.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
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

        // Takes the top off: a two-pole low-pass, flat below the corner.
        struct Soften
        {
            float b0, a1, a2, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
            explicit Soften (float hz)
            {
                const float w = 2 * pi * hz / rate, alpha = std::sin (w) * 0.7071f, a0 = 1 + alpha;
                b0 = (1 - std::cos (w)) / (2 * a0); a1 = -2 * std::cos (w) / a0; a2 = (1 - alpha) / a0;
            }
            float operator() (float x)
            {
                const float y = b0 * (x + 2 * x1 + x2) - a1 * y1 - a2 * y2;
                x2 = x1; x1 = x; y2 = y1; y1 = y;
                return y;
            }
        };

        float seconds (size_t i) { return (float) i / rate; }
        float decay (float t, float tau) { return std::exp (-t / tau); }
        float rise (float t, float time) { return std::min (1.0f, t / time); }

        // A smooth 0..1 ramp, so nothing starts or stops with a click.
        float ease (float x) { return 0.5f - 0.5f * std::cos (pi * std::clamp (x, 0.0f, 1.0f)); }

        // Every cue goes through here: top end rolled off, eased in and out, set to its level.
        void finish (std::vector<float>& s, float top, float peak)
        {
            Soften first (top), second (top);
            float loudest = 0;
            for (size_t i = 0; i < s.size(); ++i)
            {
                const float in = ease (seconds (i) / 0.004f), out = ease (seconds (s.size() - 1 - i) / 0.03f);
                s[i] = second (first (s[i])) * in * out;
                loudest = std::max (loudest, std::abs (s[i]));
            }
            if (loudest > 0) for (auto& v : s) v *= peak / loudest;
        }

        // A soft thump into cork: a low round knock with a little felt on it.
        void addThud (std::vector<float>& s, size_t start, float pitch, float level, Random& r)
        {
            LowPass felt (500);
            float phase = 0;
            for (size_t i = start; i < s.size(); ++i)
            {
                const float t = seconds (i - start);
                phase += 2 * pi * pitch * (0.8f + 0.2f * decay (t, 0.035f)) / rate;
                const float knock = std::sin (phase) + 0.3f * std::sin (2 * phase) * decay (t, 0.03f);
                const float cork = felt (r.next()) * decay (t, 0.025f) * 0.9f;
                s[i] += (knock * decay (t, 0.06f) * 0.6f + cork) * ease (t / 0.008f) * level;
            }
        }

        std::vector<float> pin (Random& r, float v)
        {
            std::vector<float> s ((size_t) (0.28f * rate));
            addThud (s, 0, 105 * (1 + 0.07f * v), 1, r);
            finish (s, 1500, 0.28f);
            return s;
        }

        // Yarn drawn off a pin: a slow fibrous brush, grainy where the fibres catch.
        std::vector<float> pull (Random& r, float v)
        {
            std::vector<float> s ((size_t) (0.42f * rate));
            BandPass fibre (750 * (1 + 0.1f * v), 0.7f);
            LowPass catches (25);
            for (size_t i = 0; i < s.size(); ++i)
            {
                const float t = seconds (i);
                const float grain = 0.45f + 0.55f * std::min (1.0f, catches (std::abs (r.next())) * 3);
                const float shape = ease (t / 0.11f) * (t < 0.11f ? 1 : decay (t - 0.11f, 0.09f));
                s[i] = fibre (r.next()) * grain * shape;
            }
            finish (s, 1800, 0.12f);
            return s;
        }

        // A string pulled taut onto a pin: a slow, airy boing with a long soft tail.
        std::vector<float> tie (Random& r, float v)
        {
            std::vector<float> s ((size_t) (1.1f * rate));
            const float base = 138 * (1 + 0.05f * v);
            BandPass breath (650 * (1 + 0.06f * v), 1.1f);
            float phase = 0;
            for (size_t i = 0; i < s.size(); ++i)
            {
                const float t = seconds (i);
                const float glide = 1 + 0.22f * decay (t, 0.18f);
                const float wobble = 1 + 0.05f * std::sin (2 * pi * 4.2f * t) * decay (t, 0.4f);
                phase += 2 * pi * base * glide * wobble / rate;
                const float yarn = std::sin (phase) + 0.28f * std::sin (2 * phase) * decay (t, 0.2f)
                                                    + 0.08f * std::sin (3 * phase) * decay (t, 0.1f);
                const float air = breath (r.next()) * ease (t / 0.1f) * decay (t, 0.3f) * 1.5f
                                  * (1 + 0.35f * std::sin (2 * pi * 4.2f * t));
                s[i] = yarn * ease (t / 0.035f) * decay (t, 0.27f) * 0.75f + air;
            }
            addThud (s, 0, 110, 0.2f, r);
            finish (s, 1600, 0.19f);
            return s;
        }

        // A string cut: a muted snip, then the loose end giving a little.
        std::vector<float> cut (Random& r, float v)
        {
            std::vector<float> s ((size_t) (0.22f * rate));
            BandPass snip (1500 * (1 + 0.07f * v), 1.1f);
            float phase = 0;
            for (size_t i = 0; i < s.size(); ++i)
            {
                const float t = seconds (i);
                phase += 2 * pi * 210 * (1 + 0.06f * v) / rate;
                s[i] = snip (r.next()) * ease (t / 0.005f) * decay (t, 0.018f)
                     + std::sin (phase) * ease (t / 0.012f) * decay (t, 0.045f) * 0.09f;
            }
            finish (s, 2400, 0.15f);
            return s;
        }

        // Tape: a papery hush with small soft cracks as it comes off the roll, then pressed down.
        std::vector<float> crackle (Random& r, float v, float length, float startRate, float endRate, bool press)
        {
            std::vector<float> s ((size_t) ((length + (press ? 0.16f : 0.06f)) * rate));
            BandPass crack (1100 * (1 + 0.1f * v), 1.0f), hush (800 * (1 + 0.1f * v), 0.6f);
            for (size_t i = 0; i < s.size(); ++i)
            {
                const float t = seconds (i);
                float x = 0, shape = 0;
                if (t < length)
                {
                    const float along = t / length;
                    const float perSecond = startRate + (endRate - startRate) * along;
                    if (r.unit() < perSecond / rate) x = (0.4f + 0.6f * r.unit()) * (r.next() < 0 ? -1 : 1);
                    shape = ease (t / 0.07f) * ease ((length - t) / 0.09f);
                }
                s[i] = crack (x * shape) * 4 + hush (r.next()) * shape * 0.8f;
            }
            if (press) addThud (s, (size_t) (length * rate), 140, 0.22f, r);
            finish (s, 1900, press ? 0.15f : 0.12f);
            return s;
        }

        // A felt tip on cardboard: a small rubbery squeak over a dry rub. Eased at both
        // ends, so a run of them while drawing blends into one stroke.
        std::vector<float> marker (Random& r, float v)
        {
            std::vector<float> s ((size_t) (0.17f * rate));
            BandPass rub (1100 * (1 + 0.12f * v), 0.8f);
            LowPass drift (20);
            const float base = 620 * (1 + 0.07f * v);
            float phase = 0, stick = 0;
            for (size_t i = 0; i < s.size(); ++i)
            {
                const float t = seconds (i);
                phase += 2 * pi * base * (1 + 0.6f * drift (r.next()) + 0.08f * t / 0.17f) / rate;
                stick += 2 * pi * 70 / rate;
                const float squeak = (std::sin (phase) + 0.25f * std::sin (2 * phase)) * (0.7f + 0.3f * std::sin (stick));
                const float shape = ease (t / 0.045f) * ease ((0.17f - t) / 0.08f);
                s[i] = (squeak * 0.2f + rub (r.next()) * 0.9f) * shape;
            }
            finish (s, 2000, 0.055f);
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
                case Cue::tape: return crackle (r, v, 0.32f, 150, 700, true);
                case Cue::peel: return crackle (r, v, 0.28f, 600, 300, false);
                case Cue::marker: return marker (r, v);
            }
            return {};
        }

        // ---- the sounds each cue has ---------------------------------------------

        constexpr int cueCount = 10;
        const wchar_t* cueNames[cueCount] { L"pin", L"pull", L"tie", L"cut", L"tape", L"peel", L"marker", L"move", L"place", L"click" };

        struct Loop { uint32_t begin = 0, length = 0; };    // length 0: the whole take goes round

        struct Takes
        {
            std::vector<std::vector<float>> takes;
            std::vector<Loop> loops;    // one per take
            int sampleRate = rate;
            bool recorded = false;
        };
        std::array<Takes, cueCount> cues;

        Takes& of (Cue cue) { return cues[(size_t) cue]; }

        // Reads a mono 16-bit WAV built into the program (by name); empty if there's none.
        // A `smpl` chunk's first loop comes back in `loop` (a swell played once, then this part round and round).
        std::vector<float> readWav (const std::wstring& name, int& sampleRate, Loop& loop)
        {
            HRSRC res = FindResourceW (nullptr, name.c_str(), RT_RCDATA);
            if (res == nullptr) return {};
            const auto* bytes = static_cast<const uint8_t*> (LockResource (LoadResource (nullptr, res)));
            const DWORD size = SizeofResource (nullptr, res);
            auto u32 = [&] (size_t at) { uint32_t v; std::memcpy (&v, bytes + at, 4); return v; };
            auto u16 = [&] (size_t at) { uint16_t v; std::memcpy (&v, bytes + at, 2); return v; };
            if (bytes == nullptr || size < 12 || std::memcmp (bytes, "RIFF", 4) != 0 || std::memcmp (bytes + 8, "WAVE", 4) != 0)
                return {};

            bool format = false;
            std::vector<float> s;
            uint32_t loopStart = 0, loopEnd = 0;
            bool hasLoop = false;
            for (size_t at = 12; at + 8 <= size;)
            {
                const uint32_t length = u32 (at + 4);
                const size_t body = at + 8;
                if (body + length > size) break;
                if (std::memcmp (bytes + at, "fmt ", 4) == 0 && length >= 16)
                {
                    format = u16 (body) == 1 && u16 (body + 2) == 1 && u16 (body + 14) == 16;    // PCM, mono, 16-bit
                    sampleRate = (int) u32 (body + 4);
                }
                else if (std::memcmp (bytes + at, "data", 4) == 0 && format)
                {
                    s.resize (length / 2);
                    for (size_t i = 0; i < s.size(); ++i)
                        s[i] = (float) (int16_t) u16 (body + i * 2) / 32768.0f;
                }
                else if (std::memcmp (bytes + at, "smpl", 4) == 0 && length >= 60 && u32 (body + 28) > 0)
                {
                    loopStart = u32 (body + 36 + 8);    // first loop: cue id, type, start, end (inclusive) ...
                    loopEnd = u32 (body + 36 + 12);
                    hasLoop = true;
                }
                at = body + length + (length & 1);
            }
            loop = {};
            if (hasLoop && loopStart < loopEnd && loopEnd < s.size())
                loop = { loopStart, loopEnd - loopStart + 1 };
            return s;
        }

        // Every recorded take of a cue: <cue>_01, <cue>_02 ... until one is missing.
        bool loadRecorded (Cue cue)
        {
            auto& t = of (cue);
            std::vector<std::vector<float>> found;
            std::vector<Loop> loops;
            int sampleRate = rate;
            for (int k = 1; k < 100; ++k)
            {
                wchar_t name[32];
                swprintf_s (name, L"%s_%02d", cueNames[(size_t) cue], k);
                Loop loop;
                auto s = readWav (name, sampleRate, loop);
                if (s.empty() || sampleRate < 8000) break;
                found.push_back (std::move (s));
                loops.push_back (loop);
            }
            if (found.empty()) return false;
            t.takes = std::move (found);
            t.loops = std::move (loops);
            t.sampleRate = sampleRate;
            t.recorded = true;
            return true;
        }

        // ---- playing them -------------------------------------------------------

        ComPtr<IXAudio2> engine;
        IXAudio2MasteringVoice* master = nullptr;
        std::vector<IXAudio2SourceVoice*> playing;
        // `from` = the level the fade starts at; `silentAt` = when it was sent to zero (it's only
        // destroyed once XAudio2's ramp down has run, never mid-sound: that cut was the click)
        struct Dying { IXAudio2SourceVoice* voice; ULONGLONG at, ms; float from = 1; ULONGLONG silentAt = 0; };
        std::vector<Dying> dying;    // turned down; destroyed once the volume ramp has run
        bool running = false, enabled = true;
        ULONGLONG lastPlayed = 0;
        Random chooser (42);

        // a sound held while something moves
        struct Held
        {
            IXAudio2SourceVoice* loop = nullptr;           // move: one voice going round
            std::vector<IXAudio2SourceVoice*> grains;      // marker / pull: short takes one after another
            ULONGLONG lastMove = 0, nextGrain = 0;
            float level = 1;    // the slide's volume, following the mouse's speed
            bool on = false;
        };
        std::array<Held, cueCount> held;

        const wchar_t* settingsKey = L"Software\\DeadFolks\\stringBoard";

        bool alive (IXAudio2SourceVoice* v)
        {
            XAUDIO2_VOICE_STATE state {};
            v->GetState (&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
            return state.BuffersQueued > 0;
        }

        // Lets go of voices that have finished, and of turned-down ones after their fade.
        void reap()
        {
            const auto now = GetTickCount64();
            std::erase_if (dying, [now] (Dying& d)
            {
                const bool finished = ! alive (d.voice);
                if (! finished && d.silentAt == 0)
                {
                    if (now - d.at < d.ms)
                    {
                        // stepped down every tick (XAudio2 smooths each step)
                        const float left = 1.0f - (float) (now - d.at) / (float) d.ms;
                        d.voice->SetVolume (d.from * left * left);
                        return false;
                    }
                    d.voice->SetVolume (0);    // the last step: to silence, then let go next time round
                    d.silentAt = now;
                    return false;
                }
                if (! finished && now - d.silentAt < 25) return false;    // the ramp to zero still running
                std::erase (playing, d.voice);
                d.voice->DestroyVoice();
                return true;
            });
            std::erase_if (playing, [] (IXAudio2SourceVoice* v)
            {
                if (alive (v)) return false;
                for (auto& h : held) std::erase (h.grains, v);
                v->DestroyVoice();
                return true;
            });
        }

        // Turns a voice down over `ms` and lets it go. Short fades go to silence at once
        // (XAudio2 ramps any volume change, so there's no click).
        // `from` < 1 dips it at once (a string plucked again: the old note ducks as the new one lands).
        void fadeOut (IXAudio2SourceVoice* v, ULONGLONG ms, float from = 1)
        {
            if (std::any_of (dying.begin(), dying.end(), [v] (const Dying& d) { return d.voice == v; })) return;
            const auto now = GetTickCount64();
            if (ms <= 60)
            {
                v->SetVolume (0);
                dying.push_back ({ v, now, ms, from, now });
                return;
            }
            if (from < 1) v->SetVolume (from);
            dying.push_back ({ v, now, ms, from });
        }

        // Starts one take of a cue; returns its voice (owned by `playing`), or null.
        IXAudio2SourceVoice* start (Cue cue, bool loop = false, float pitchSpread = 0.025f, ULONGLONG* takeMs = nullptr,
                                    float pitch = 1)
        {
            auto& t = of (cue);
            if (engine == nullptr || ! enabled || t.takes.empty()) return nullptr;
            reap();
            if (playing.size() > 24) return nullptr;

            const size_t which = (size_t) (chooser.unit() * (float) t.takes.size()) % t.takes.size();
            const auto& take = t.takes[which];
            if (take.empty()) return nullptr;
            if (takeMs != nullptr) *takeMs = (ULONGLONG) (1000.0 * (double) take.size() / (double) t.sampleRate);
            WAVEFORMATEX format {};
            format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
            format.nChannels = 1;
            format.nSamplesPerSec = (DWORD) t.sampleRate;    // XAudio2 converts to the output's rate
            format.wBitsPerSample = 32;
            format.nBlockAlign = 4;
            format.nAvgBytesPerSec = format.nSamplesPerSec * 4;

            IXAudio2SourceVoice* voice = nullptr;
            if (FAILED (engine->CreateSourceVoice (&voice, &format))) return nullptr;
            XAUDIO2_BUFFER buffer {};
            buffer.AudioBytes = (UINT32) (take.size() * sizeof (float));
            buffer.pAudioData = reinterpret_cast<const BYTE*> (take.data());
            buffer.Flags = XAUDIO2_END_OF_STREAM;
            if (loop)
            {
                buffer.LoopCount = XAUDIO2_LOOP_INFINITE;
                if (which < t.loops.size() && t.loops[which].length > 0)    // the swell once, then just the loop
                {
                    buffer.LoopBegin = t.loops[which].begin;
                    buffer.LoopLength = t.loops[which].length;
                }
            }
            if (FAILED (voice->SubmitSourceBuffer (&buffer))) { voice->DestroyVoice(); return nullptr; }

            const float ratio = std::clamp (pitch * (1 + pitchSpread * chooser.next()), 0.25f, XAUDIO2_DEFAULT_FREQ_RATIO);
            if (ratio != 1) voice->SetFrequencyRatio (ratio);    // never twice the same
            if (! running) { engine->StartEngine(); running = true; }
            voice->Start();
            playing.push_back (voice);
            lastPlayed = GetTickCount64();
            return voice;
        }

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
        master->SetVolume (0.48f);    // all of it 4.5 dB under the old 0.8 (user 12-23: "generally softer")

        static const float spread[takes] { -1.0f, -0.33f, 0.33f, 1.0f };
        for (int c = 0; c < cueCount; ++c)
        {
            if (loadRecorded ((Cue) c)) continue;
            for (int k = 0; k < takes; ++k)    // no recording: made in code
            {
                Random r ((uint64_t) (c * 16 + k + 1));
                auto s = make ((Cue) c, r, spread[k]);
                if (! s.empty()) cues[(size_t) c].takes.push_back (std::move (s));
            }
        }
    }

    void shutdown()
    {
        for (auto* v : playing) v->DestroyVoice();
        playing.clear();
        dying.clear();
        for (auto& h : held) h = {};
        if (master != nullptr) master->DestroyVoice();
        master = nullptr;
        engine.Reset();
    }

    void play (Cue cue, float pitch)
    {
        // one click per click: a menu pick whose action clicks again lands as one
        static ULONGLONG lastClick = 0;
        if (cue == Cue::click)
        {
            const auto now = GetTickCount64();
            if (now - lastClick < 40) return;
            lastClick = now;
        }
        start (cue, false, of (cue).recorded ? 0.025f : 0.0f, nullptr, pitch);
    }

    void replay (Cue cue, float pitch)
    {
        auto& h = held[(size_t) cue];
        for (auto* v : h.grains) fadeOut (v, 80, 0.5f);    // the string plucked again: the old note dips, then damps
        h.grains.clear();
        if (auto* v = start (cue, false, 0.015f, nullptr, pitch))
            h.grains.push_back (v);
    }

    void moving (Cue cue, float amount)
    {
        if (engine == nullptr || ! enabled) return;
        auto& h = held[(size_t) cue];
        const auto now = GetTickCount64();
        h.lastMove = now;
        h.on = true;

        if (cue == Cue::move)
        {
            if (h.loop == nullptr || ! alive (h.loop))
            {
                h.loop = start (cue, true, 0.02f);
                h.level = amount;
            }
            // the slide follows the mouse: eased, so a jerky mouse doesn't make it flutter
            h.level += (std::clamp (amount, 0.0f, 1.0f) - h.level) * 0.3f;
            if (h.loop != nullptr) h.loop->SetVolume (h.level);
            return;
        }
        if (now < h.nextGrain) return;

        if (cue == Cue::marker)
        {
            // squeak after squeak, each starting as the last one fades: one long stroke
            ULONGLONG ms = 0;
            if (auto* v = start (cue, false, 0.05f, &ms))
            {
                h.grains.push_back (v);
                h.nextGrain = now + std::max<ULONGLONG> (45, ms * 3 / 5) + (ULONGLONG) (chooser.unit() * 30);
            }
        }
        else if (cue == Cue::pull)
        {
            // yarn drawn out: a long take, forwards or backwards, a little higher or lower each time;
            // the next one starts under the last one's fade-out, so a long pull never runs dry
            ULONGLONG ms = 0;
            if (auto* v = start (cue, false, 0.08f, &ms))
            {
                h.grains.push_back (v);
                h.nextGrain = now + std::max<ULONGLONG> (200, ms * 3 / 4);
            }
        }
        else
            play (cue);
    }

    void stop (Cue cue)
    {
        auto& h = held[(size_t) cue];
        // how long each lets go over: the slide and the yarn ease out, a squeak stops with the pen
        const ULONGLONG ms = cue == Cue::pull ? 250 : cue == Cue::move ? 120 : 40;
        if (h.loop != nullptr) fadeOut (h.loop, ms);
        for (auto* v : h.grains) fadeOut (v, ms);
        h.loop = nullptr;
        h.grains.clear();
        h.on = false;
        h.nextGrain = 0;
    }

    bool tick()
    {
        const auto now = GetTickCount64();
        bool holding = false;
        for (int c = 0; c < cueCount; ++c)
        {
            auto& h = held[(size_t) c];
            if (! h.on) continue;
            // the mouse is resting (a held string gets longer: a pause mid-pull isn't a stop)
            if (now - h.lastMove > (c == (int) Cue::pull ? 300u : 90u)) stop ((Cue) c);
            else holding = true;
        }
        reap();
        if (running && playing.empty() && dying.empty() && now - lastPlayed > 1500)
        {
            engine->StopEngine();
            running = false;
        }
        return holding || ! dying.empty();
    }

    bool on() { return enabled; }

    void setOn (bool yes)
    {
        enabled = yes;
        if (! yes)
            for (int c = 0; c < cueCount; ++c) stop ((Cue) c);
        const DWORD value = yes ? 1 : 0;
        RegSetKeyValueW (HKEY_CURRENT_USER, settingsKey, L"sounds", REG_DWORD, &value, sizeof value);
    }
}
