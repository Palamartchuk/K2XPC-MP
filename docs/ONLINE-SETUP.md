# Playing online

You need your own copy of Killzone 2 with updates 1.28 and 1.29, set up as in the [README](../README.md#setup).

Online play is off until you choose a server: press ONLINE in the launcher. The first time it asks for your name, which the other players see.

## Joining a server
You need its invitation, a `.k2invite` file. A friend sends you one, or somebody with an open server posts it.

1. Press ONLINE, OPEN INVITATION and choose the file, or drop it on the launcher.
2. Look at whose server it is and press JOIN.
3. Press PLAY. In the game choose WARZONE.

The server stays on your list (at most ten), with the number of players online. An invitation can end: its maker sets for how many players and how many days it is good.
A server that is open to everybody can also be found by its address: ONLINE, MORE, ADD BY ADDRESS. Compare the server code with the one its host sees.

## Hosting on this PC
Only in a K2XPC-MP that was packed with a server (see "Building it").

1. Press ONLINE, HOST ON THIS PC, HOST HERE. Nothing runs before you choose this.
2. WHO CAN JOIN: ONLY THIS PC (as it starts), PLAYERS I INVITE, or ANYBODY. For the last two it asks for the address the others use.
3. INVITE: choose for how many players and days, MAKE THE FILE, then COPY FILE and paste it into a private message.
   On a server open to everybody one file does for all.
4. Press PLAY. K2XPC starts the server, then the game, and stops the server when the last game closes.

PLAYERS removes or bans somebody, also while you play: open K2XPC again for it. A removed player can come back with a new invitation, a banned one cannot.

For others to reach you, Windows and your router have to let port 10443 (TCP and UDP) through to this PC. See HOSTING.txt in the package. K2XPC changes neither.
The connection is encrypted. This has not been tried between two real PCs yet.

**Second player on this PC:** press ONLINE, MORE, SECOND PLAYER, then BACK and PLAY. The second game opens in a window, with its own name, settings and saves.
A controller, keyboard or mouse plays in the window you clicked last.

## Meeting in a match
One player chooses CREATE GAME, the other JOIN GAME. Both set their status to ready.

**Private match:** CREATE GAME, OPTIONS, Password. The match is in the list with a padlock; the others need the password.

**Friends:** ONLINE, FRIENDS in the launcher. Add a name, or a player you met. In the game WARZONE, JOIN GAME, JOIN FRIEND shows the matches they are in.

**Bots:** CREATE GAME, OPTIONS, ADD AI BOTS. The game then makes the match unranked: others find it only with RANKED MATCH set to NO in JOIN GAME.

**Statistics:** points, rank, ribbons and the rankings are kept on each server, in its folder `server/data`. Another server starts you from zero.

## If it does not work

| What you see | What to do |
|---|---|
| The launcher says the server did not start | It says why; often another program uses its ports. PLAY OFFLINE starts the game without it |
| "no answer" beside a server | It is off, or its host's router or Windows does not let port 10443 through |
| "newer" or "older than this K2XPC" | You and the host need the same version |
| "The server did not accept your invitation" in the game | You were removed or banned, or your name changed. Ask the host |
| Error -10 or 20011 | The server is not running |
| Error 3505 during a match | The server stopped. Choose WARZONE again when it is back |

For a report, attach `userdata/k2xpc.log`, of the second player `userdata/player2/k2xpc.log`. Never attach `player.cfg` or `online.cfg`: they hold your key and your account.

## Building it
Build K2XPC ([BUILD.md](BUILD.md)), then run `tools/package/get_toolchain.sh` and `tools/package/make_package.sh`. The package is in `build/package/K2XPC`, without a server.

To add the server for this PC, which is optional (it is a separate program under the GPL, from a repository of its own):
1. `python tools/package/server/server_release.py build REPO COMMIT build/server` builds it from a commit of the server's repository, never from changed files.
2. `python tools/package/server/server_release.py release REPO build/server build/release` makes two archives: the programs with their notices, and exactly their source.
   Give out both, side by side.
3. Unpack the first one and give its folder to the package: `SERVER=folder tools/package/make_package.sh`.

The scripts stop on private keys, logs, databases, addresses other than 127.0.0.1, libraries without a licence text, and names or folders of your PC.
`tools/package/package_check.py FOLDER` runs the same check on any folder, `tests/package/test_release.py` tests the checks.
