# Playing online

You need your own copy of Killzone 2 with updates 1.28 and 1.29, set up as in the [README](../README.md#setup).

Online play is off until you choose a server: in the launcher press ONLINE. The button ONLINE PLAY switches it off and on again.

## Joining a server
**With an invitation** (a `.k2invite` file from the person who runs the server): drop it on K2XPC.exe, or press ONLINE, OPEN INVITATION. Check the server and press PLAY.
Keep the file to yourself: whoever has it can play under your name.

**Without one:** press ONLINE, ENTER AN ADDRESS, USE AN ADDRESS, then fill in:

- ADDRESS: the server's address or name.
- YOUR NAME: 3 to 16 letters, digits, `-` or `_`; a different one for each player.
- CERTIFICATE: the server's root certificate. With MultiServer3 it is `MultiServer_rootca.pem` in `static/SSL` of SVO.
- SIGN-IN: only for a server that asks for an RPCN account.

Press PLAY and choose WARZONE in the game. Two PCs have not been tried yet.

## Hosting on this PC
Only in a K2XPC that was packed with a server (see "Building it"). The server answers this PC only, until you change WHO CAN JOIN.

1. Press ONLINE, HOST ON THIS PC, HOST HERE. Nothing runs before you choose this.
2. Press PLAY. K2XPC starts the server, then the game, and stops the server when the last game closes.
3. In the game choose WARZONE. The first time, accept the license page of the server and choose a region.

**Second player:** press ONLINE, SECOND PLAYER, then BACK and PLAY. The second game opens in a window, with its own name, settings and saves.
A controller, keyboard or mouse plays in the window you clicked last.

**Other people** (not tried yet with two PCs):

1. On the same page press INVITE A PLAYER. The first time it asks for the address the others use: this PC's address at home, or your public address for the
   internet. WHO CAN JOIN changes it, or lets only this PC in again.
2. Windows may ask whether Horizon and SVO may use the network. For the internet, your router has to pass these ports on to this PC: TCP 10060, 10061, 10071, 10073,
   10075 and 10078, UDP 50000 to 50063. K2XPC changes neither Windows' firewall nor the router.
3. Enter the friend's name and save the file. Send it privately; every player needs one of their own.
   The first time, K2XPC starts the server for a moment to make its certificate.

PLAYERS lists who can join. REMOVE ends an invitation, also while you play: open K2XPC again for it.

## Meeting in a match
One player chooses CREATE GAME, the other JOIN GAME. Both set their status to ready.

## If it does not work

| What you see | What to do |
|---|---|
| The launcher says the server did not start | It says why; often another program uses its ports. PLAY OFFLINE starts the game without it |
| Stays at "LOGGING IN..." with another server | See [its settings](ONLINE.md#the-server) |
| Error -10 or 20011 | The server is not running, or ADDRESS is wrong |
| Error 3505 during a match | The server stopped. Start it and choose WARZONE again |
| Error -2147309046 | The sign-in failed. Press SIGN-IN in the launcher: it tells the reason |
| "Statistics can not be logged" | Normal. The server has no statistics for this game yet: choose CONTINUE |

For a report, attach `userdata/k2xpc.log`, of the second player `userdata/player2/k2xpc.log`. Never attach `online.cfg`: it can hold your account.

## Building it
Build K2XPC ([BUILD.md](BUILD.md)), then run `tools/package/get_toolchain.sh` and `tools/package/make_package.sh`. The package is in `build/package/K2XPC`, without a server.

To add the server for this PC, which is optional (it is a separate program under the GPL, from a repository of its own):
1. `python tools/package/server/server_release.py build REPO COMMIT build/server` builds it from a commit of the server's repository, never from changed files.
2. `python tools/package/server/server_release.py release REPO build/server build/release` makes two archives: the programs with their notices, and exactly their source.
   Give out both, side by side.
3. Unpack the first one and give its folder to the package: `SERVER=folder tools/package/make_package.sh`.

The scripts stop on private keys, logs, databases, addresses other than 127.0.0.1, libraries without a licence text, and names or folders of your PC.
`tools/package/package_check.py FOLDER` runs the same check on any folder, `tests/package/test_release.py` tests the checks.
