// -----------------------------------------------------------------------------
//  StickDriver: a pocket multi-tool for the M5Stack StickS3.
//
//  setup() starts the board and the services, then hands control to
//  AppManager. Each app registers itself from its own translation unit, so
//  adding an app leaves this file unchanged.
// -----------------------------------------------------------------------------
#include <M5Unified.h>

#include "core/AppManager.h"
#include "core/AppRegistry.h"
#include "core/Log.h"
#include "core/Version.h"
#include "services/ServiceHub.h"
#include "services/SystemSettings.h"
#include "ui/Theme.h"

namespace {
constexpr const char* kHomeApp = "launcher";

/// Shortest time the boot screen stays up, so the mark can be read when the
/// services start quickly. Tune it on the device.
constexpr uint32_t kSplashMinMs = 700;

/// The text-block mark: Font0 drawn with half blocks, two pixel rows a line.
constexpr const char* kSerialMark =
    "\n"
    "▄▀▀▀▄ █▀█▀█  ▀█▀  ▄▀▀▀▄ █  ▄▀ █▀▀▀▄ █▀▀▀▄  ▀█▀  █   █ █▀▀▀▀ █▀▀▀▄\n"
    "▀▄▄▄    █     █   █     █▄▀   █   █ █▄▄▄▀   █   █   █ █▄▄▄  █▄▄▄▀\n"
    "▄   █   █     █   █   ▄ █ ▀▄  █   █ █ ▀▄    █   ▀▄ ▄▀ █     █ ▀▄\n"
    " ▀▀▀    ▀    ▀▀▀   ▀▀▀  ▀   ▀ ▀▀▀▀  ▀   ▀  ▀▀▀    ▀   ▀▀▀▀▀ ▀   ▀\n"
    "\n";

/// Draws the boot screen: the same mark as Font0 pixels at 3x. It uses
/// portrait, the launcher's rotation, so the panel does not turn between them.
void drawSplash() {
    using namespace sd::ui::theme;
    auto& d = M5.Display;
    d.setRotation(0);
    d.fillScreen(kBg);
    d.setFont(&fonts::Font0);
    d.setTextDatum(middle_center);
    d.setTextColor(kAccent);
    d.setTextSize(3);
    d.drawString("STICK", d.width() / 2, 92);
    d.drawString("DRIVER", d.width() / 2, 124);
    d.setTextSize(1);
    d.setTextDatum(top_left);
}
}  // namespace

void setup() {
    auto cfg = M5.config();
    cfg.serial_baudrate = 115200;
    cfg.clear_display   = true;
    cfg.internal_imu    = true;
    // Keep these true. M5.begin() then sets the I2S pins and the ES8311
    // power-up callback but starts nothing. With false, a later Speaker.begin()
    // has no pins and fails silently. ServiceHub still claims power on demand
    // for Cap::Speaker and Cap::Mic.
    cfg.internal_spk    = true;
    cfg.internal_mic    = true;
    cfg.output_power    = false;  // PowerService refcounts EXT_5V
    M5.begin(cfg);
    drawSplash();
    const uint32_t splashAt = millis();
    Serial.print(kSerialMark);
    Serial.printf("v%s\n\n", sd::kVersion);

    SD_LOGI("boot", "StickDriver up: %d apps registered",
            static_cast<int>(sd::AppRegistry::instance().count()));

    sd::services().begin();

    // Call this after services().begin(), which loads SystemSettings. Until
    // then the panel runs at the brightness M5Unified set.
    M5.Display.setBrightness(sd::systemSettings().brightness());

    while (millis() - splashAt < kSplashMinMs) delay(10);

    if (!sd::apps().begin(kHomeApp)) {
        M5.Display.setRotation(1);
        M5.Display.fillScreen(TFT_BLACK);
        M5.Display.setTextColor(TFT_RED);
        M5.Display.setFont(&fonts::Font2);
        M5.Display.setCursor(4, 20);
        M5.Display.print("boot failed");
        while (true) delay(1000);
    }
}

void loop() { sd::apps().loop(); }
