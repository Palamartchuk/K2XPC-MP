# Playing online

You need your own copy of Killzone 2 with updates 1.28 and 1.29, set up as in the [README](../README.md#how-to-play).

**In short:** open K2XPC-MP, press PLAY, choose a name, and take WARZONE in the game. JOIN GAME shows who is playing, CREATE GAME starts a match. There is no server to choose.

Online play was tried with up to six copies of the game on one PC, with the server on that PC, on a second one at home, or on a rented one in Miami. Never yet with players in two homes. On a server open to everybody you meet strangers. There is no voice, no text chat in a match, and of the messages only invitations to clans.

## Playing with a friend
1. Both open K2XPC-MP, press PLAY and choose WARZONE.
2. One takes CREATE GAME, the other JOIN GAME, and picks that match in the list.

On the public server nobody needs an invitation. INVITE A FRIEND on the launcher's first page copies a message for your friend: where to get K2XPC-MP, and what to choose. If you play on another server that is open to everybody, its link is in the message too; if only invited players get in there, its host has to make a link.

## When nobody is there

- JOIN GAME offers START WITH BOTS. You play at once, and others can come in.
- WAIT FOR PLAYERS on the launcher's first page calls you with a sound when somebody comes. Leave the window open and do something else.
- The same page says when the last player was there and, once enough have come, at which hours most of them do.

## Joining a server
K2XPC-MP asks GitHub at the start which public servers there are ([online/server.txt](../online/server.txt)). Without a server on your list it shows you one that answers.
Online play is off until you have a server. For a friend's server you need a link, which its host sends you. Copy it and open K2XPC-MP, or press Ctrl+V in its window (ONLINE, OPEN INVITATION does the same).
An invitation can also be a file (`.k2invite`): drop it on the window.

1. The launcher shows whose server it is. Press PLAY.
2. Take the name it suggests, or type your own.
3. In the game choose WARZONE (ZONA DE GUERRA in Portuguese). The first time it shows the server's text: ACCEPT.

PLAY OFFLINE and NOT NOW leave the server alone. Without one, WARZONE says that it needs a server; choose it once more, and the game closes and the launcher opens where you can get one.

The launcher is in Portuguese on a Windows that is, and in English on any other.

The server stays on your list (at most ten), with the number of players online. An invitation can end: its maker sets for how many players and how many days it is good.

You need not choose a server to find a match. In the game, WARZONE, **JOIN GAME shows the matches of all servers**, yours and the public ones, those with more people first, and says beside the list on which server each is and how long the way there is (in milliseconds, there and back). The list renews itself every 15 seconds; one step back are the search settings. Choose one, and the game goes to that server and into the match; it takes about 15 seconds.
WARZONE begins at the server you joined last or chose in the launcher. If there is none, or it is off, it begins at the main server. The top of the WARZONE menu says where you are, and a match you make with CREATE GAME is there. OPTIONS, CHANGE SERVER takes you to another one.
Each of these servers sees your internet address when K2XPC-MP asks it for its matches, even if you never play there. It learns nothing about your other servers.

**Nobody is playing?** JOIN GAME then shows START WITH BOTS and START A MATCH. The first takes you straight into a match against bots. It has your name, so friends find it. A match you start is in everybody's list at once, and others can come in while you play against the bots.

**ONLINE** in the launcher shows each server with its players, matches and delay. Choose a public one and press HIDE to leave it out of the game; SHOW takes it back. Nobody needs this to play.

A server that is open to everybody can also be found by its address: ONLINE, MORE, ADD BY ADDRESS. MORE, ADVANCED is for servers that are not K2XPC-MP's own. Compare the server code with the one its host sees.

## Your account

There is no password: servers know you by a key that K2XPC-MP made on this PC. **With a new PC or a new Windows it is gone**, and with it your name, points, rank and clan. So save it once: ONLINE, MORE, MY ACCOUNT, **SAVE MY ACCOUNT**. That writes a file into Documents; keep a second copy away from the PC, for example on a USB drive.
**Whoever has this file plays as you.** Never send it to anybody, no matter who asks for it.

- **A new PC, or Windows installed again:** start K2XPC-MP, and when it asks for your name choose **I HAVE AN ACCOUNT**. It finds the file in Documents, Downloads, on the desktop or on a USB drive; you can also drop it on the window.
- **A new version of K2XPC-MP in another folder:** it knows you already and asks whether you go on.
- **Your K2XPC-MP folder on another PC:** the account does not come along. That is why you can give the folder to a friend, but not the file.
- **CHANGE NAME** works once in 30 days. Points and clan stay with you, and nobody else gets your old name for that time.
- **DELETE MY ACCOUNT** deletes your name, points, matches and clan at the servers on your list, for good.
- **No file, and the key is gone?** Enter with another name and ask the server's host. They can give you your old name back, with everything it had, after a week in which nobody came with the old key.

## Hosting on this PC
Only in a K2XPC-MP that was packed with a server (see "Building it").

1. Press ONLINE, HOST ON THIS PC, HOST HERE. Nothing runs before you choose this.
2. WHO CAN JOIN: ONLY THIS PC (as it starts), PLAYERS I INVITE, or ANYBODY. For the last two it asks for the address the others use.
3. INVITE: choose for how many players and days, then MAKE THE LINK. It is copied: paste it into a private message. COPY FILE has the same as a file.
   On a server open to everybody one link does for all.
4. Press PLAY. K2XPC starts the server, then the game, and stops the server when the last game closes.

PLAYERS removes or bans somebody, also while you play: open K2XPC again for it. A removed player can come back with a new invitation, a banned one cannot.

For others to reach you, Windows and your router have to let port 10443 (TCP and UDP) through to this PC. [HOSTING.md](HOSTING.md) says how, and has the server for Linux. K2XPC changes neither.
The connection is encrypted. Whoever runs the server still sees everything: the players' internet addresses, their names, what they do, and the passwords of matches.

**Second player on this PC:** press ONLINE, MORE, SECOND PLAYER, then BACK and PLAY. The second game opens in a window, with its own name, settings and saves.
A controller, keyboard or mouse plays in the window you clicked last.

## Meeting in a match
One player chooses CREATE GAME, the other JOIN GAME. Both set their status to ready.

**Private match:** CREATE GAME, OPTIONS, Password. The match is in the list with a padlock; the others need the password.

**Friends:** ONLINE, FRIENDS in the launcher. Add a name, or a player you met. In the game WARZONE, JOIN GAME, JOIN FRIEND shows the matches they are in.

**Bots:** CREATE GAME, the second line (Warzone + BOTS), has eleven. For another number: OPTIONS, ADD AI BOTS. The game then makes the match unranked. JOIN GAME finds it with RANKED MATCH on ALL, as it is at first, or NO. QUICK JOIN takes a ranked match first, then an unranked one.

**Does it count?** The line under the title says so in the lobby, before you spawn and after the match: RANKED MATCH, or UNRANKED MATCH, with (BOTS) if that is why. Points need a ranked match and somebody else in it. Leaving early
is fine, what you earned counts. RANKED MATCH in the options of CREATE GAME is on; adding bots turns it off, and it stays off when you take the bots out again, until you turn it on.

**Statistics:** points, rank, ribbons and the rankings are kept on each server, in its folder `server/data`. Another server starts you from zero, and has its own friends in matches and its own clans. Nothing is lost by a visit: back on the first server you have your points again. The game says which points count where: OFFICIAL RANKS are those of the public server of this project, OWN RANKS those of any other. Classes and weapons once opened stay open; the medals shown are those of the server you are at.

## If it does not work

**Before the game starts**

| What you see | What to do |
|---|---|
| "K2XPC.exe is alone here" | It was started from inside the .zip. Extract the whole .zip into a folder and start it there |
| "Windows does not let K2XPC write in its own folder" | Move the whole folder to another place, for example `C:\Games`. Program Files does not work |
| GAME or an update "not found" | Put it into the DATA FOLDER, in a folder of any name, or press CHOOSE FOLDER. It may be on another drive |
| "is still packed" | It is a .pkg or an archive. [How to extract it](../README.md#game-files) |
| "The update's EBOOT.BIN is still encrypted" | In RPCS3 press *Utilities > Decrypt PS3 Binaries* and choose that file. `EBOOT.elf` appears beside it |
| "This EBOOT is not that of update 1.29" | It is the disc's or another update's. Decrypt the EBOOT of update 1.29 |
| "Building the game code failed" | The line below says why. Too little memory: fewer THREADS. TRY AGAIN starts over |

**Online**

| What you see | What to do |
|---|---|
| The launcher says the server did not start | It says why; often another program uses its ports. PLAY OFFLINE starts the game without it |
| "no answer" beside a server | It is off (the others go on without it), or its host's router or Windows does not let port 10443 through |
| "newer" or "older than this K2XPC" | You and the host need the same version |
| "Not let in" in the game | The host removed or banned you, or your invitation has ended. Ask the host |
| "The server ended the connection" (-16) | It was switched off, or the host removed you. Choose WARZONE again: it tells which |
| The server does not answer when you press PLAY | It is off, or your internet connection failed. PLAY tries again, PLAY OFFLINE starts the game without WARZONE |
| Your rank is lower than before | You are on another server; the WARZONE menu names it. Your points are on the one you had them on: WARZONE, OPTIONS, CHANGE SERVER |
| "Name taken" when you join | Somebody on that server has the name, or one that looks like it. Choose another |
| "Your name on this server is ..." | The same, on a server the game went to by itself: there your name got an end |
| "Your account is playing already" | The game is open with your account on another PC, or a copy of it still runs here. Close it, or wait a minute |
| "The account in this folder cannot be opened" | The folder is from another PC, or Windows was installed again. Take your saved account, or start as a new player |
| "Connection lost: the host has left or removed you, the server is off, or your internet connection failed" (-10, 4002, 5021, 3505, 4512, 20011) | One of these; the game cannot tell which. If the host removed you, WARZONE says so at the next try. Choose WARZONE again when the server or your connection is back |
| "The connection between you and the server was interrupted. The server answers again" | The line was cut for more than ten seconds and is back. Choose WARZONE again |

Logs and `userdata/bug_reports` hold names and internet addresses: look through them before you share them. For a report, attach `userdata/k2xpc.log`, of the second player `userdata/player2/k2xpc.log`. Never attach a `.k2account` file, `player.cfg` or `online.cfg`: they hold your key and your account.

## What was tried
Up to 27 December 2026: two copies of the game on one PC, with the server on the same PC and on a second one at home. Full matches, kills both ways, the change of maps, statistics, passwords, joining a friend, bots, leaving and coming back.
Six copies in one match, without bots: all six in the lobby and the scores, one rejoined the running match, and the copy at 2560x1440 kept 60 pictures a second. The six did not fight each other.
0.1.0 and 0.1.1 in one match, and 0.1.1 and 0.1.2: joining, playing, and the change of rounds.
The players used mouse and keyboard or a simulated controller. With an artificial ping of 200 ms and 8 % packet loss the other player still moved smoothly. One server carried 32 simulated players.
Over the internet, 27 December 2026: the server on a rented machine in Miami, two copies and six bots in one match, then one player with mouse and keyboard. No data was lost; one way from player to player took 127 ms, and shots landed noticeably late.
The Linux installer ran on Ubuntu 22.04 (in WSL) and in a Fedora 45 virtual machine. SECOND PLAYER was last tried on 24 December, on an earlier build.

A break of about 15 seconds in the connection is survived. After a longer one the game goes back to its menus, and you can join again.

Never tried: two PCs against each other, players in two homes, the USA and Asian versions online.

## Building it
You need what [BUILD.md](BUILD.md) lists: Visual Studio's tools, Python, the Vulkan SDK, `gpg`, your paths in `env.sh`, and the decrypted EBOOT of your own copy of the game.
The server needs the .NET SDK 10 as well.

Build K2XPC, then run `tools/package/get_toolchain.sh` and `tools/package/make_package.sh`. The package is in `build/package/K2XPC`, without a server.

To add the server for this PC, which is optional (it is a separate program under the GPL, from a repository of its own):
1. `python tools/package/server/server_release.py build REPO COMMIT build/server` builds it from a commit of the server's repository, never from changed files.
2. `python tools/package/server/server_release.py release REPO build/server build/release` makes two archives: the programs with their notices, and exactly their source.
   Give out both, side by side.
3. Unpack the first one and give its folder to the package: `SERVER=folder tools/package/make_package.sh`.

`INVITATION=file.k2invite tools/package/make_package.sh` gives the package an open server that every new player is offered at the first start, without asking GitHub for one. There is none by default.

The scripts stop on private keys, logs, databases, addresses other than 127.0.0.1, libraries without a licence text, and names or folders of your PC.
`tools/package/package_check.py FOLDER` runs the same check on any folder, `tests/package/test_release.py` tests the checks.
