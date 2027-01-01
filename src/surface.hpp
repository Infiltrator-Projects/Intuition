// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "base.hpp"

// Only Intuition creates a pixel surface. A refresh owns it for one frame.
struct Surface final : Canvas {
    using Canvas::Canvas;
    void fill(Box b,Colour c) override;
    void round(Box b,int radius,Colour c) override;
    void line(double x,double y,double xx,double yy,Colour c,double thick=1.6) override;
    void circle(int x,int y,int r,Colour c,double thick=1.6) override;
    void icon(Box box,const Text &id,Colour c) override;
};
