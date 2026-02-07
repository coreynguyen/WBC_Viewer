# WBC Viewer

A native Win32 viewer and export tool for legacy **Webshots Desktop** collection files (`.wbc`).

Built from scratch with pure Win32/GDI — no frameworks, no runtime dependencies. The `.wbc` binary format was reverse-engineered from hex analysis of original Webshots Desktop v1.x archives.

![WBC Viewer Preview](preview.jpg)

> **⚠️ Compatibility Notice**
> This tool targets the **classic unencrypted WBC format** used by Webshots Desktop v1.x (circa 1999–2003).
> Files must begin with magic bytes `AB 16 FA 95`. It does **not** support the later encrypted `.wbz` format (`43 AB 91 67`), the Webshots Smile / Threefold Photos era formats, or encrypted `.wbc` variants from v2.0+.

---

## Background

In the late 1990s and early 2000s, [Webshots](https://en.wikipedia.org/wiki/Webshots) was the dominant desktop wallpaper platform. Created in 1995 by Auralis, Inc. in San Diego, it started as a sports screensaver sold at retail and evolved into one of the earliest photo-sharing services on the web. Users could download curated collections of high-resolution photography — landscapes, nature, travel, cityscapes — stored in proprietary `.wbc` container files.

By 2001 the company was profitable. By 2004 it had over 200,000 paid subscribers and was the #1 photo-sharing destination on the web, ranking as a top-50 media property. CNET Networks acquired Webshots for $71 million in 2004, then sold it to American Greetings in 2007 for $45 million. After being sold again to Threefold Photos in 2012, the original service was shut down. The newer "Smile by Webshots" application used different encrypted formats and could not open legacy `.wbc` files.

Before the company shifted to DRM and encryption around 2002, the desktop software used a straightforward proprietary container — no obfuscation, just raw JPEG and BMP data behind a simple header. This project reverse-engineers that early format to recover images that have been locked away on backup CDs and old hard drives for over two decades.

## Features

- **Browse & Preview** — Thumbnail strip with full-size JPEG viewer and checkerboard transparency background
- **Zoom & Pan** — Mouse wheel zoom anchored to cursor position, click-drag panning, keyboard shortcuts
- **Export** — Single image or batch export to JPEG
- **Defragment** — Compact archives with wasted space from deleted entries
- **Dark / Light Theme** — Auto-detects Windows 10/11 system preference, with manual override (Auto / Dark / Light)
- **Custom-Drawn UI** — Owner-drawn menubar, toolbar, and status bar for consistent theming
- **Drag and Drop** — Drop `.wbc` files directly onto the window
- **Zero Dependencies** — Single `.cpp` file, compiles with MinGW, runs on Windows XP through Windows 11

## Compatibility

Check the first four bytes of your file in a hex editor before using this tool.

| | **Supported** ✅ | **Not Supported** ❌ |
|---|---|---|
| **Magic Bytes** | `AB 16 FA 95` | `43 AB 91 67` and others |
| **Encryption** | None (plaintext JPEGs) | XOR / Bit-shifting / AES |
| **Software Era** | Webshots Desktop v1.0–1.3 (1999–2003) | v2.0+ / Smile / Threefold (2002–2012) |
| **File Extensions** | `.wbc` (classic collections) | `.wbz`, `.wb1` (encrypted) |

If the header starts with `AB 16 FA 95`, this tool will handle it. Anything else is rejected to prevent data corruption.

## Building

### Requirements

- [TDM-GCC 32-bit](https://jmeubank.github.io/tdm-gcc/) or any MinGW distribution
- [Code::Blocks](https://www.codeblocks.org/) (optional — project file included)

### Command Line

```bash
g++ -o WBC_Viewer.exe wbc_viewer.cpp -DUNICODE -D_UNICODE -DWINVER=0x0501 -D_WIN32_WINNT=0x0501 -lgdi32 -lole32 -loleaut32 -lcomctl32 -lcomdlg32 -lshlwapi -luuid -ldwmapi -mwindows
```

### Code::Blocks

Open `WBC_Viewer.cbp` and build. The project is pre-configured for TDM-GCC 32-bit with all required linker flags.

## Keyboard Shortcuts

| Key | Action |
|-----|--------|
| `Ctrl+O` | Open archive |
| `Ctrl+S` | Export current image |
| `Ctrl+Shift+S` | Export all images |
| `←` / `→` | Previous / Next image |
| `+` / `-` | Zoom in / out |
| `0` or `1` | Actual size (100%) |
| `F` | Fit to window |
| `F5` | Defragment archive |
| Double-click | Toggle fit ↔ 100% |

## Format Documentation

See the [Wiki](../../wiki) for a complete reverse-engineered specification of the WBC binary format, including the file header layout, image table structure, descriptor block fields, and data organization.

## Related Tools

- [Ultimate Webshots Converter](https://sourceforge.net/projects/uwc/) — Supports WBC, WBZ, WB1, and WBD formats (includes encrypted variants)
- [XnView](https://www.xnview.com/) — General-purpose image viewer with WBC import support
- [BioniX Wallpaper](https://www.bionixwallpaper.com/) — Wallpaper manager that can open WBC/WB1 files

## License

This project is released into the public domain under the [Unlicense](LICENSE).
