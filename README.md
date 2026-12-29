# LocalChat for Dirt Town

A small text chat window for hosted (co-op) games of Dirt Town. Drag it, resize it, close it and bring it back with a key.

It is a mod for the [Dirt Town Mod Loader](https://github.com/veilednet/DirtTownModLoader), which lists it as **Chat Window**.

![The chat window: waiting for players, during play, and while typing](docs/chat-window.png)

*Pictured in the test program, so the font differs slightly from the game's.*

> **Status:** 1.0.1 passes its automated tests against a simulated game and simulated players. It has not yet been confirmed in a live session between two PCs. If you try it, please [open an issue](https://github.com/igolabs/LocalChat-for-Dirt-Town/issues) and say how it went.

## What you need

- Dirt Town on Steam, on Windows.
- [Dirt Town Mod Loader](https://github.com/veilednet/DirtTownModLoader/releases) 4.0 or newer, on a game build it recognises.
- **The mod on every PC that wants to chat.** Players without it can still play with you, but they don't see the chat. The host should have it: guests who are only linked to the host reach each other through the host's copy.

## Install

1. Install the mod loader if you don't have it. Its `version.dll` goes in the Dirt Town folder, next to `dirttown.exe`. To find that folder, right-click Dirt Town in Steam and choose **Manage > Browse local files**.
2. Download `chat_window-1.0.1.zip` from the [latest release](https://github.com/igolabs/LocalChat-for-Dirt-Town/releases/latest).
3. Close the game, then unzip into the Dirt Town folder. You should end up with this:

   ```
   Dirt Town\
     dirttown.exe
     version.dll
     mods\
       chat_window\
         chat_window.dll
         mod.toml
   ```

4. Start the game and load a site.
5. Have your friends do the same.

To check it loaded, open `mods\modloader.log` and look for `chat_window: ready: F4 opens the chat`.

**Update:** close the game and unzip the new version over the old one. Your settings are kept.

**Uninstall:** close the game and delete `mods\chat_window`. You can also delete `mod_configs\chat_window.ini`.

## Use

The chat works while you are on a site, not on the main menu.

| Action | How |
| --- | --- |
| Open the chat and start typing | F4 |
| Send, and go back to the game | Enter |
| Stop typing, leave the window open | Esc |
| Close the window | F4 again or the red X, while typing |
| Move it | While typing, drag the **CHAT** heading |
| Resize it | While typing, drag the bottom right corner |

- While you type, the game's controls don't react to the keyboard.
- The window remembers its place and size.
- A message that arrives while the window is closed shows as a short note at the top of the screen.
- The heading says how many other players are in the chat.
- Messages aren't saved. The list is empty again after a restart.

## Settings

`mod_configs\chat_window.ini` appears after the first start. Changes count within a second, without a restart.

| Setting | Default | What it does |
| --- | --- | --- |
| `chat key` | `F4` | Opens the chat. A function key also closes it while you type. |
| `keep typing after sending` | `false` | `true` keeps you in the chat after Enter. |
| `note when closed` | `true` | Shows a note for messages that arrive while the window is closed. |
| `window` | empty | Set by the mod: place and size. Empty it and restart to put the window back. |

## Troubleshooting

| Problem | Try |
| --- | --- |
| F4 does nothing | Load a site first. Then look for `chat_window` in `mods\modloader.log`. If it isn't there, check the folder layout above. |
| The log says the mod is off or was skipped | The loader or the mod doesn't support your game build. Update the loader, or open an issue with the log. |
| "Waiting for players" | Nobody has joined your game yet. |
| "Nobody else here has this mod yet" | The others need the mod too. After joining, allow about 20 seconds. |
| F4 or Enter also opens something from Crew Kit | Crew Kit uses F4 for its wardrobe and Enter for its own chat. Change `wardrobe` and set `chat = none` in `mod_configs\crew_kit.ini`, or change `chat key` for this mod. |
| F8 still opens the chat | You had 1.0.0, and your settings are kept. Set `chat key = F4` in `mod_configs\chat_window.ini`. |
| Windows or a virus scanner blocks the DLL | The DLL isn't signed. You can read the source here and [build it yourself](#build). |

When you report a problem, attach `mods\modloader.log` from both PCs. It is rewritten each time the game starts, so copy it first. Remove anything private.

## How it works

- **Messages** go through Steam's networking messages service, straight between players' games. There is no other server.
- **Who gets them:** only players your game is already connected to. The mod learns who they are by watching three Steam functions the game calls (connect, accept and close), through the game's import table in memory. It passes those calls on unchanged.
- **Incoming text** is limited in length and rate, and control characters are removed.
- **The keyboard** goes to the chat only while you type. If the game stops drawing the site, the keyboard returns to the game by itself.
- It doesn't change the game's files or code, and it uses no addresses tied to one game build.

## Build

On Linux, macOS or WSL, with Python 3 and git:

```sh
pip install ziglang
./build.sh
```

This fetches the mod loader's SDK and Dear ImGui, and makes `build/chat_window.zip`. `test/run.sh` runs the tests; it needs g++, Wine and Xvfb.

| Path | What it is |
| --- | --- |
| `src/core.h` | The chat protocol, without Windows or Steam |
| `src/chat_window.cpp` | Steam, the keyboard and the window |
| `mod/` | Files that ship beside the DLL |
| `test/` | Protocol tests, and a stand-in for the game that runs the real DLL |

## Credits

Built with the [Dirt Town Mod Loader](https://github.com/veilednet/DirtTownModLoader) SDK and [Dear ImGui](https://github.com/ocornut/imgui), both under the MIT License. See [THIRD-PARTY-LICENSES.txt](mod/THIRD-PARTY-LICENSES.txt).

This is an unofficial fan-made mod. It is not affiliated with the makers of Dirt Town or with Valve.
