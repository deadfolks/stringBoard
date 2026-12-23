// Small, quiet sounds for things happening on the board: a pin pushed into
// cork, yarn pulled off a pin and tied, a string cut, tape torn off the roll.
// All made in code when the app starts (no sound files); the audio engine is
// stopped whenever nothing is playing, so a quiet board costs nothing.
#pragma once

namespace sounds
{
    enum class Cue
    {
        pin,      // a card pinned or put back down: a soft thud into cork
        pull,     // yarn drawn off a pin, or a card unpinned
        tie,      // a string tied on: a low, damped, yarny twang
        cut,      // a string cut
        tape,     // tape torn off the roll and pressed on
        peel,     // tape peeled off
    };

    void init();         // call once with a window; without it, play() does nothing
    void shutdown();
    void play (Cue cue);
    void tick();         // a few times a second: lets the engine sleep when it's quiet

    bool on();
    void setOn (bool on);   // remembered for this Windows user
}
