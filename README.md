# Intuition

Intuition provides native windows, display events, text rendering and drawing in C++17.
The independent Debian package and native installer place `intuition.so` in `/System/Libraries/`.

Intuition sends fills, line segments and ellipses to the installed `graphics.so` at runtime. Window and menu backgrounds share the same clipped `RectFill` calls, including rounded corners, highlights and separators. The installer only installs Intuition.

## Windows

Use `OpenScreen` and `CloseScreen` to manage the display connection.
Use `OpenWindow`, `CloseWindow`, `WindowLimits` and `SetWindowTitles` for desktop windows.
Parented windows use `Request` and `EndRequest`. The caller supplies its icon, window class and sizing policy.
`EasyRequestArgs` prepares a message. `ActivateGadget` selects focus and `DoubleClick` compares event times.
`BeginRefresh` returns a canvas. Use `PrintIText`, `IntuiTextLength`, `DrawBorder` and `DrawImage` before `EndRefresh`.

## Menus

`SetMenuStrip` attaches the layout for a window. `ItemAddress` looks up an entry.
`OnMenu` and `OffMenu` change availability. Intuition handles pointer events, shortcuts and painting on the attached strip.

The public names follow intuition.library in AmigaOS 2.04. The arguments and ownership rules use this project's C++17 types.
