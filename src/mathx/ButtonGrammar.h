#pragma once
// -----------------------------------------------------------------------------
//  ButtonGrammar: the input events every app gets from the buttons.
//
//  This is a timing state machine over three booleans and a clock. It makes no
//  hardware calls and is unit-tested on the host. services/InputService.h reads
//  the M5 buttons and feeds it.
//
//  The A+B chord is decided on the press. When both buttons are down and
//  neither has fired a long press, Menu fires on the sample where the second
//  button lands. Both buttons then emit nothing, including Click and Back,
//  until both are up. If one button is already past kLongMs, the second press
//  starts its own gesture and Menu does not fire.
// -----------------------------------------------------------------------------
#include "core/Event.h"

#include <cstdint>

namespace sd {

class ButtonGrammar {
public:
    static constexpr uint32_t kLongMs        = 550;
    static constexpr uint32_t kRepeatFirstMs = 400;
    static constexpr uint32_t kRepeatMs      = 110;
    static constexpr uint32_t kDoubleMs      = 280;

    /// Takes one sample of the three buttons. Call it at any rate; all timing
    /// comes from `nowMs`.
    void poll(bool a, bool b, bool pwr, uint32_t nowMs);

    /// Pops the next event, or one with type None when the queue is empty.
    InputEvent next();

    void flush();

    /// Returns the raw state of one button at the last poll.
    bool down(Btn b) const { return _btn[static_cast<int>(b)].down; }

private:
    struct BtnState {
        bool     down        = false;
        uint32_t downAt      = 0;
        uint32_t lastRepeat  = 0;
        uint32_t lastClickAt = 0;
        bool     longFired   = false;
        bool     suppressed  = false;  ///< part of a chord, emits nothing
        uint16_t repeats     = 0;
    };

    void push(const InputEvent& ev);
    void pollButton(Btn id, bool pressed, uint32_t now);

    static constexpr int kQueue = 12;
    InputEvent           _q[kQueue]{};
    int                  _head = 0, _tail = 0;

    BtnState _btn[static_cast<int>(Btn::Count)]{};
    /// Set when both buttons are down in this gesture. Cleared only when both
    /// are up, so each gesture decides the chord once.
    bool     _bothDown = false;
};

}  // namespace sd
