# AGENTS.md — HUDMessageFilter

HUDMessageFilter is a Fallout 4 VR F4SE plugin that keeps script and mod chatter off the HUD: messages such as
"<mod> installed", "<mod> MCM control quest initialized", "added to leveled lists", settings holotapes and the radio's
"<station> signal found." are dropped; every other HUD message is shown unchanged.

- How: Fallout4VR.exe 1.2.72.0 sends every HUD message line as a `ShowHUDMessageEvent` through one
  `BSTEventSource<ShowHUDMessageEvent>::Notify`, from three places (`SendHUDMessage::ShowHUDMessage`, its radio-icon
  variant and a tail-calling sender). Those three calls are redirected to the filter; it checks the message text
  against the fragments in `kHidden` (`src/Plugin.cpp`), case-insensitive, and calls the original Notify for the rest.
  The plugin verifies Notify's bytes and each call site before patching and loads nothing if any differs.
- What it does not touch: quest, location, level-up and other notices that use their own events.
- Build and deploy: `cmake --preset custom-fast`, then `cmake --build build-fast --config Release`. Deploys
  `HUDMessageFilter.dll` and its PDB to `F4SE/Plugins` under the mod folder set by `COPY_PLUGIN_BASE_PATH` in
  `CMakeUserPresets.json`.
- Runtime identity: DLL and F4SE registration `HUDMessageFilter`; log
  `Documents\My Games\Fallout4VR\F4SE\HUDMessageFilter.log`, one line per HUD message (`shown:` or `hidden:`), which is
  where new fragments come from.
