Chat Window 1.0.1 for Dirt Town
A small text chat for the players in a hosted game.

Needs the Dirt Town Mod Loader 4.0 or newer (version.dll in the game folder).
EVERY player who wants to chat needs this mod. Players without it can still
play; they just don't see the chat.

Install
  Unzip into the game folder, so you get
  Dirt Town\mods\chat_window\chat_window.dll
  Then restart the game.

Use (while on a site)
  F4        opens the chat, ready to type
  Enter     sends, and gives the keyboard back to the game
  Esc       stops typing, the window stays open
  F4 or X   closes the window while you are typing
  Drag the CHAT heading to move it, the bottom right corner to resize it.
  Its place is remembered.
  A message that comes in while the window is closed shows as a short note.
  While you type, the game's controls don't react.

Settings: mod_configs\chat_window.ini (made on the first start)
  chat key, keep typing after sending, note when closed

If it doesn't work, look for "chat_window" in mods\modloader.log.

Uninstall: delete the mods\chat_window folder.

How it works
  It uses Steam's own messages between the players your game is already
  linked with, so there is no server. To see who that is, it watches three
  Steam functions the game calls. It writes no game code or files.
  Source and help: https://github.com/igolabs/LocalChat-for-Dirt-Town
