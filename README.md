# K2XPC-MP

**Killzone 2 on a Windows PC, with its online mode Warzone.** You need your own copy of the game.

![A Warzone match on Pyrrhus Rise](assets/online-match.jpg)

**The PC port is the work of [dodoflump](https://github.com/dodoflump), author of [K2XPC](https://github.com/dodoflump/K2XPC).** K2XPC turns the game's PS3 code into a native Windows program on your own PC; it is not an emulator. This fork adds online play, with a server based on [MultiServer3](https://github.com/GitHubProUser67/MultiServer3) by GitHubProUser67 and others.

> **Before you start:** online play was tried with up to six copies of the game on one PC, which is what the pictures show. Over the internet it was tried with one player so far, on the public server and against bots. The game was not tested on Linux.

| The server comes up: PLAY | WARZONE: find a match | Wait for the others, or add bots |
|---|---|---|
| ![Launcher with an invitation](assets/online-invitation.jpg) | ![List of matches](assets/online-join.jpg) | ![Lobby with five players](assets/online-lobby.jpg) |

## How to play

**[Download K2XPC-MP](https://github.com/Palamartchuk/K2XPC-MP/releases)**

1. Unzip `K2XPC-MP-0.1.2.zip` into a folder you can write to, not Program Files.
2. Put [your game and its two updates](#game-files) into the folder `UPDATE AND GAME DATA HERE`.
3. Start `K2XPC.exe` and press **BUILD GAME CODE**. This takes a few minutes, once.
4. Press **PLAY** and choose a name. K2XPC-MP finds [the public server](#which-server) by itself.
5. In the game choose **WARZONE**, then **ACCEPT**. One player takes CREATE GAME, the others JOIN GAME.

Next time it is only PLAY, then WARZONE.

You need Windows 10 or 11 (64-bit), a graphics card with Vulkan and a processor with AVX2 (2013 or newer). Windows warns about the program because it is not signed; the release page has the SHA-256 of each file.

Something does not work? See [the list of messages](docs/ONLINE-SETUP.md#if-it-does-not-work).

### Which server?

You never have to pick one: in the game, JOIN GAME shows the matches of all servers, yours and the public ones, and takes you to the one you choose.

The public server is in Miami, USA, and open to everybody. K2XPC-MP finds it in [this file](online/server.txt), which it reads from GitHub at every start. It is a test: it can be down, and points can be reset.

**What it keeps:** your player name, a key made by K2XPC-MP (no e-mail, no real name), your points, clan and matches with their times. Other players see your name, points and clan. Its log has your internet address, to find faults and stop abuse, and goes after 14 days. Whoever runs the server can see all of this, and match passwords. To have your data deleted, [open an issue](https://github.com/Palamartchuk/K2XPC-MP/issues) with your player name. Issues are public, so write nothing private there.

Rather play among friends? One of you [hosts](#hosting) and sends a link. Copy it before you open K2XPC-MP, or press Ctrl+V in its window. Once is enough: K2XPC-MP keeps the server.

### Game files

K2XPC-MP contains no game files and decrypts nothing. The folders can have any name.

| What | Example |
|---|---|
| The disc, as a decrypted .iso or a folder: BCES00081 (Europe), BCUS98116 (USA) or BCAS20066 (Asia) | `Killzone 2\Killzone 2.iso` |
| Update 1.28, extracted | `Update 1.28\USRDIR\added_data_ps3.psarc` |
| Update 1.29, extracted, with its EBOOT decrypted | `Update 1.29\USRDIR\EBOOT.elf` |

[PyKG](https://github.com/AphelionWasTaken/PyKG) extracts the updates (.pkg). In [RPCS3](https://rpcs3.net), *Utilities > Decrypt PS3 Binaries* turns `EBOOT.BIN` of update 1.29 into `EBOOT.elf` beside it. The [setup video](https://youtu.be/cZdSGMUft-o) of the original K2XPC shows the steps.

## Hosting

| Where | What you get | How |
|---|---|---|
| On your PC, while you play | It is in the [download](https://github.com/Palamartchuk/K2XPC-MP/releases) | [Four steps in the launcher](docs/HOSTING.md#on-your-pc) |
| On a Linux machine, always on | `K2XPC-MP-server-linux-x64` from the [release page](https://github.com/Palamartchuk/K2XPC-MP/releases) | [The installer](docs/HOSTING.md#on-linux) |

Either way you get a link to send to your friends. Players outside your home need [port 10443](docs/HOSTING.md#so-that-others-reach-you) open. The server can also be [for everybody](docs/HOSTING.md#a-server-for-everybody).

## What to expect

- **Works:** creating, finding and finishing matches, passwords, friends, bots, points, ranks, clans and rankings (kept by each server), removing and banning players. The campaign and Skirmish work as in K2XPC 1.1.2.
- **Missing:** voice, messages, clan matches, text chat in a match.
- **Everybody needs the same version** of K2XPC-MP. Online play was tried with the European game only.
- **Not tested on Linux:** the download is for Windows, and nobody has tried it with Wine or Proton yet. The source has K2XPC's Linux and Steam Deck version too, but without online play. Only the [server](docs/HOSTING.md#on-linux) was tried on Linux, on Ubuntu 22.04 and Fedora 45.
- **Delay:** everything goes through the server. Far from it, or from the player who made the match, shots land later.
- **Security:** nobody outside the project has tested it. Whoever runs a server sees the players' internet addresses, names and match passwords, so use no password you have elsewhere. On the public server you meet strangers.
- Logs and `userdata\bug_reports` hold names and addresses. Look through them before you share them.

More: [playing online](docs/ONLINE-SETUP.md) · [what was tried](docs/ONLINE-SETUP.md#what-was-tried) · [how it works](docs/ONLINE.md) · [graphics, controls and tested PCs](https://github.com/dodoflump/K2XPC#readme)

Only want the campaign? Get [the original K2XPC](https://github.com/dodoflump/K2XPC/releases/latest). K2XPC-MP is based on its version 1.1.2.

## Contributing

Pull requests are welcome, from anybody. Bug reports too: [open an issue](https://github.com/Palamartchuk/K2XPC-MP/issues) and say what you saw. What helps most now is playing with others over the internet, and trying it on Linux.

Using AI is fine, but you have to know what your change does: write in the pull request what it changes, why, and how you tested it. If you cannot explain it, it does not go in.

## Building

[docs/BUILD.md](docs/BUILD.md) builds the program, [docs/ONLINE-SETUP.md](docs/ONLINE-SETUP.md#building-it) the package with the server. The server's source is on the release page. `git diff 2d95fd5` shows everything this fork changes in K2XPC 1.1.2.

## Credits and license

- **K2XPC** by [dodoflump](https://github.com/dodoflump/K2XPC), who made the PC port. Most of what is here is that work. It has no license file; its author [wrote](https://github.com/dodoflump/K2XPC/issues/49) that the source is free and open to use.
- **The server** is a changed [MultiServer3](https://github.com/GitHubProUser67/MultiServer3) by GitHubProUser67 and others, under the GPL, version 3.
- The changes of this fork are under the [MIT license](LICENSE).
- Other programs in the download: `THIRD_PARTY.txt` and `server\NOTICES.txt` there.

*Killzone is a trademark of Sony Interactive Entertainment. K2XPC-MP is a fan project, not made or endorsed by Sony Interactive Entertainment, Guerrilla Games, or the author of K2XPC.*
