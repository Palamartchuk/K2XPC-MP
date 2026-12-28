# K2XPC-MP

**Killzone 2 on a Windows PC, with its online mode Warzone.** You need your own copy of the game.

![A Warzone match on Pyrrhus Rise](assets/online-match.jpg)

**The PC port is the work of [dodoflump](https://github.com/dodoflump), author of [K2XPC](https://github.com/dodoflump/K2XPC).** K2XPC turns the game's PS3 code into a native Windows program on your own PC; it is not an emulator. This fork adds online play, with a server based on [MultiServer3](https://github.com/GitHubProUser67/MultiServer3) by GitHubProUser67 and others.

> **Before you start:** online play was tried with up to six copies of the game on one PC, and the pictures are from such tests. Over the internet it was tried with few players so far. The game was not tested on Linux.

| The launcher says who is online | JOIN GAME: the matches of all servers |
|---|---|
| ![The launcher with PLAY](assets/online-invitation.jpg) | ![List of matches](assets/online-join.jpg) |
| **The lobby says whether points count** | **Nobody there? START WITH BOTS** |
| ![Lobby of a ranked match with two players](assets/online-lobby.jpg) | ![JOIN GAME without a match](assets/online-empty.jpg) |

## How to play

1. **[Download K2XPC-MP](https://github.com/Palamartchuk/K2XPC-MP/releases)** and extract the whole .zip into a folder, for example `C:\Games`. Not into Program Files.
2. Start `K2XPC.exe`. It shows what it needs of [your game](#game-files). Put that into its DATA FOLDER, or press CHOOSE FOLDER and show where it is.
3. Press **BUILD GAME CODE**. It takes one to five minutes, only once.
4. Press **PLAY** and choose a name. The [public server](#the-public-server) is found by itself.
5. In the game choose **WARZONE**, then **ACCEPT**. **JOIN GAME** shows who is playing, **CREATE GAME** starts a match.

Next time it is only PLAY, then WARZONE.

**Nobody there?** The public server is new and often empty. JOIN GAME then offers START WITH BOTS: you play at once, and others see your match in their list and can join. Or press WAIT FOR PLAYERS in the launcher: it calls you with a sound when somebody comes. It also says when the last player was there.

**With a friend:** both choose WARZONE. One takes CREATE GAME, the other picks that match under JOIN GAME. Nobody needs an invitation for this. INVITE A FRIEND in the launcher copies a message that says it all.

You need Windows 10 or 11 (64-bit), a graphics card with Vulkan and a processor with AVX2 (2013 or newer). Windows warns about the program because it is not signed; the release page has the SHA-256 of each file.

Something does not work? See [the list of messages](docs/ONLINE-SETUP.md#if-it-does-not-work).

### Game files

K2XPC-MP contains no game files and decrypts nothing. It needs three things. The folders can have any name.

| What | How it looks |
|---|---|
| The disc: Europe (BCES00081), USA (BCUS98116) or Asia (BCAS20066) | a decrypted .iso, or a folder with `PS3_GAME` in it |
| Update 1.28, extracted | a folder with `USRDIR\added_data_ps3.psarc` in it |
| Update 1.29, extracted, with its EBOOT decrypted | a folder with `USRDIR\EBOOT.elf` in it |

If your updates are .pkg files, [RPCS3](https://rpcs3.net) can do both steps:

1. *File > Install Packages*: first 1.28, then 1.29. Both land in one folder, `dev_hdd0\game\BCES00081` for the European game.
2. *Utilities > Decrypt PS3 Binaries*: choose `USRDIR\EBOOT.BIN` in that folder. `EBOOT.elf` appears beside it.
3. Copy the folder into the DATA FOLDER.

[PyKG](https://github.com/AphelionWasTaken/PyKG) extracts .pkg files too. The [setup video](https://youtu.be/cZdSGMUft-o) of the original K2XPC shows the steps.

### The public server

It is in Miami, USA, and open to everybody. K2XPC-MP finds it in [this file](online/server.txt), which it reads from GitHub at every start. It is a test: it is not always on, and points can be reset. While it is off, WARZONE says NO SERVER ANSWERS NOW; the campaign, Skirmish and [your own server](#your-own-server) work without it. JOIN GAME shows its matches together with those of your own servers, so there is nothing to choose.

**What it keeps:** your player name, a key made by K2XPC-MP (no e-mail, no real name), your points, clan and matches with their times, and at which hours of the week somebody was online (no names). Other players see your name, points and clan. Its log has your internet address, to find faults and stop abuse, and goes after 14 days. Whoever runs the server can see all of this, and match passwords: use none that you have elsewhere. To have your data deleted: ONLINE, MORE, MY ACCOUNT, DELETE MY ACCOUNT in the launcher.

**Your account has no password.** It is a key on your PC, and gone with it. Save it once: ONLINE, MORE, MY ACCOUNT, SAVE MY ACCOUNT. On a new PC choose I HAVE AN ACCOUNT when K2XPC-MP asks for your name. Whoever has that file (`.k2account`) plays as you, so send it to nobody.

<img src="assets/online-account.jpg" width="600" alt="MY ACCOUNT in the launcher">

### Your own server

For a group of friends one of you can host, [on their PC while they play](docs/HOSTING.md#on-your-pc) or [on a Linux machine that is always on](docs/HOSTING.md#on-linux). The host sends a link; copy it, then open K2XPC-MP. Players outside the host's home need [port 10443](docs/HOSTING.md#so-that-others-reach-you) open.

## What to expect

- **Works:** creating, finding and finishing matches, passwords, friends, bots, points, ranks, clans and rankings (kept by each server), removing and banning players. The campaign and Skirmish work as in K2XPC 1.1.2.
- **Missing:** voice, messages, clan matches, text chat in a match.
- **Everybody needs the same version** of K2XPC-MP. It does not update itself: copy the new one over the old folder. Online play was tried with the European game only.
- **Delay:** everything goes through the server. Far from it, or from the player who made the match, shots land later.
- **Linux:** the download is for Windows, and nobody has tried it with Wine or Proton yet. The source has K2XPC's Linux and Steam Deck version too, but without online play. The [server](docs/HOSTING.md#on-linux) was tried on Ubuntu 22.04 and Fedora 45.
- **Security:** nobody outside the project has tested it. Whoever runs a server sees the players' internet addresses, names and match passwords. On the public server you meet strangers.
- Logs and `userdata\bug_reports` hold names and addresses. Look through them before you share them.

More: [playing online](docs/ONLINE-SETUP.md) · [what was tried](docs/ONLINE-SETUP.md#what-was-tried) · [how it works](docs/ONLINE.md) · [graphics, controls and tested PCs](https://github.com/dodoflump/K2XPC#readme)

Only want the campaign? Get [the original K2XPC](https://github.com/dodoflump/K2XPC/releases/latest). K2XPC-MP is based on its version 1.1.2.

## Helping and building

Pull requests and bug reports are welcome: [open an issue](https://github.com/Palamartchuk/K2XPC-MP/issues) and say what you saw. What helps most now is playing with others over the internet, and trying it on Linux. Using AI is fine, but you have to know what your change does: write in the pull request what it changes, why, and how you tested it. If you cannot explain it, it does not go in.

[docs/BUILD.md](docs/BUILD.md) builds the program, [docs/ONLINE-SETUP.md](docs/ONLINE-SETUP.md#building-it) the package with the server. The server's source is on the release page. `git diff 2d95fd5` shows everything this fork changes in K2XPC 1.1.2.

## Credits and license

- **K2XPC** by [dodoflump](https://github.com/dodoflump/K2XPC), who made the PC port. Most of what is here is that work. It has no license file; its author [wrote](https://github.com/dodoflump/K2XPC/issues/49) that the source is free and open to use.
- **The server** is a changed [MultiServer3](https://github.com/GitHubProUser67/MultiServer3) by GitHubProUser67 and others, under the GPL, version 3.
- The changes of this fork are under the [MIT license](LICENSE).
- Other programs in the download: `THIRD_PARTY.txt` and `server\NOTICES.txt` there.

*Killzone is a trademark of Sony Interactive Entertainment. K2XPC-MP is a fan project, not made or endorsed by Sony Interactive Entertainment, Guerrilla Games, or the author of K2XPC.*
