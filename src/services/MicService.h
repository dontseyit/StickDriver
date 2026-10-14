#pragma once
// -----------------------------------------------------------------------------
//  MicService records from the ES8311's ADC.
//
//  M5Unified's Mic_Class queues at most two buffers. For continuous capture,
//  keep one queued while the app reads the other. MicPump below does this.
// -----------------------------------------------------------------------------
#include <cstddef>
#include <cstdint>

namespace sd {

class MicService {
public:
    /// `magnification` is M5Unified's digital gain. M5Unified's default of 16
    /// adds about 4x on top of the ES8311 ADC's maximum gain and clips loud
    /// sound. Use 1 for measurements, and raise it only for recordings such as
    /// a voice memo.
    bool begin(uint32_t sampleRate, uint8_t magnification = 1);
    void end();
    bool available() const { return _on; }

    uint32_t sampleRate() const { return _rate; }
    /// ServiceHub reads this to restore an app's gain together with its rate.
    uint8_t  magnification() const { return _mag; }

    /// Queues a buffer to be filled. Returns false if the queue is full.
    bool queue(int16_t* buf, size_t samples);

    /// 0 = idle, 1 = recording with room for another, 2 = queue full.
    size_t recording() const;

private:
    uint32_t _rate = 16000;
    uint8_t  _mag  = 1;
    bool     _on   = false;
};

/// Keeps two blocks in flight and returns whichever one filled.
///
/// The ADC loses samples whenever no block is queued, so one block fills while
/// the caller works on the other. A pump that mixes up the two blocks analyses
/// samples in the wrong order, and the result still looks plausible.
///
/// The caller owns both blocks and chooses their size and memory.
class MicPump {
public:
    /// Forgets the blocks in flight. Call it when the microphone stops;
    /// otherwise the first block after a restart goes to the wrong slot.
    void reset() { _write = 0; _queued = 0; }

    /// Queues whatever the microphone will take, then returns the index of a
    /// block that has finished filling, or -1 when none has yet.
    int ready(MicService& mic, int16_t* const block[2], size_t samples) {
        while (mic.recording() < 2 && _queued < 2) {
            if (!mic.queue(block[_write], samples)) break;
            _pending[_queued++] = _write;
            _write ^= 1;
        }
        // A block is done once the queue has drained below what we handed it.
        if (_queued == 0 || mic.recording() >= static_cast<size_t>(_queued)) return -1;

        const int done = _pending[0];
        _pending[0]    = _pending[1];
        --_queued;
        return done;
    }

private:
    int _write = 0;
    int _pending[2]{};
    int _queued = 0;
};

}  // namespace sd
