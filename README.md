# Intuition

Intuition provides native windows, display events, text rendering and drawing in C++17.
The independent Debian package and native installer place `intuition.so` in `/System/Libraries/`.

## Windows

Use `OpenWindow`, `CloseWindow`, `WindowLimits` and `SetWindowTitles` for desktop windows.
Parented windows use `Request` and `EndRequest`. The caller supplies its icon, window class and sizing policy.
`EasyRequestArgs` prepares a message. `ActivateGadget` selects focus and `DoubleClick` compares event times.
`BeginRefresh` returns a canvas. Use `PrintIText`, `IntuiTextLength`, `DrawBorder` and `DrawImage` before `EndRefresh`.

## Menus

`SetMenuStrip` attaches the layout for a window. `ItemAddress` looks up an entry.
`OnMenu` and `OffMenu` change availability. `ShowMenu` opens a popup.
`MenuInput` handles keyboard and pointer events and returns the selected command.
`DrawMenuStrip` draws the menu bar and any open menu.

The names follow the Amiga functions where applicable. The calling conventions use native C++17 types.
