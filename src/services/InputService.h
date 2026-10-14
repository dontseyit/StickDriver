#pragma once
// -----------------------------------------------------------------------------
//  InputService turns button samples into input events.
//
//  It reads M5Unified's debounced button state. mathx/ButtonGrammar.h decides
//  every gesture (click, hold, repeat and the A+B chord) and has host tests.
//  This file only samples the hardware and passes the samples on.
//
//  Events wait in a queue until the app calls next(). An app can then close
//  mid-gesture without an event reaching a destroyed object.
// -----------------------------------------------------------------------------
#include "core/Event.h"
#include "mathx/ButtonGrammar.h"

#include <cstdint>

namespace sd {

class InputService {
public:
    static constexpr uint32_t kLongMs        = ButtonGrammar::kLongMs;
    static constexpr uint32_t kRepeatFirstMs = ButtonGrammar::kRepeatFirstMs;
    static constexpr uint32_t kRepeatMs      = ButtonGrammar::kRepeatMs;
    static constexpr uint32_t kDoubleMs      = ButtonGrammar::kDoubleMs;

    void begin();

    /// Reads button state and fills the queue. Call once per loop, after
    /// M5.update().
    void poll(uint32_t nowMs);

    /// Pops the next event, or an event with type None when the queue is empty.
    InputEvent next() { return _grammar.next(); }

    void flush() { _grammar.flush(); }

    /// The current raw state of one button. Use it to act at the moment of the
    /// press, such as engaging a clutch. Click and LongPress events arrive
    /// later.
    bool down(Btn b) const { return _grammar.down(b); }

private:
    ButtonGrammar _grammar;
};

}  // namespace sd
