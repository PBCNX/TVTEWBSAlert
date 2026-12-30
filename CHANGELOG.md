# Changelog

## 0.1.1 — 2026-12-30

- Warnings with a curly apostrophe, a long dash or Ñ are shown correctly.
- Black warning text without a background is shown in white.
- Warnings for other areas now use the quiet strip without a chime after a fresh install. Saved Show nothing, Quiet strip and Full band choices are kept.
- Closing TVTest while EWBS Alert settings are open no longer crashes.
- The settings window shows the PBCNX logo, the plugin version and a link to the project page.
- Station colors in warning text are now decoded correctly.
- Philippine warning areas are named and grouped like the TVTest bar, with the viewer's area first.
- The plugin reports its warning state so other plugins can coordinate with it.

## 0.1.0 — 2026-12-25

First release.

- Shows an EWBS emergency warning from the channel being watched as a band over the video, with the named areas, the station's own words and colors, and the raw area codes. With no station words, the band says "Emergency warning in effect".
- Plays a built-in two-tone chime once for a new warning when the picture is on. It does not loop, and sound can be turned off. A new channel's warning can ring again; seeking within the same recording stays quiet.
- Reads both the emergency descriptor and the station text, so a warning stays until its own end, clear, or text timeout. It keeps the band through pauses and seeks.
- Supports TVTest-PHL location matching for the Philippines: a selected location receives warnings that cover it. Warnings with unknown or non-Philippine areas are never filtered. Other-area warnings can be hidden, shown as a quiet strip, or shown as a full band without a chime.
- Has Automatic, Always and Off warning modes, with sound and area choices saved.
