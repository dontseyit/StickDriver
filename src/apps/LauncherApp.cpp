// -----------------------------------------------------------------------------
//  Launcher: the home app.
//
//  It lists every registered app except itself and apps with a parent. Adding
//  a tool needs no edit to this file.
// -----------------------------------------------------------------------------
#include "core/App.h"
#include "core/AppManager.h"
#include "core/AppRegistry.h"
#include "ui/Widgets.h"

namespace sd {
namespace {

constexpr AppInfo kInfo{
    .id       = "launcher",
    .title    = "STICKDRIVER",
    .subtitle = "tool index",
    .group    = "SYS",
    .needs    = caps(Cap::Display),
    .rotation = 0,   // portrait, for more list rows
    .tickHz   = 20,
    .drawHz   = 20,
    // A list needs little CPU, so 160 MHz is enough.
    .cpuMhz   = 160,
    .accent   = ui::theme::kAccent,
    .what     = "The launcher. Every tool by name, in the order each one asks for. Folders hold what named them.",
    .how      = "B moves the cursor, A opens.",
    .care     = "Hold B in any tool to come back. The framework enforces it.",
};

class LauncherApp : public App {
public:
    void onStart() override {
        buildIndex();
        _menu.setCount(_count);
        // Select the last launched tool, so returning from it keeps the cursor
        // on it.
        for (int i = 0; i < _count; ++i) {
            if (_index[i] == _lastLaunched) { _menu.select(i); break; }
        }
    }

    bool onEvent(const InputEvent& ev) override {
        if (ev.click(Btn::B) || (ev.type == EvType::Repeat && ev.btn == Btn::B)) {
            _menu.next();
            return true;
        }
        if (ev.longPress(Btn::A)) { _menu.prev(); return true; }
        if (ev.click(Btn::A)) {
            if (_count > 0) {
                _lastLaunched = _index[_menu.selected()];
                apps().launch(entry(_menu.selected()).info->id);
            }
            return true;
        }
        // Consume Back and Menu. Both would only restart the launcher.
        if (ev.type == EvType::Back || ev.type == EvType::Menu) return true;
        return false;
    }

    void onDraw(ui::Canvas& c) override {
        const int top = ui::theme::kBarH + 3;
        const int bot = c.h() - ui::theme::kFootH - 2;
        _menu.draw(c, top, bot, &provide, this, kInfo.accent);
    }

    const char* hintA() const override { return "A open"; }
    const char* hintB() const override { return "B next"; }

private:
    static constexpr int kMax = AppRegistry::kMaxApps;

    void buildIndex() {
        const auto& reg = AppRegistry::instance();
        _count          = 0;
        for (size_t i = 0; i < reg.count() && _count < kMax; ++i) {
            const AppInfo& a = *reg.at(i).info;
            if (&a == &kInfo) continue;   // skip the launcher itself
            if (a.parent) continue;       // listed by its parent instead
            _index[_count++] = static_cast<int>(i);
        }
    }

    const AppEntry& entry(int slot) const {
        return AppRegistry::instance().at(static_cast<size_t>(_index[slot]));
    }

    static void provide(int i, ui::MenuItem& out, void* ctx) {
        auto* self       = static_cast<LauncherApp*>(ctx);
        const AppInfo& a = *self->entry(i).info;
        out.title        = a.title;
        out.subtitle     = a.subtitle;
        out.accent       = a.accent;
    }

    ui::ListMenu _menu;
    int          _index[kMax]{};
    int          _count = 0;

    /// The static keeps the cursor position across app teardown.
    static int _lastLaunched;
};

int LauncherApp::_lastLaunched = -1;

}  // namespace

SD_REGISTER_APP(LauncherApp, kInfo)

}  // namespace sd
