<div align="center">

<img src="docs/icone.png" width="96" alt="">

# WinShift

**A liquid glass taskbar, context menus and windows for Windows 11.**
Native C++, no account, no network. Everything is off by default. In English and French.

[Download](https://github.com/6c75636173/WinShift/releases/latest) · [Français](README.md) · [Changelog (French)](CHANGELOG.md)

<img src="docs/bureau.jpg" alt="A desktop with the WinShift taskbar">

</div>

## Features

- **Taskbar**: pinned and running apps, app launcher with search, control centre with brightness and per-app volume, notification area icons, music and Discord call bubbles, icon zoom, window previews, auto-hide, multiple monitors
- **Context menus**: five editable themes, full Windows 11 menu, middle-click an entry to hide it
- **Windows**: corners, borders, title bars, active window colour, keyboard shortcuts
- **Accessibility**: full keyboard navigation, names and states for screen readers
- **Performance**: memory view, battery saver, full-screen pause
- **Shareable styles** in small `.winshift` files

<div align="center"><img src="docs/zoom.gif" alt="Icons growing under the cursor"></div>

<div align="center"><img src="docs/settings-en.png" width="720" alt="The WinShift settings window in English"></div>

<sub>Screenshots come from a test environment with demo apps, music and call.</sub>

## Install

1. Get `WinShift.zip` from the [latest release](https://github.com/6c75636173/WinShift/releases/latest) and extract the **whole** folder.
2. Run `WinShift.exe` and turn on an effect.

The app is unsigned, so Windows may show a warning. Keep your protection on. You can also build it yourself on Ubuntu 24.04 or WSL:

```sh
sudo apt install g++-mingw-w64-x86-64-posix
sh compiler.sh
```

> [!WARNING]
> Do not add online games to the program list. Anti-cheat software may react to a modified process.

## How it works

The taskbar is a WinShift window; the Windows one is only hidden. For glass menus, `WinShift.dll` is loaded into the programs **you** choose, File Explorer only by default. Everything goes back to normal when the app quits, and `WinShiftSecours.exe` restores the Windows taskbar and your windows after a crash. **Ctrl + right-click** always opens the regular menu.

To show notification area icons, WinShift receives the messages apps send to the Windows taskbar, then passes them on. Nothing is stored. Brightness only appears on displays that Windows can control; external monitors may need DDC/CI turned on in their own menu.

This is beta software. Create a restore point before replacing your taskbar.

## Credits

[MinHook](https://github.com/TsudaKageyu/minhook) by Tsuda Kageyu (BSD 2-Clause), two [Windhawk](https://windhawk.net) mods for Windows 11 menu techniques, [ManagedShell](https://github.com/cairoshell/ManagedShell) for understanding how Windows passes notification icons around, and [Glass Dock](https://github.com/Nixouuu/glass-dock) by Nixouuu as inspiration for the taskbar. WinShift's code and artwork are original.

Independent project, not affiliated with Microsoft, Apple or Discord. [MIT](LICENSE).
