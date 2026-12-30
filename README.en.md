<div align="center">

<img src="docs/icone.png" width="96" alt="">

# Verre liquide

**Liquid glass for Windows context menus and windows.**
Lightweight native C++, no account, no network. Everything is off by default. The app itself is in French.

[Download](../../releases/latest) · [Français](README.md)

<img src="docs/banniere.png" alt="Two liquid glass menus">

</div>

## Features

- **Glass menus** with blur, edge refraction, a light rim and a hover pill
- **Full Windows 11 context menu**, without "Show more options"
- **Windows**: corner shape, border, glass, Mica or coloured title bar, dark title bar
- **Five editable themes**, live preview, shareable `.verre` style files
- **Full-screen pause** that detaches every effect while you play

<div align="center"><img src="docs/themes.gif" alt="The five themes"></div>

## Install

1. Get `VerreLiquide.zip` from the [latest release](../../releases/latest) and extract the **whole** folder.
2. Run `VerreLiquide.exe` and turn on an effect.

The app is unsigned, so Windows may show a warning. Keep your protection on. You can also build it yourself:

```sh
sudo apt install g++-mingw-w64-x86-64-posix
sh compiler.sh
```

> [!WARNING]
> Do not add online games to the program list. Anti-cheat software may react to a modified process.

## Memory

Images are freed when the window closes, the engine loads only once an effect is on, and only the functions you need are hooked. Private memory measured under Wine 9: 14.3 MB with the window open, **8.7 MB** in the background, against 4.6 MB for a nearly empty program. Figures on Windows will differ; the *Performances* page shows yours.

## How it works

The app loads `VerreLiquide.dll` into the programs **you** choose, File Explorer only by default, then redraws the real Windows menu. Everything goes back to normal when the app quits or crashes. **Ctrl + right-click** always opens the regular Windows menu.

Menus drawn by apps themselves (browsers, Discord, VS Code), menu bars, 32-bit programs and elevated programs are not supported.

## Credits

[MinHook](https://github.com/TsudaKageyu/minhook) by Tsuda Kageyu (BSD 2-Clause), and two [Windhawk](https://windhawk.net) mods for Windows 11 menu techniques: *Classic context menu on Windows 11* and *Disable Immersive Context Menus*.

Independent project, not affiliated with Microsoft or Apple. [MIT](LICENSE).
