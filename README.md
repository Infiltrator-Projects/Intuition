# Intuition

Intuition provides native windows, display events, text rendering and drawing in C++17.
The independent Debian package and native installer install `/System/Libraries/Interface/Intuition.so`.

Intuition sends fills, line segments and ellipses to the installed `Graphics.so` at runtime. Window and menu backgrounds share the same clipped `RectFill` calls, including rounded corners, highlights and separators. The installer only installs Intuition.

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

## Windows on an existing display

[window_host.hpp](include/infiltratr/window_host.hpp) defines the renderer boundary.
OpenWindowTagList applies window size, title, parent, modality and resizability.
BuildEasyRequestArgs builds a notification or choice requester. SysReqHandler
presents it once. The caller releases its reference with FreeSysRequest, including
after an asynchronous start. The renderer must deliver exactly one completion on
the display thread. A dismissed or invalid answer maps to the cancel button.
The owner must remain valid through presentation and the client through completion.
