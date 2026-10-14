#pragma once
// -----------------------------------------------------------------------------
//  AudioService plays tones, FM notes and PCM buffers on the speaker.
//
//  It wraps the M5Unified Speaker_Class API (tone, playRaw, stop, setVolume).
//  tone() plays a 16-sample wavetable. That is adequate from 1 kHz up, and the
//  speaker cannot usefully play lower.
//
//  This service enforces two board facts:
//
//  * StickS3 reboots on battery at 75% speaker volume (191 of 255) and above.
//    The volume range here stays well below that and contains M5Unified's
//    default of 64.
//
//  * M5.begin() configures the ES8311 only when told the speaker exists.
//    main.cpp does that once at boot. begin() and end() here only power the
//    codec and amplifier up and down.
// -----------------------------------------------------------------------------
#include <cstddef>
#include <cstdint>

namespace sd {

class AudioService {
public:
    /// Hard volume ceiling. At 191 and above the board can brown out and
    /// reboot on battery.
    static constexpr uint8_t kSafeMaxVolume = 180;
    /// The 0-100 percent scale maps onto kMinVolume..kMaxVolume.
    static constexpr uint8_t kMinVolume = 40;
    static constexpr uint8_t kMaxVolume = 160;

    bool begin();
    void end();

    /// Switches the amplifier off, whatever state this service believes it is in.
    ///
    /// The amplifier enable is a latched bit in the M5PM1 PMIC (register 0x11,
    /// bit 3). The PMIC keeps it across an ESP32 reset, so a single beep leaves
    /// the amplifier on into the next boot. The hub calls this once at startup.
    void forceOff();
    bool available() const { return _on; }

    /// 0-100, scaled across kMinVolume..kMaxVolume.
    void    setVolumePercent(uint8_t pct);
    uint8_t volumePercent() const { return _pct; }

    /// Sets the master volume directly, clamped to kSafeMaxVolume. The audio
    /// test app uses it.
    void    setVolumeRaw(uint8_t v);
    uint8_t volumeRaw() const { return _raw; }

    /// Every play call names its channel. tone() without one picks the highest
    /// free channel, and setExpression() would then change the wrong note.
    static constexpr int kHoldChannel  = 0;
    static constexpr int kFirstVoice   = 1;
    /// M5Unified mixes eight channels and kHoldChannel takes one, so seven is
    /// the maximum. Dense playing with long decays drops notes.
    static constexpr int kVoices       = 7;

    /// Longest note a voice buffer can hold. Each voice owns one buffer.
    /// playRaw plays it in place, so leave a buffer untouched until its channel
    /// stops.
    static constexpr float kMaxDecaySec = 1.2f;

    /// Renders one FM note and plays it on a free voice.
    ///
    /// Returns false and drops the note when every voice is still playing. A
    /// busy voice is never reused, because the I2S DMA is still reading its
    /// buffer and rewriting it plays as noise.
    bool playNote(float hz, float ratio, float brightness01, float decaySec,
                  float amplitude01);

    /// Number of voices still playing.
    int activeVoices() const;

    /// Plays a block of 16-bit mono PCM at `rate` and stops anything already
    /// playing.
    ///
    /// playRaw plays the buffer in place. Keep it alive and unchanged until
    /// playback ends.
    bool playBuffer(const int16_t* pcm, size_t count, uint32_t rate);

    /// True while any channel is playing.
    bool busy() const;

    /// Plays one tone for `durationMs`.
    void beep(float frequency, uint32_t durationMs);

    /// Plays a continuous tone on kHoldChannel. A repeat call with the same
    /// frequency does nothing, so the note does not restart.
    void hold(float frequency);

    /// Sets the level of the held note, 0-100, without restarting it.
    ///
    /// This writes the channel volume of kHoldChannel and leaves the master
    /// volume alone. A master volume change clicks on every update, so use
    /// this for swells.
    void setExpression(uint8_t pct);

    void stop();

private:
    int16_t* _voice[kVoices]{};  ///< one PSRAM buffer each; see playNote()
    size_t   _voiceLen = 0;
    float    _holdFreq = 0.0f;
    uint8_t _expr     = 100;
    uint8_t _pct      = 60;
    uint8_t _raw      = 112;
    bool    _on       = false;
};

}  // namespace sd
