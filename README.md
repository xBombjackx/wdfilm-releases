# WD Film (`v2.0.0-beta.1` Public Beta)

Analog film darkroom for RAW photos, DaVinci Resolve OpenFX video grading, and OBS Studio livestreaming — by **Werewolf Dynamics**.

> **Try it in your browser (zero install):**
> **[Launch WD Film Browser Darkroom (WebGPU)](https://xbombjackx.github.io/wdfilm-releases/)**
> Works in Chrome, Edge, and other desktop WebGPU browsers. All RAW decoding and film rendering runs locally on your GPU — your photos never leave your computer.

---

## Windows Downloads (`v2.0.0-beta.1`)

Download the packages from the **[v2.0.0-beta.1 Release Page](https://github.com/xBombjackx/wdfilm-releases/releases/tag/v2.0.0-beta.1)**:

| Package | What It Is | Install |
| --- | --- | --- |
| **`WDFilm-v2.0.0-beta.1-Windows-Standalone.zip`** | Desktop RAW film darkroom (`wdfilm.exe`), CLI batch/LUT tool (`wdfilm_cli.exe`), and external editor helpers (`integrations/`) | Unzip anywhere and run `wdfilm.exe` |
| **`WDFilm-v2.0.0-beta.1-Resolve-OFX.zip`** | Native 64-bit OpenFX plugin for DaVinci Resolve (`wdfilm.ofx.bundle`) | Close Resolve, unzip, run `Install-Resolve-Plugin.bat` |
| **`WDFilm-v2.0.0-beta.1-OBS-Filter.zip`** | Native 64-bit OBS Studio 30+ livestream filter (`wdfilm-obs`) with 29 built-in stocks + custom `.png`/`.cube` LUT support | Close OBS, unzip, run `Install-OBS-Plugin.bat` |

> **Windows SmartScreen Note:** Because this is an unsigned public beta, Windows may display *"Windows protected your PC"* when launching `wdfilm.exe` or the `.bat` installers. Click **More info** -> **Run anyway**. Checksums are published in `SHA256SUMS.txt` on the release page.

---

## Quickstart

### 1. Standalone Darkroom (`wdfilm.exe` or Browser WebGPU)
- Drag and drop any RAW file (`.RAF`, `.CR3`, `.ARW`, `.NEF`, `.DNG`), `.TIF`, `.EXR`, `.JPG`, `.PNG`, or custom `.cube` LUT directly onto the window.
- Choose from **29 built-in film stocks** (Color Negative, Slide, Cinema, Black & White, and Vintage / Lo-Fi), adjust physical film format (`16mm` through `4x5`), push/pull development, optical printer lights or darkroom enlarger head, paper pre-flash, halation, and vintage optics.
- Export **16-bit ICC TIFF**, **FP16 OpenEXR**, **8-bit 4:4:4 JPEG**, or **3D `.cube` LUTs**.
- Press **`F1`** (or click **Tips & Tricks** in the top bar) for shortcuts and one-click darkroom recipes.

### 2. DaVinci Resolve OpenFX Plugin (`WD Film`)
1. Close DaVinci Resolve and double-click `Install-Resolve-Plugin.bat` (approve the Administrator prompt).
2. Open DaVinci Resolve -> **Color** page -> **Effects Library** -> search **WD Film** and drag it onto a serial node.
3. Match **Input Color Space** to whatever feeds the node:
   - Resolve Color Managed (DWG) -> `DaVinci Wide Gamut / Intermediate`
   - ACES projects -> `ACEScct` or `ACEScg`
   - Standard timeline -> `Rec.709 / Gamma 2.4`
   - Camera log clip -> pick your camera log space (`LogC3`, `LogC4`, `S-Log3`, etc.)
4. Leave **Output Color Space** on `Same as Input` when placing WD Film inside a color-managed node tree before Resolve's Output Transform, or pick an explicit display target (`Rec.709`, `sRGB`, `P3-D65`, `Rec.2100 PQ`) at the end of a manual node tree.
5. Optional: click **Match Clip Exposure** to auto-set `Exposure (EV)` for the current frame (supports Undo).

### 3. OBS Studio Livestream Filter (`WD Film`)
1. Close OBS Studio and double-click `Install-OBS-Plugin.bat` (approve the Administrator prompt).
2. Open OBS Studio -> right-click your Camera (`Video Capture Device`) or Scene -> **Filters**.
3. Click the **`+` button under `Effect Filters`** (the **bottom** list — not `Audio/Video Filters` on top) -> choose **WD Film**.
4. Pick any of the 29 built-in film stocks, or switch to **Custom LUT File (`.png` / `.cube`)** to load a custom grade exported from the WD Film Darkroom.

---

## Feedback & Bug Reports

This is a soft-launch beta — bug reports, camera/Resolve/OBS compatibility notes, and feature feedback are welcome on **[GitHub Issues](https://github.com/xBombjackx/wdfilm-releases/issues)**.

---

## Licensing

- **WD Film Darkroom (`wdfilm`, `wdfilm_cli`) & DaVinci Resolve OpenFX Plugin (`wdfilm.ofx.bundle`)** are closed-source freeware/donoware binaries by Werewolf Dynamics. See [`THIRD_PARTY_NOTICES.txt`](THIRD_PARTY_NOTICES.txt) for open-source notices (including unmodified LibRaw 0.22.3 distributed under CDDL-1.0).
- **WD Film OBS Studio Filter (`wdfilm-obs`)** is a standalone open-source plugin licensed under the **GNU General Public License, version 2 or later (`GPL-2.0-or-later`)**. Its complete corresponding source code is published in [`obs/`](obs/) (see [`obs/LICENSE`](obs/LICENSE)) and bundled inside `WDFilm-v2.0.0-beta.1-OBS-Filter.zip`.
