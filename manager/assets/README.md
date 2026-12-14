# Slotsloader Manager assets

- `slotsloader.ico`: the swatch fan logo (Dec 2026), a Windows ICO with 16, 20, 24, 32, 40, 48, 64 and 128 pixel 32-bit entries plus a 256 pixel PNG entry (alpha preserved). `build.ps1` uses it as the executable icon and embeds the same bytes as the `SlotsInstaller.AppIcon` resource for form and dialog icons.
- `slotsloader.svg`: the logo's vector master. The thin dark keyline around each swatch keeps the white swatch visible on light taskbars and in light Explorer.
- The Slotsloader the app installs is no longer an asset here: `build.ps1` embeds the repository's `dependencies.json` (its approved `slots_loader` entry) as `SlotsInstaller.Dependencies.json` (1.0.19).
