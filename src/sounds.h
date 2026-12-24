// Small, quiet sounds for things happening on the board: a pin pushed into
// cork, a card slid and put down, yarn pulled and tied, a string cut, tape
// torn and peeled, a marker on cardboard.
// Most are recordings built into the program (sounds/<cue>_NN.wav, every take
// of a cue is used, made by DSP/tools/stringBoardSounds/make_sounds.py); a cue
// with none is made in code. The audio engine is stopped whenever nothing is
// playing, so a quiet board costs nothing.
#pragma once

namespace sounds
{
    enum class Cue
    {
        pin,      // a new card or photo pushed into the cork
        pull,     // held: yarn drawn out across the board while the string is dragged
        tie,      // a string tied on
        cut,      // a string cut
        tape,     // tape torn off the roll and pressed on
        peel,     // tape peeled off
        marker,   // the pen on a card (held: a stroke for as long as it moves)
        move,     // held: a card sliding over the cork while it's dragged
        place,    // a dragged card put back down
        click,    // a button or menu item clicked, a card unpinned
    };

    void init();         // call once with a window; without it, nothing plays
    void shutdown();
    void play (Cue cue, float pitch = 1);    // pitch: a frequency ratio (2 = an octave up)

    // Plays the cue again at `pitch`, damping the last one this started (a string plucked
    // again stops ringing the old note): for a slider dragged through its range.
    void replay (Cue cue, float pitch);

    // Something is moving right now (call on every mouse move): keeps pull, marker
    // and move sounding while it does; `amount` 0..1 = how hard (the slide follows the
    // mouse's speed). stop() ends it at once (the mouse let go).
    void moving (Cue cue, float amount = 1);
    void stop (Cue cue);

    // Lets the engine sleep when it's quiet and stops held sounds once the mouse
    // rests. True while a held sound is on: then call it about every 40 ms.
    bool tick();

    bool on();
    void setOn (bool on);   // remembered for this Windows user
}
