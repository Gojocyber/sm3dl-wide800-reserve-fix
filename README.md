# Super Mario 3D Land EU/US — Wide 800x240 + Reserve Item Fix (Beta)

New 3DS/XL, 3D slider down. **EU v1.13 / US v0.3-beta. US reserve-item fix tested by Leo (v0.1 had a typo that stopped the US fix).**

**⚠️ Still BETA — it may crash.** Resolution switching is NOT live: changing Display Original/Wide in the **L+SELECT** Options menu applies only after restarting the game. To return to the original resolution, you must restart the game.

The Options menu opens with **L+SELECT** (changed from R+SELECT, which conflicted with 3dsrecorder).

Includes Wide 800x240 single-pass (`code.ips`, HUD once, CaptureScreen fix) + reserve item/flower centering plugin (`.3gx`).

## Install

Install only your region, keeping the same paths under `sd:/luma/...`:

- EU `0004000000053F00`: `code.ips` in `sd:/luma/titles/0004000000053F00/`, plugin in `sd:/luma/plugins/0004000000053F00/`
- US `0004000000054000`: `code.ips` in `sd:/luma/titles/0004000000054000/`, plugin in `sd:/luma/plugins/0004000000054000/`

Enable Luma game patching + plugins. Only one `.3gx` for this game. Back up your save first. Remove both files to roll back.

Download the separate EU v1.13 or US v0.3-beta zip for your region from the GitHub Release: https://github.com/Gojocyber/sm3dl-wide800-reserve-fix/releases/tag/v0.2-beta-update

## Known issue

Brief stretched pale "ghost" of the reserve item when touching/eating it. Cosmetic only; main item is centred. Resolution switching is not live — restart the game after changing Display Original/Wide in the L+SELECT Options menu.

## Beta

Still beta, may crash. Planned 60 FPS work, no date/guarantee yet.

Developed by **GoJo-San**. Credits: Wide method by **Raihwy3**; thanks to **metroid maniac**; US testing by **Leo**. No game files — use your own copy.

See `LICENSE.txt`. Source is provided for viewing/reference only.
