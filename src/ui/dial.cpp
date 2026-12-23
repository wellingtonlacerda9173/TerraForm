#include "dial.h"

#include "minimap.h"
#include "raylib_platform.h"

namespace ui {

void mostrador_draw() { render_minimap(GetScreenWidth(), GetScreenHeight()); }

}  // namespace ui
