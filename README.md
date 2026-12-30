# EWBS Alert

**Important:** EWBS Alert only shows a warning that the channel you are watching sends, while TVTest is running. It does not replace official warnings from the authorities, and nobody should rely on it alone. Use the official emergency information for your area.

EWBS Alert is a plugin for TVTest. When a channel broadcasts an EWBS emergency warning, the plugin shows its warning band over the video and, when sound is on, plays a short chime.

EWBS Alert comes with the Philippine Suite. There is no separate download.

## Install

1. Close TVTest.
2. Copy `TVTEWBSAlert.tvtp` from the Philippine Suite to TVTest's `Plugins` folder, beside the TVTest program file. Keep the file name as it is.
3. Start TVTest. The plugin is enabled by default. If it appears as off in TVTest's plugin list, turn it on there.
4. Open its settings from TVTest's plugin list: **EWBS Alert → Settings**.

The plugin is listed as **EWBS Alert** with the description **Shows emergency warnings on screen**. Its settings are stored in `TVTEWBSAlert.ini` next to the plugin file.

## What you see and hear

- **Full band:** a dark red title with the affected area and area codes, and a black panel with the station's own message and colors at the bottom of the video. If the station sends no words, it says `Emergency warning in effect`.
- **Quiet strip:** a shorter red strip with the area and the station's words. It never plays the chime.
- **Chime:** a built-in two-tone signal, played twice, once for a new warning when the picture is on. It does not loop. The channel being watched can send emergency warnings for other areas; see the setting below.

## Settings

### Warning

- **Automatic (default):** show warnings from ordinary and non-Japanese channels. The plugin stands aside when the stream clearly identifies itself as a Japanese broadcast. If the stream does not say what it is, TVTest's region setting helps decide.
- **Always:** show every EWBS warning, including Japanese ones. This also shows other-area warnings as a full band with the chime.
- **Off (kept across restarts):** hide all warnings and remain inactive. Disabling EWBS Alert in TVTest's plugin list lasts only until the next start; choose Off to keep it off.

### Warnings for other areas

For TVTest-PHL with a Philippines location selected, a warning may be for somewhere else. This setting controls those warnings in Automatic mode:

- **Show nothing:** other-area warnings show nothing and do not chime.
- **Quiet strip, no chime (default):** show the short strip with the area and the station's words, without a chime.
- **Full band, no chime:** show the full band, without a chime.

A fresh install uses the quiet strip when `OtherAreas` is not saved. A saved Show nothing, Quiet strip or Full band choice is kept.

A warning for your location still shows the full band and chimes. Warnings that carry no area, or no Philippine area code, cannot be checked and are never filtered. With no location selected in TVTest (Show All Alerts), all warnings are shown in full. When the plugin's `Warning` is Always, every warning is shown in full with its chime regardless of this setting.

TVTest-PHL reads the viewer location from its own settings. Changing it there is picked up without restarting.

### Sound alarm

On by default. Turn it off to keep the visual warning only. A warning acknowledged with sound off does not ring later when sound is turned back on.

## Tested with

- TVTest-PHL, 64-bit.

Other TVTest builds and other versions of TVTest have not been tested.

## Build

The build needs Visual Studio 2022 with the MSVC v143 build tools and the Windows 10 SDK, plus the TVTest plug-in SDK header `TVTestPlugin.h` from a clone of [TVTest-PHL](https://github.com/PBCNX/TVTest-PHL).

Place the two repositories like this, with the TVTest-PHL clone folder named `TVtest`:

```text
<work>\TVtest\                  TVTest-PHL, which contains sdk\TVTestPlugin.h
<work>\plugins\TVTEWBSAlert\    this repository
```

Then, from `plugins\TVTEWBSAlert` in a Developer Command Prompt for Visual Studio 2022:

```text
msbuild TVTEWBSAlert.vcxproj /p:Configuration=Release /p:Platform=x64
```

The built plugin is `x64\Release\TVTEWBSAlert.tvtp`.

## License and credits

EWBS Alert is free software under **GPL-2.0-or-later**. See `LICENSE` for the license text and `NOTICE` for third-party notices.

Parts of the warning text decoder, band and chime are adapted from **OpenDTV-MOD**, Copyright (c) 2026 jpdcs and PBCNX, under the MIT License. The caption decoder is adapted in part from OpenDTV (`AribCaption.java`), Copyright (c) 2026 jpdcs, MIT License, and came through TVTCaptionDTVph, Copyright (c) 2026 PBCNX, GPL-2.0-or-later. The stream reader, video-window handling and overlay are adapted from **TVTCaptionDTVph**, Copyright (c) 2026 PBCNX, GPL-2.0-or-later. The default color table follows **ARIB STD-B24**. The Latin extension character table follows **ABNT NBR 15606-1**; the Latin special character table comes from **TVCaptionMod2** by xtne6f, whose readme allows free modification and reuse. Philippine area names and numbers follow NTC Memorandum Circular 07-12-2014, Appendix 10. Built with the TVTest plug-in SDK header by DBCTRADO (CC0).
