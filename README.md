# WD Film (`v2.0.0-beta.2` Beta)

WD Film is a film darkroom for still photos, DaVinci Resolve video grading, and OBS streams, made by Werewolf Dynamics.

**Try it in your browser:** [xbombjackx.github.io/wdfilm-releases](https://xbombjackx.github.io/wdfilm-releases/)
Everything runs locally on your graphics card via WebGPU, so your photos are never uploaded anywhere.

**Browser requirement (GPU + Hardware Acceleration):** Running WD Film in the browser requires a working GPU and a desktop WebGPU browser (Chrome or Edge) with **graphics acceleration turned ON**. If you previously turned hardware acceleration off for OBS or Discord screen capture, turn *"Use graphics acceleration when available"* back on in `chrome://settings/system` (or `edge://settings/system`) and relaunch, or the viewport will stay blank.

## Downloads (Windows, macOS Universal 2, and Web)

Grab the zip you want from the [v2.0.0-beta.2 release page](https://github.com/xBombjackx/wdfilm-releases/releases/tag/v2.0.0-beta.2):

### Windows (64-bit, Windows 10/11, DirectX 12 or Vulkan GPU)

| Download | What's Inside | How to Install |
| --- | --- | --- |
| `WDFilm-v2.0.0-beta.2-Windows-Standalone.zip` | Desktop darkroom app (`wdfilm.exe`), command-line tool (`wdfilm_cli.exe`), and editor scripts (`integrations/`) | Unzip anywhere (keep `wdfilm.exe` and `webgpu_dawn.dll` together) and run `wdfilm.exe` |
| `WDFilm-v2.0.0-beta.2-Resolve-OFX.zip` | 64-bit OpenFX plugin for DaVinci Resolve (`wdfilm.ofx.bundle`) | Close Resolve, unzip, double-click `Install-Resolve-Plugin.bat` |
| `WDFilm-v2.0.0-beta.2-OBS-Filter.zip` | 64-bit OBS Studio 30+ video filter (`wdfilm-obs`) | Close OBS, unzip, double-click `Install-OBS-Plugin.bat` |

### macOS (Universal 2 for Apple Silicon `arm64` & Intel `x86_64`, macOS 12.0+ with Metal)

| Download | What's Inside | How to Install |
| --- | --- | --- |
| `WDFilm-v2.0.0-beta.2-macOS-Standalone.zip` | Desktop darkroom app (`WD Film.app`), command-line tool (`wdfilm_cli`), `Remove-Quarantine.command`, and editor scripts (`integrations/`) | Unzip, run `Remove-Quarantine.command` once (or `xattr -cr "WD Film.app"`), and open `WD Film.app` |
| `WDFilm-v2.0.0-beta.2-macOS-Resolve-OFX.zip` | Universal 2 OpenFX plugin for DaVinci Resolve (`wdfilm.ofx.bundle`) | Close Resolve, unzip, run `Install-Resolve-Plugin.command`, and enter your macOS password |
| `WDFilm-v2.0.0-beta.2-macOS-OBS-Filter.zip` | Universal 2 OBS Studio 30+ video filter (`wdfilm-obs.plugin`) | Close OBS, unzip, and run `Install-OBS-Plugin.command` |

### Browser Bundle & Checksums

- `WDFilm-v2.0.0-beta.2-HTML5-WebGPU.zip` - Self-contained browser WebGPU bundle (`index.html`, `index.js`, `index.wasm`).
- `SHA256SUMS.txt` - SHA-256 checksums for all release archives.

**Note on Windows SmartScreen & macOS Gatekeeper:** These beta builds aren't Authenticode-signed or Apple-notarized yet (macOS bundles are ad-hoc signed).
- **Windows:** If SmartScreen shows *"Windows protected your PC"* on first run, click **More info** -> **Run anyway**.
- **macOS:** If Gatekeeper blocks `WD Film.app` or a `.command` installer on first run, right-click it and choose **Open** (or allow it under **System Settings -> Privacy & Security -> Open Anyway**, or run `xattr -cr` on the extracted folder in Terminal).

## RAWs, JPEGs, and Phone Photos

Camera RAW files (`.RAF`, `.CR3`, `.ARW`, `.NEF`, `.DNG`), 16-bit TIFFs, and OpenEXR files go straight into the darkroom pipeline.

You don't need RAW files to use it, though. Regular JPEGs, PNGs, and phone photos work too. Film presets usually look harsh on JPEGs because the camera or phone already baked its own contrast curve and sharpening into the file. When you open a JPEG or PNG in WD Film, it undoes that baked contrast back to flat scene light first, gives bright lamps and windows headroom so halation can bloom naturally, reads wide-gamut `Display P3` color from modern phones and cameras, and cleans up JPEG blockiness and sharpening edges before adding film grain.

If you load an image that is already flat (such as a flat scan or render), uncheck **Un-Tone-Map Photo Shadows** under **1. In Camera (Shoot)** so WD Film leaves the curve alone.

## Quick Setup

### Standalone Darkroom (`wdfilm.exe`, `WD Film.app`, or Browser)
1. Drag and drop a RAW file, JPEG, phone photo, PNG, TIFF, EXR, or `.cube` LUT onto the window (or click **Open Photo / RAW...**).
2. Pick from 35 built-in film stocks (color negative, slide, cinema, black and white, and vintage stocks), choose a film gate size (`16mm` up to `4x5`), and dial in push/pull development, printer lights or enlarger color head, paper pre-flash, halation, and grain.
3. Export 16-bit TIFF, 16-bit OpenEXR, 8-bit JPEG, or a 3D `.cube` LUT, or batch-render a multi-photo Film Roll.
4. Press **F1** (or click **Tips & Tricks**) for keyboard shortcuts and sample darkroom setups.

### DaVinci Resolve (`WD Film` OpenFX)
1. Close DaVinci Resolve, extract the zip, and run `Install-Resolve-Plugin.bat` on Windows (approve the Administrator prompt) or `Install-Resolve-Plugin.command` on macOS (enter your macOS password to install into `/Library/OFX/Plugins/`).
2. Open Resolve, go to the **Color** page, find **WD Film** in the Effects Library, and drag it onto a node.
3. Set **Input Color Space** to match what feeds that node:
   - Resolve Color Managed (DWG): `DaVinci Wide Gamut / Intermediate`
   - ACES projects: `ACEScct` or `ACEScg`
   - Standard timeline: `Rec.709 / Gamma 2.4`
   - Unconverted camera log clip: pick your log space (`LogC3`, `LogC4`, `S-Log3`, etc.)
4. Leave **Output Color Space** on `Match Input` if WD Film sits inside a color-managed node tree before Resolve's output transform. Pick a display space (`Rec.709`, `sRGB`, `P3-D65`, `Rec.2100 PQ`) if you're grading manually at the end of the chain.
5. Click **Match Clip Exposure** if you want WD Film to set a starting `Exposure (EV)` for the current clip (optional, and undoable with `Ctrl+Z` / `Cmd+Z`).

### OBS Studio (`WD Film` Filter)
1. Close OBS Studio, extract the zip, and run `Install-OBS-Plugin.bat` on Windows (approve the Administrator prompt) or `Install-OBS-Plugin.command` on macOS (installs into `~/Library/Application Support/obs-studio/plugins/`).
2. Open OBS, right-click your camera (`Video Capture Device`) or scene, and click **Filters**.
3. Click the **`+` button under `Effect Filters`** (the bottom list, not `Audio/Video Filters` at the top) and pick **WD Film**.
4. Choose any of the 35 built-in stocks, or switch to **Custom LUT File (`.png` / `.cube`)** to load a grade you exported from the darkroom app.

## Bugs and Feedback

If something breaks or looks off on your camera files, GPU, Resolve setup, or OBS stream, open an issue on [GitHub Issues](https://github.com/xBombjackx/wdfilm-releases/issues).

## License

- The WD Film darkroom app (`wdfilm`, `WD Film.app`, `wdfilm_cli`) and DaVinci Resolve plugin (`wdfilm.ofx.bundle`) are closed-source freeware/donoware binaries by Werewolf Dynamics. Open-source library notices are listed in [`THIRD_PARTY_NOTICES.txt`](THIRD_PARTY_NOTICES.txt) (including unmodified LibRaw 0.22.3 under CDDL-1.0).
- The OBS Studio filter (`wdfilm-obs` / `wdfilm-obs.plugin`) is a standalone open-source plugin under **GPL-2.0-or-later**. Its full source code is in [`obs/`](obs/) (see [`obs/LICENSE`](obs/LICENSE)) and inside `WDFilm-v2.0.0-beta.2-OBS-Filter.zip` and `WDFilm-v2.0.0-beta.2-macOS-OBS-Filter.zip`.
