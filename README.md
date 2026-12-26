# K2XPC-MP

Killzone 2 on a Windows PC, with its online mode Warzone. You need your own copy of the game.

K2XPC-MP is a fork of [K2XPC](https://github.com/dodoflump/K2XPC) by dodoflump. K2XPC translates the game's PS3 code into a native Windows program, on your PC and from your files; it is not an emulator. The fork adds online play.

**Version 0.1.0 is an experiment.** Online play was tried with two copies of the game on one PC, never between two PCs and never over the internet. There is no central server: somebody you know has to run one, or you do.

**What works**

- Warzone from the game's own menus: create a match, find one in the list, play it to the end, go on to the next map
- Matches with a password, a friends list, joining the match a friend is in
- The game's own bots in online matches, for when there are few of you
- Points, ranks, ribbons and rankings, kept by each server for itself
- Hosting from the launcher, with an invitation file for your friends; removing and banning players
- The campaign and Skirmish of K2XPC 1.1.0

Not there: voice, clans, messages, and text chat in a match.

**To play**

1. **[Download](https://github.com/Palamartchuk/K2XPC-MP/releases)** `K2XPC-MP-0.1.0.zip` and unzip it into a folder you can write to, not Program Files.
2. Put your copy of the game and its updates 1.28 and 1.29 into the folder `UPDATE AND GAME DATA HERE`. Which files: [Setup on Windows](#setup-on-windows).
3. Start `K2XPC.exe` and press BUILD GAME CODE. This happens once.
4. Drop the invitation of a server (a `.k2invite` file from a friend) on the window, or put it into the folder `invitations` before you start. No server yet? [Host one](#hosting).
5. Press PLAY and choose your name. It asks for the name only once.
6. In the game choose WARZONE. The first time it shows the server's text: ACCEPT. Then one player takes CREATE GAME, the others JOIN GAME.

From the second time on it is PLAY, then WARZONE.

Every page and message explained: [docs/ONLINE-SETUP.md](docs/ONLINE-SETUP.md). Em português: [LEIA-ME.txt](tools/package/LEIA-ME.txt).

If you only want the campaign or Skirmish, get [the original K2XPC](https://github.com/dodoflump/K2XPC/releases/latest). It has newer versions than the one this fork is based on.

## Setup on Windows

K2XPC-MP contains nothing of the game and decrypts nothing. You need:

| File | Which |
|---|---|
| The disc, copied to your PC (the folder with PS3_GAME) or as a decrypted .iso | BCES00081 (Europe), BCUS98116 (USA) or BCAS20066 (Asia) |
| Update 1.29, extracted | with its EBOOT decrypted and saved as `USRDIR\EBOOT.elf` |
| Update 1.28, extracted | for `added_data_ps3.psarc` and `patch_data_ps3` |
| Map packs, optional | `dlc_1_data_ps3.psarc` to `dlc_3_data_ps3.psarc`, decrypted |

The folders can have any name. [PyKG](https://github.com/AphelionWasTaken/PyKG) extracts the updates. [RPCS3](https://rpcs3.net) can decrypt the EBOOT: install the updates there, then *Utilities > Decrypt PS3 Binaries*. The [setup video](https://youtu.be/cZdSGMUft-o) of the original K2XPC shows the steps.

Your PC needs Windows 10 or 11 (64-bit), a graphics card with Vulkan, a processor with AVX2 (2013 or newer), and about 300 MB of space besides the game. Building the game code takes about a minute with 16 processor threads and two with 4, longer on older processors.

The program is not signed, so Windows warns about it. The release page has the SHA-256 of each file to compare.

ENTER or a click skips the opening film. Without a server only WARZONE is missing. It then says that it needs one; choose it again, and the game closes and the launcher shows where to get one.

Two people can share one PC: ONLINE, MORE, SECOND PLAYER opens a second game in a window. This was last tried on 24 December 2026, on an earlier build.

## Hosting

**On your Windows PC.** The download includes the server. In the launcher press ONLINE, HOST ON THIS PC, HOST HERE. Under WHO CAN JOIN choose PLAYERS I INVITE. INVITE makes the file for your friends. The server starts with your game and stops when the last game closes.

Friends outside your home can reach you only if the Windows firewall lets port 10443 (TCP and UDP) in and your router forwards it. K2XPC-MP changes neither. `HOSTING.txt` in the download explains both, and how to undo them.

**On a Linux machine.** `K2XPC-MP-server-linux-x64-….tar.gz` on the release page has an installer for systems with systemd. It asks a few questions, starts the server and gives you an invitation. The README inside is in English and Portuguese.

Whoever runs a server sees what its players send: internet addresses, names, what they do, and the passwords of matches. The players learn the server's address.

## Limits

- **Never tried:** two PCs against each other, a connection over the internet, more than two people.
- **No outside security test.** Join and invite only people you trust, and close your server when you no longer need it.
- **Online play is only on Windows.** For Linux and the Steam Deck use the original K2XPC.
- **Online play was tried with the European version**, not with the USA or Asian one.
- **Everybody needs the same version** of K2XPC-MP, the host too.
- A break of about 15 seconds in the connection is survived. After a longer one the game goes back to its menus, and you can join again.
- A match with the game's own bots does not count for points.
- Logs and the folder `userdata\bug_reports` hold names and internet addresses. Look through them before you share them.
- K2XPC-MP does not update itself. Copy a newer version over the old folder.

**What was tried**, up to 26 December 2026: two copies of the game on one PC, with the server on the same PC and on a second one at home. Full matches, kills both ways, the change of maps, statistics, passwords, joining a friend, leaving and coming back. The players used mouse and keyboard or a simulated controller. With an artificial ping of 200 ms and 8 % packet loss the other player still moved smoothly. One server carried 32 simulated players. The Linux installer ran on Ubuntu 22.04 (in WSL) and in a Fedora 45 virtual machine.

How online play works: [docs/ONLINE.md](docs/ONLINE.md). Graphics options, controls, tested PCs and the limits of the port itself: [README of K2XPC](https://github.com/dodoflump/K2XPC#readme).

## Building

[docs/BUILD.md](docs/BUILD.md) builds the program. It takes Visual Studio's tools with clang-cl, CMake, Python 3, the Vulkan SDK, and the decrypted EBOOT of your copy. `tools/package/make_package.sh` makes the folder players get, and [docs/ONLINE-SETUP.md](docs/ONLINE-SETUP.md#building-it) says how to add the server to it.

The server is a separate program. Its source is on the release page, `K2XPC-MP-server-…-source.zip`, with the scripts that build it. It needs the .NET SDK 10.

The fork starts at commit `c54a23f` of K2XPC (1.1.0). `git diff c54a23f` shows everything it changes.

## Credits

- **K2XPC** by [dodoflump](https://github.com/dodoflump/K2XPC), who made the PC port. Most of what is here is that work.
- **The server** is a changed [MultiServer3](https://github.com/GitHubProUser67/MultiServer3), by GitHubProUser67 and others.

## License

- The changes of this fork: MIT, see [LICENSE](LICENSE).
- K2XPC itself has no license file. Its author [wrote](https://github.com/dodoflump/K2XPC/issues/49) that the source is free and open to use. Our license does not cover it.
- The server: GNU General Public License, version 3.
- Other programs in the download: `THIRD_PARTY.txt` and `server\NOTICES.txt` there.

*Killzone is a trademark of Sony Interactive Entertainment. K2XPC-MP is a fan project, not made or endorsed by Sony Interactive Entertainment, Guerrilla Games, or the author of K2XPC.*
