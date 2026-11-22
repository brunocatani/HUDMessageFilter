# AGENTS.md — HUDMessageFilter

HUDMessageFilter is a Fallout 4 VR F4SE plugin that hides every HUD message line (script notifications, item added,
mod chatter such as "<mod> installed" or "added to leveled lists", and the radio's "<station> signal found."), the
compass, quest notices and tutorial help messages.

- How: Fallout4VR.exe 1.2.72.0 sends every HUD message line as a `ShowHUDMessageEvent` through one
  `BSTEventSource<ShowHUDMessageEvent>::Notify`, from three places (`SendHUDMessage::ShowHUDMessage`, its radio-icon
  variant and a tail-calling sender). Those three calls are redirected to a function that only logs the message.
  The plugin verifies Notify's bytes and each call site before patching and loads nothing if any differs.
- HUD panels: `compass_GRP` (in `world_HMD_status.nif`) and `quest_:0` (quest started / completed / objective
  notices), `questAnim__:0` (quest animation) and `message_:0` (notifications and tutorial help messages) in
  `world_HMD_info.nif`, found under the player's `uprightHmdNode` / `hmdNode`, are scaled to 0 each time the HMD HUD
  menus open or a load ends. Loose copies of those meshes with the same edit do not replace the ones in
  `Fallout4_VR - Main.ba2`.
- What it does not touch: subtitles, location, stealth, condition, low-battery and the status (health, ammo) panels.
- Build and deploy: `cmake --preset custom-fast`, then `cmake --build build-fast --config Release`. Deploys
  `HUDMessageFilter.dll` and its PDB to `F4SE/Plugins` under the mod folder set by `COPY_PLUGIN_BASE_PATH` in
  `CMakeUserPresets.json`.
- Runtime identity: DLL and F4SE registration `HUDMessageFilter`; log
  `Documents\My Games\Fallout4VR\F4SE\HUDMessageFilter.log`, one `hidden:` line per HUD message.
