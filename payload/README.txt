GANGSTERS: ORGANIZED CRIME - WINDOWS 11 PATCH
=============================================

Makes the GOG release of Gangsters: Organized Crime (1998) run on modern Windows 11 PCs and
high-resolution monitors: it no longer crashes at startup, music plays, and the game is scaled
to fill your screen.

WHAT IT FIXES
  * "gangsters.exe cannot be started" / crash a couple of seconds after launch
  * "Unable to start game as I can't access the direct draw driver" (256-colour mode error)
  * No music on Windows 10/11
  * Tiny window on 1440p / 4K screens (now scaled full screen, 4:3 preserved)
  * Menu buttons in the wrong place / unreadable on scaled displays
  * Crash when starting a new game (invalid sprite frame)
  * Needing to run the game as administrator

INSTALL
  1. Close the game.
  2. Double-click Install.bat. It finds your GOG copy automatically (or asks for the folder).
     It asks for administrator permission only if the game is in a protected folder.
  3. Start the game as usual from GOG Galaxy.

UNINSTALL
  Double-click Uninstall.bat. The original DSETUP.dll is restored and the patch files are removed.

SETTINGS
  ddraw.ini            display: fullscreen/windowed, scaling filter (see the Shaders folder)
  gangsters_patch.ini  fixes and debug switches
  Both are in the game folder. Alt+Enter toggles fullscreen/windowed.
  If something misbehaves, set the trace_* lines in gangsters_patch.ini to 1 and look at
  gangsters_patch.log in the game folder.

NOTES
  * This patch contains no game files. You need your own copy of the game.
  * The game's menu buttons are real Windows controls; the patch repositions and redraws them.
  * Uses cnc-ddraw (MIT) and miniaudio (public domain); see the licenses folder.
