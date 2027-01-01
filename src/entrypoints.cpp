// SPDX-License-Identifier: GPL-3.0-or-later
#include <infiltratr/intuition/window.hpp>
#include <infiltratr/intuition_v1.h>
using namespace desktop;

extern "C" void FillBox(Canvas &self, Box a0, Colour a1) {
    return self.fill(std::move(a0), std::move(a1));
}
extern "C" void DrawRoundBox(Canvas &self, Box a0, int a1, Colour a2) {
    return self.round(std::move(a0), std::move(a1), std::move(a2));
}
extern "C" void DrawLine(Canvas &self, double a0, double a1, double a2, double a3, Colour a4, double a5) {
    return self.line(std::move(a0), std::move(a1), std::move(a2), std::move(a3), std::move(a4), std::move(a5));
}
extern "C" void DrawCircle(Canvas &self, int a0, int a1, int a2, Colour a3, double a4) {
    return self.circle(std::move(a0), std::move(a1), std::move(a2), std::move(a3), std::move(a4));
}
extern "C" void DrawIcon(Canvas &self, Box a0, const Text & a1, Colour a2) {
    return self.icon(std::move(a0), a1, std::move(a2));
}
extern "C" void OpenDisplay(desktop::Display &self) {
    return self.initialise();
}
extern "C" void FullScreen(desktop::Display &self, Id a0, bool a1) {
    return self.fullscreen(std::move(a0), std::move(a1));
}
extern "C" void CopyToClipboard(desktop::Display &self, Id a0, Bytes a1) {
    return self.copy(std::move(a0), std::move(a1));
}
extern "C" void PasteFromClipboard(desktop::Display &self, Id a0) {
    return self.paste(std::move(a0));
}
extern "C" Event GetWindowEvent(desktop::Display &self, int a0) {
    return self.pollEvent(std::move(a0));
}
