# Intuition

`intuition.so` draws menus and translates pointer and keyboard events into application commands.
It uses the [menu layout](include/infiltratr/menu_v1.h) supplied by [GadTools](https://github.com/Infiltrator-Projects/GadTools).
Each window has its own state. Applications can use the C menu interface independently or use the [native window interface](include/infiltratr/intuition/window.hpp).

## Native windows

`OpenWindow`, `CloseWindow`, `WindowLimits` and `SetWindowTitles` manage desktop windows.
A parented window uses `Request` and `EndRequest`. The application supplies an icon callback, window class and sizing policy.
`EasyRequestArgs` prepares a message and invokes the caller's presenter. GadTools supplies a standard presenter.
`ActivateGadget` selects the focus and `DoubleClick` compares event times.

`BeginRefresh` returns a canvas. Use `PrintIText`, `IntuiTextLength`, `DrawBorder` and `DrawImage` before `EndRefresh`.
A Raster contains rows of 32-bit pixels. Decoding files and deciding what to display belong to the application.
Use `SetMenuStrip` to initialise a layout and `ItemAddress` to look up an entry. `OnMenu` and `OffMenu` change an application's mutable entries.
These Amiga names identify native Linux functions. The window API uses the project's C++17 types.

## Using the shared library

Load `/System/Libraries/intuition.so` and resolve `infiltratr_intuition_v1`.
The [public C interface](include/infiltratr/intuition_v1.h) works from C and C++.
Check the returned table's version and size before calling it.

1. Use GadTools to lay out the groups for the current canvas. Initialise one `IfMenuStateV1` with `init` and the size of the state. Keep the layout and definitions alive. Reinitialise after changing the layout or resizing the window.
2. Give `event` the pointer position in canvas pixels, one press per click, wheel steps, key presses or a dismissal when the window loses focus. An application can open a context menu with `popup` and the corresponding group index.
3. Handle the result flags independently. `IF_MENU_CONSUMED` reserves the event for the menu. `IF_MENU_REPAINT` requests a fresh frame. `IF_MENU_COMMAND` returns the selected command string. Dispatch it before changing or releasing the menu definitions.
4. Draw the window contents first. Call `paint` last to overlay the menu. The canvas uses 32-bit ARGB pixels and a stride measured in pixels. Use the same font measurements as GadTools. The text callback must clip to the rectangle provided and follow the requested alignment. Pass a null palette to use the standard colours.

```c
#include <infiltratr/intuition_v1.h>

uint32_t handle_menu(const IfIntuitionV1 *ui, IfMenuStateV1 *window_menu,
                     const IfMenuEventV1 *input, void (*dispatch)(const char *))
{
    const char *command = 0;
    uint32_t result = ui->event(window_menu, input, &command);
    if (result & IF_MENU_COMMAND) dispatch(command);
    return result;
}
```

## Menu behaviour

F10 opens the first menu. Alt and a title mnemonic open that menu.
Arrow keys move between titles and selectable rows. Home and End jump to the first and last available entries.
Enter and Space select a command. Escape dismisses one level. Left returns from a submenu.
The mouse wheel scrolls long menus. Clicking outside dismisses the menu.
Disabled commands and separators cannot be activated.
When a shortcut and a mouse selection refer to the same command, both return the identical application command ID.

## Build

GitHub Actions assembles the Linux amd64 library and headers in the `intuition-amd64` artifact.
The shared object has no GUI toolkit dependency. Window events, text drawing and canvas storage are available from the same library.
