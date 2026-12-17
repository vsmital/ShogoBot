shogobot @VERSION@ - multiplayer bots for Shogo: Mobile Armor Division
==================================================================

You need the game, version 2.2 (made and tested with the GOG release).
Unpack this folder anywhere. It changes no files of the game.

PLAY
  1. Double-click shogobot-launch.exe. The game's multiplayer wizard opens.
  2. Choose "Host a new session" and click through to the list of levels.
  3. Keep only levels that start with OF_ (on foot), then click Finished.
  The bots join once you are in. They do not play on mech levels (MCA_).

  Friends join your game as usual; only the host needs shogobot.

DEDICATED SERVER
  Double-click "Dedicated server.bat" and set up the server in its wizard.

SETTINGS
  Without a settings file: 4 bots, skill 3. To change that, copy
  shogobot.ini.example to %LOCALAPPDATA%\shogobot\shogobot.ini and edit it
  there (number of bots, skill 1 to 5). It stays when you update shogobot.
  Restart the game after a change. A file in this folder is not read.
  Too hard? Start with skill = 1 or 2.
  Bots run as fast as you do, whatever "Run speed" the host sets.
  The command line wins over the file:
     shogobot-launch.exe --bots 6 --skill 1,3,5

IF SOMETHING IS WRONG
  "game folder not found": start it with  --game "C:\path\to\Shogo",
     or unpack these files into the game's folder.
  No bots: the level must start with OF_. Another version of the game than
     2.2 is recognised and left alone, without bots.
  Virus warning: shogobot works by loading its DLL into the game as it
     starts, which some scanners distrust.
  Log:  %LOCALAPPDATA%\shogobot\shogobot.log  (the last start)
        %LOCALAPPDATA%\shogobot\shogobot.old.log  (the one before)

REMOVE
  Delete this folder and %LOCALAPPDATA%\shogobot (your settings are there).

Unofficial; not connected with the makers or owners of Shogo. Contains none of
the game's files. Licence: LICENSE.txt, NOTICE.md and the licenses folder.
