# HUD Message Filter

A Fallout 4 VR F4SE plugin that hides HUD clutter: every HUD message line (script notifications, item added, mod chatter such as "<mod> installed", the radio's "<station> signal found."), the compass, quest notices and tutorial help messages.

**HUD Message Filter is a personal mod.** The author will not release it on Nexus Mods, so do not expect it there: what is in this repository is all that is provided. It has no packaged release and no support, and you build and use it at your own risk. You may use its code in your own mods. You may not release it, or bundle it into your own mod, mod list or pack, without the author's explicit permission. See [License](#license).

## What it leaves alone

Subtitles, the location, stealth, condition and low-battery displays, and the status panels (health, ammo).

## Requirements

Fallout 4 VR 1.2.72.0 and F4SEVR. The plugin checks the game's code before it changes anything and loads nothing if it differs.

Each hidden message is written to `Documents\My Games\Fallout4VR\F4SE\HUDMessageFilter.log`.

## Building from source

There is no packaged release. [AGENTS.md](AGENTS.md) describes how it works and where the build deploys.

```powershell
cmake --preset custom-fast
cmake --build build-fast --config Release
```

## License

[Personal Mod License](LICENSE): the GNU GPL v3's terms with two added rules. In short:

- You may read, build, run and change HUD Message Filter for yourself.
- You may copy parts of its code into a different mod of your own. Those parts are then under the GNU GPL v3.
- You may not release HUD Message Filter, a build of it or a renamed or repackaged version of it, on Nexus Mods or any other mod site, mod list, collection or pack, without the author's explicit permission.
- You may not bundle it into your own mod, mod list or pack without that permission. Name it as a requirement and link to this repository.

The license text decides; this summary does not replace it.
