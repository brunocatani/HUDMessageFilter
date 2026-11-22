# AGENTS.md — HUDMessageFilter

HUDMessageFilter is a Fallout 4 VR F4SE plugin that hides every HUD message line: script notifications, item added,
mod chatter such as "<mod> installed" or "added to leveled lists", and the radio's "<station> signal found.".

- How: Fallout4VR.exe 1.2.72.0 sends every HUD message line as a `ShowHUDMessageEvent` through one
  `BSTEventSource<ShowHUDMessageEvent>::Notify`, from three places (`SendHUDMessage::ShowHUDMessage`, its radio-icon
  variant and a tail-calling sender). Those three calls are redirected to a function that only logs the message.
  The plugin verifies Notify's bytes and each call site before patching and loads nothing if any differs.
- What it does not touch: quest, location, level-up and other notices that use their own events.
- Build and deploy: `cmake --preset custom-fast`, then `cmake --build build-fast --config Release`. Deploys
  `HUDMessageFilter.dll` and its PDB to `F4SE/Plugins` under the mod folder set by `COPY_PLUGIN_BASE_PATH` in
  `CMakeUserPresets.json`.
- Runtime identity: DLL and F4SE registration `HUDMessageFilter`; log
  `Documents\My Games\Fallout4VR\F4SE\HUDMessageFilter.log`, one `hidden:` line per HUD message.
