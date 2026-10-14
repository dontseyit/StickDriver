#pragma once
// -----------------------------------------------------------------------------
//  Picks the first row a list draws.
//
//  The list scrolls only when the cursor would otherwise leave the screen. The
//  function has no drawing code, so host tests call it directly.
// -----------------------------------------------------------------------------
namespace sd {

/// Returns the first visible row for cursor `sel` and the previous window top
/// `top`. `visible` is how many rows fit; zero or fewer means nothing is drawn.
constexpr int listWindowTop(int sel, int count, int visible, int top) {
    if (count <= 0 || visible <= 0) return 0;
    if (sel >= count) sel = count - 1;
    if (sel < 0) sel = 0;

    if (sel < top) top = sel;
    if (sel >= top + visible) top = sel - visible + 1;
    // Clamp to `count - visible` first, then to 0. A list shorter than the
    // window gets top 0; the reverse order would leave a negative top.
    if (top > count - visible) top = count - visible;
    if (top < 0) top = 0;
    return top;
}

}  // namespace sd
