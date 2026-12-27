# K2XPC-MP

**Killzone 2 on a Windows PC, with its online mode Warzone.** You need your own copy of the game.

![A Warzone match on Pyrrhus Rise](assets/online-match.jpg)

This is a fork of [K2XPC](https://github.com/dodoflump/K2XPC) by dodoflump, which turns the game's PS3 code into a native Windows program on your own PC. It is not an emulator. The fork adds online play.

> **Version 0.1.0 is an experiment.** Online play was tried with two copies of the game on one PC, never between two PCs and never over the internet. There is no central server: a friend hosts, or you do.

| Open an invitation | Find the match | Play, with bots if you are few |
|---|---|---|
| ![Launcher with an invitation](assets/online-invitation.jpg) | ![List of matches](assets/online-join.jpg) | ![Lobby with two players and twelve bots](assets/online-lobby.jpg) |

## How to play

**[Download K2XPC-MP](https://github.com/Palamartchuk/K2XPC-MP/releases)** · [Em português](tools/package/LEIA-ME.txt)

1. Unzip `K2XPC-MP-0.1.0.zip` into a folder you can write to, not Program Files.
2. Put [your game and its two updates](#game-files) into the folder `UPDATE AND GAME DATA HERE`.
3. Start `K2XPC.exe` and press **BUILD GAME CODE**. This takes a few minutes, once.
4. Drop your friend's invitation (a `.k2invite` file) on the window. Nobody has a server? [Host one](#hosting).
5. Press **PLAY** and choose a name.
6. In the game choose **WARZONE**, then **ACCEPT**. One player takes CREATE GAME, the others JOIN GAME.

Next time it is only PLAY, then WARZONE.

You need Windows 10 or 11 (64-bit), a graphics card with Vulkan and a processor with AVX2 (2013 or newer). Windows warns about the program because it is not signed; the release page has the SHA-256 of each file.

Something does not work? See [the list of messages](docs/ONLINE-SETUP.md#if-it-does-not-work).

### Game files

K2XPC-MP contains no game files and decrypts nothing. The folders can have any name.

| What | Example |
|---|---|
| The disc, as a decrypted .iso or a folder: BCES00081 (Europe), BCUS98116 (USA) or BCAS20066 (Asia) | `Killzone 2\Killzone 2.iso` |
| Update 1.28, extracted | `Update 1.28\USRDIR\added_data_ps3.psarc` |
| Update 1.29, extracted, with its EBOOT decrypted | `Update 1.29\USRDIR\EBOOT.elf` |

[PyKG](https://github.com/AphelionWasTaken/PyKG) extracts the updates (.pkg). In [RPCS3](https://rpcs3.net), *Utilities > Decrypt PS3 Binaries* turns `EBOOT.BIN` of update 1.29 into `EBOOT.elf` beside it. The [setup video](https://youtu.be/cZdSGMUft-o) of the original K2XPC shows the steps.

## Hosting

The server is in the download.

1. In the launcher: **ONLINE**, **HOST ON THIS PC**, **HOST HERE**.
2. **WHO CAN JOIN**, **PLAYERS I INVITE**, then the address your friends use to reach your PC.
3. **INVITE**, **MAKE THE FILE**. Send the file to your friends privately.
4. Go back and press **PLAY**. The server runs until you close the game.

Friends outside your home get in only if Windows and your router let port 10443 (TCP and UDP) through. K2XPC-MP changes neither: `HOSTING.txt` in the download says how.

There is also a server for Linux on the release page, with an installer.

## What to expect

- **Works:** creating, finding and finishing matches, passwords, friends, bots, points and ranks (kept by each server), removing and banning players. The campaign and Skirmish work as in K2XPC 1.1.0.
- **Missing:** voice, clans, messages, text chat in a match.
- **Everybody needs the same version** of K2XPC-MP. Online play was tried with the European game only, and runs on Windows only.
- **Play only with people you trust.** Nobody outside the project has tested its security. Whoever hosts sees the players' internet addresses, names and match passwords; the players learn the host's address.
- Logs and `userdata\bug_reports` hold names and addresses. Look through them before you share them.

More: [playing online](docs/ONLINE-SETUP.md) · [what was tried](docs/ONLINE-SETUP.md#what-was-tried) · [how it works](docs/ONLINE.md) · [graphics, controls and tested PCs](https://github.com/dodoflump/K2XPC#readme)

Only want the campaign? Get [the original K2XPC](https://github.com/dodoflump/K2XPC/releases/latest), which is newer than the version this fork is based on.

## Building

[docs/BUILD.md](docs/BUILD.md) builds the program, [docs/ONLINE-SETUP.md](docs/ONLINE-SETUP.md#building-it) the package with the server. The server's source is on the release page. `git diff c54a23f` shows everything this fork changes in K2XPC 1.1.0.

## Credits and license

- **K2XPC** by [dodoflump](https://github.com/dodoflump/K2XPC), who made the PC port. Most of what is here is that work. It has no license file; its author [wrote](https://github.com/dodoflump/K2XPC/issues/49) that the source is free and open to use.
- **The server** is a changed [MultiServer3](https://github.com/GitHubProUser67/MultiServer3) by GitHubProUser67 and others, under the GPL, version 3.
- The changes of this fork are under the [MIT license](LICENSE).
- Other programs in the download: `THIRD_PARTY.txt` and `server\NOTICES.txt` there.

*Killzone is a trademark of Sony Interactive Entertainment. K2XPC-MP is a fan project, not made or endorsed by Sony Interactive Entertainment, Guerrilla Games, or the author of K2XPC.*
