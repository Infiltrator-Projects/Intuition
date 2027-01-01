// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <infiltratr/graphics.hpp>

// Window and menu surfaces share the same clipped rectangle operation.
void fillRounded(graphics::RastPort port,int x,int y,int width,int height,int radius);
