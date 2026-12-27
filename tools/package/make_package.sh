#!/bin/sh
# make_package.sh [BUILD] [OUT]: lays out K2XPC as a player gets it, from a package build (default build/pkg, configured with
# -DK2XPC_PACKAGE=ON, made here when missing) into OUT (default build/package/K2XPC).
# No game data and no generated code goes in: the game module is built from the player's EBOOT on first launch.
# SERVER=folder: also takes the game server for online play on this PC (docs/ONLINE.md), as server/ (Horizon/ and SVO/). It is not part of this repository: the
# folder is the unpacked archive of tools/package/server/server_release.py. Anything else is refused: a server that has run has keys, logs and players in it.
# INVITATION=file.k2invite: an open server that every new player is offered at the first start, so that PLAY, a name and WARZONE are enough (invitation.py). None by default.
# At the end package_check.py looks through all of it for keys, logs, game files and names or folders of this PC, and the script fails when it finds any.
# The toolchain comes from build/toolchain (tools/package/get_toolchain.sh): clang-cl and lld-link of the LLVM project's 19.1.5 release
# (the version of Visual Studio's, so that the game code compiles as in development) and Python's 3.12.10 embeddable package.
cd "$(dirname "$0")/../.."; B=${1:-build/pkg}; O=${2:-build/package/K2XPC}
. ./env.sh; [ -f "$B/build.ninja" ] || cmake -S . -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang-cl -DK2XPC_PACKAGE=ON -DKZ_PGO_RT=use > /dev/null || exit 1
ninja -C "$B" kz2 k2xpc_skip | grep -E "error|FAILED" && exit 1
TC=build/toolchain; [ -x "$TC/llvm/bin/clang-cl.exe" ] && [ -x "$TC/python/python.exe" ] || { echo "build/toolchain is missing: run tools/package/get_toolchain.sh"; exit 1; }
rm -rf "$O"; mkdir -p "$O/sdk/include/kz" "$O/sdk/game" "$O/sdk/lib" "$O/sdk/shaders" "$O/tools/spurecomp" "$O/tools/shaders" "$O/tools/psarc" "$O/tools/versions" "$O/toolchain/llvm/bin" "$O/toolchain/llvm/lib/clang" "$O/game"
cp "$B/K2XPC.exe" "$B/K2XPC Skip Launcher.exe" "$O/"
D="$O/UPDATE AND GAME DATA HERE"; mkdir -p "$D"   # where the player puts the game; the launcher writes the same note when it is missing (kDataFolderNote in launcher_data.inc)
sed 's/$/\r/' > "$D/READ ME - WHAT GOES HERE.txt" <<'EOT'
Put your own copy of Killzone 2 in this folder, in folders of any name:

  1. The game: the disc copied to your PC, the folder that holds PS3_GAME (BCES00081 from Europe, BCUS98116 from the USA or BCAS20066 from Asia).
     A decrypted .iso of the disc works too. Leave it as it is, K2XPC reads the game from it.
  2. Update 1.29, extracted (a folder with PARAM.SFO and USRDIR), with its EBOOT decrypted and saved as USRDIR\EBOOT.elf.
     K2XPC does not decrypt anything.
  3. Update 1.28, extracted (a folder with PARAM.SFO and USRDIR holding added_data_ps3.psarc and patch_data_ps3).
     1.28 and 1.29 may be in one folder, as a PS3 or RPCS3 leaves them.

If your updates are .pkg files, RPCS3 does both steps: File > Install Packages (1.28, then 1.29), then Utilities > Decrypt PS3 Binaries
with USRDIR\EBOOT.BIN of its folder dev_hdd0\game\BCES00081. Copy that folder here.

For example:
  UPDATE AND GAME DATA HERE\Killzone 2\PS3_GAME
  UPDATE AND GAME DATA HERE\Update 1.29\USRDIR\EBOOT.elf
  UPDATE AND GAME DATA HERE\Update 1.28\USRDIR\added_data_ps3.psarc

Optional: the map packs (DLC), dlc_1_data_ps3.psarc, dlc_2_data_ps3.psarc and dlc_3_data_ps3.psarc, decrypted, in any folder in here.
They are the same for every region. Everything else works without them. Their maps appear in Skirmish's map list.

Then press SCAN AGAIN in K2XPC (or start it again). K2XPC only reads these files: it never changes them.
EOT
cp "$B/K2XPC.lib" "$O/sdk/lib/"
cp runtime/include/kz/*.h "$O/sdk/include/kz/"
cp runtime/game/game_module.cpp runtime/game/fltused.cpp runtime/game/k2xpc_game.def "$O/sdk/game/"
cp build/tools/ppurecomp.exe tools/ppurecomp/hooks.txt "$O/tools/"
cp tools/spurecomp/spurecomp.py tools/spurecomp/regflow.py tools/spurecomp/floatrun.py tools/spurecomp/spu_isa.py tools/spurecomp/programs.py tools/spurecomp/analyze.py "$O/tools/spurecomp/"
cp runtime/game/shaders/pipelines.k2x "$O/sdk/shaders/"     # render states and program hashes: tools/shaders/pipeline_list.py
cp tools/shaders/prepare.py tools/shaders/extract.py tools/shaders/sho.py "$O/tools/shaders/"; cp tools/psarc/psarc.py "$O/tools/psarc/"; cp tools/versions/pspatch.py "$O/tools/versions/"
if [ -n "$SERVER" ]; then "$TC/python/python" -B tools/package/server/server_release.py lay "$SERVER" "$O/server" || exit 1
  sed 's/$/\r/' > "$O/HOSTING.txt" <<'EOT'
Hosting for other people with K2XPC-MP

Read this first. It was tried with up to six copies of the game on one PC, over the internet with one player and bots, never
with players in two homes. You open a program on your PC to others: invite only people you trust, and close it again when you no longer need it.

In the launcher: ONLINE, HOST ON THIS PC, WHO CAN JOIN. As long as it says "only this PC", nothing is open to the network.

1. The address
   It asks for the address the others use to reach this PC.
   - In your home: the one it suggests, usually 192.168.x.x.
   - Over the internet: your public address. Your router's page shows it as WAN or internet address. If it is another one than a
     "what is my IP" page shows, your provider shares one address among many customers, and nobody can reach you from outside.
     A rented server helps then.
   Providers change addresses. A name from a dynamic DNS service avoids new invitations.
   Then INVITE, MAKE THE LINK: it is copied, paste it into a message to your friends.

2. Windows
   Windows may ask whether SVO.exe may use the network. Nobody else gets in without a yes. Read the part about the firewall below first.

3. The router, only for friends over the internet
   Pass port 10443, TCP and UDP, on to this PC. Routers call it port forwarding or virtual server. Nothing else has to be open.

K2XPC changes neither Windows' firewall nor the router. Undo both when you no longer host.

The connection is encrypted. You, as the host, see the players' internet addresses and what they do, and they see your address.
Points and ranks are kept on this server only; on another one everybody starts from zero.
The logs hold names and addresses (userdata\server_horizon.log and server_svo.log): look through them before you share them.
PLAYERS removes or bans somebody at once.

Keep a copy of server\data (statistics), server\Horizon\static\players.json (players), server\access.json (invitations) and
server\SVO\static\SSL (your server's identity: private, give it to nobody). With another identity all invitations are lost.

A newer version of K2XPC-MP: close K2XPC, copy its files over this folder. It has none of the four above, so they stay as they are.
Players have to change to the newer version too.

To play with a friend you need not host: the public server is there without any of this.


WINDOWS ASKS ABOUT THE FIREWALL

When you let others join, Windows may ask once whether SVO.exe may be reached from the network. SVO.exe is the one part of your
server that others connect to. The rest listens on this PC only.

Allow    Windows adds a rule that lets other devices reach SVO.exe, on every port it opens and from any address, on the kinds of
         network ticked in the question (private, public). Tick "private" only. SVO.exe opens one port to others: 10443.
Cancel   Windows adds a rule that blocks SVO.exe. You can still play on this PC, but nobody else gets in. Windows does not ask
         again: remove the rule (below) if you change your mind.

The question by itself opens nothing in your router. Friends outside your home reach you only if you also forward the port there.

A narrower rule, for your home network only
Choose Cancel first. Then open PowerShell as administrator, put in the folder of your K2XPC, and run:

  $svo = "C:\Games\K2XPC\server\SVO\SVO.exe"
  Get-NetFirewallApplicationFilter -Program $svo -ErrorAction SilentlyContinue | Get-NetFirewallRule | Remove-NetFirewallRule
  New-NetFirewallRule -DisplayName "K2XPC server TCP" -Direction Inbound -Action Allow -Program $svo -Protocol TCP -LocalPort 10443 -RemoteAddress LocalSubnet -Profile Private
  New-NetFirewallRule -DisplayName "K2XPC server UDP" -Direction Inbound -Action Allow -Program $svo -Protocol UDP -LocalPort 10443 -RemoteAddress LocalSubnet -Profile Private

The second line takes away what Windows made from the question: a rule that blocks would win over yours, and a wide one that allows
would make yours pointless. Your home network has to be set to "private" in Windows' network settings.
For friends outside your home these two rules are too narrow: leave out "-RemoteAddress LocalSubnet" then.

To remove it all when you no longer host
In the same PowerShell, the first two lines again. Or: Windows Security > Firewall & network protection > Advanced settings >
Inbound Rules, and delete every entry named SVO or K2XPC server. If you forwarded port 10443 in your router, delete that too.
EOT
fi
cp -r "$TC/llvm/." "$O/toolchain/llvm/"; mkdir -p "$O/toolchain/python"; cp -r "$TC/python/." "$O/toolchain/python/"
sed 's/$/\r/' LICENSE > "$O/LICENSE.txt"   # of the fork's changes; package_check.py wants it there, word for word
cat > "$O/THIRD_PARTY.txt" <<'EOT'
K2XPC includes these programs of others, unchanged, to build the game on this PC from your own copy:

LLVM 19.1.5 (clang-cl, lld-link and clang's headers), toolchain/llvm
  https://github.com/llvm/llvm-project/releases/tag/llvmorg-19.1.5
  Apache License 2.0 with LLVM Exceptions: toolchain/llvm/LICENSE.TXT

Python 3.12.10, embeddable package for x64, toolchain/python
  https://www.python.org/downloads/release/python-31210/
  Python Software Foundation License: toolchain/python/LICENSE.txt

The game server for online play, server/, only in packages that have it
  Horizon and SVO of MultiServer3 (https://github.com/GitHubProUser67/MultiServer3), changed: a separate program
  GNU General Public License, version 3: server/LICENSE. What was changed: server/CHANGES.txt
  Works of others in it, .NET among them: server/NOTICES.txt and server/licenses. Where its source is: server/README.txt

K2XPC, by dodoflump, which K2XPC-MP is based on: https://github.com/dodoflump/K2XPC. LICENSE.txt covers only what K2XPC-MP changed in it.

K2XPC contains nothing of the game: no data, no code. You need your own copy.
EOT
cat > "$O/README.txt" <<'EOT'
K2XPC-MP - Killzone 2 on PC with online play, from your own copy
Based on K2XPC 1.1.2 by dodoflump. Em portugues: LEIA-ME.txt
With pictures: https://github.com/Palamartchuk/K2XPC-MP

START
1. Extract the whole .zip into a folder, for example C:\Games. Program Files does not work.
2. Start K2XPC.exe. It shows what it needs of your game. Put that into the folder UPDATE AND GAME DATA HERE, or press CHOOSE FOLDER
   and show where it is.
3. Press BUILD GAME CODE. It takes one to five minutes, only once.
4. Press PLAY and choose a name.
5. In the game choose WARZONE, then ACCEPT. JOIN GAME shows who is playing, CREATE GAME starts a match.
Next time it is only PLAY, then WARZONE. The campaign and Skirmish need no server.

Nobody there? JOIN GAME then offers START WITH BOTS: you play at once, and others see your match in their list and can join.
Or press WAIT FOR PLAYERS in the launcher: it calls you with a sound when somebody comes.
With a friend: both choose WARZONE, one takes CREATE GAME, the other picks that match under JOIN GAME.
INVITE A FRIEND in the launcher copies a message that says so.

WHAT IT NEEDS OF YOUR GAME (folders of any name)
  - The disc: Europe BCES00081, USA BCUS98116 or Asia BCAS20066, as a decrypted .iso or as the folder that holds PS3_GAME.
    The USA and Asian versions have been tested less than the European one, and never online.
  - Update 1.28, extracted: USRDIR\added_data_ps3.psarc and USRDIR\patch_data_ps3.
  - Update 1.29, extracted, with its EBOOT decrypted: USRDIR\EBOOT.elf.
    1.28 and 1.29 may be in one folder, as a PS3 or RPCS3 leaves them, or in two.
  - Optional: the map packs, dlc_1_data_ps3.psarc to dlc_3_data_ps3.psarc, decrypted. Their maps appear in Skirmish.
  K2XPC contains nothing of the game and decrypts nothing. If your updates are .pkg files, RPCS3 does both steps: File > Install
  Packages (1.28, then 1.29), then Utilities > Decrypt PS3 Binaries with USRDIR\EBOOT.BIN of its folder dev_hdd0\game\BCES00081.
  Copy that folder here.

You need Windows 10 or 11 (64-bit), a graphics card with Vulkan, and a processor with AVX2 (2013 or newer).

BEFORE YOU PLAY ONLINE
  - It was tried with up to six copies of the game on one PC, and over the internet with one player and bots. Expect errors.
  - Whoever runs a server sees your internet address, your name and what you do in the game, passwords of matches too. Use none that
    you have elsewhere. On the public server you meet strangers.
  - There is no voice, no messages, no clan matches and no text chat in a match. Points and ranks are kept by each server for itself.
  - The program is not signed, so Windows warns you. The release page has the SHA-256 of each file; yours is shown by
      certutil -hashfile FILE.zip SHA256
    If they differ, do not run it.

GOOD TO KNOW
  - Everybody needs the same version. K2XPC-MP does not update itself: close it and copy the newer one over this folder.
  - Your account has no password: it is a key on this PC, and gone with it. ONLINE, MORE, MY ACCOUNT, SAVE MY ACCOUNT writes it into a
    file. On a new PC choose I HAVE AN ACCOUNT when K2XPC-MP asks for your name. Whoever has the file (.k2account) plays as you: send
    it to nobody. DELETE MY ACCOUNT, on the same page, deletes your data at your servers.
  - A friend's own server: copy the link they sent you, then open K2XPC-MP. An invitation file (.k2invite) can be dropped on its window.
    To host yourself: ONLINE, HOST ON THIS PC, and read HOSTING.txt before others join.
  - ENTER or a click skips the opening film. LANGUAGE is in the main menu under PC SETTINGS: 16 languages; French, Italian, German,
    Spanish, Polish and Russian also have voices. PC SETTINGS and OPTIONS have display, graphics, mouse, keyboard and controller.
  - JOIN FRIEND puts you in your friend's squad and team. To play against each other, leave the squad on the SQUADS page (key Z), then
    change sides under FACTIONS.
  - Keyboard and mouse, Xbox, DualShock 4, DualSense and PS3 controllers work. A PS3 controller needs its USB cable and SET UP PS3
    CONTROLLER at the top of the launcher, once for each USB port. It then uses WinUSB, a driver that is part of Windows, and other
    programs cannot use it. To undo it: Device Manager, uninstall "PLAYSTATION(R)3 Controller", plug it in again.
  - TOOLS in the launcher: THREADS sets how much of the PC BUILD GAME CODE uses. Each thread can need 1.5 GB of memory.
  - K2XPC Skip Launcher.exe starts the game without the launcher once everything is ready. Keep it here; a shortcut can go anywhere.
  - Saves and logs are in the userdata folder (SAVES in the launcher). k2xpc.log is the latest run.
  - Something looks wrong? Press F9 while you see it. The game stands still for a few seconds and writes a picture and a recording to
    userdata\bug_reports. That folder and the logs hold names and internet addresses: look through them before you share them.

CREDITS
K2XPC-MP is a fork of K2XPC by dodoflump, who made the PC port. Its online play uses a changed MultiServer3, by GitHubProUser67 and others (GPLv3).
Killzone is a trademark of Sony Interactive Entertainment. K2XPC-MP is a fan project, not made or endorsed by Sony Interactive Entertainment,
Guerrilla Games, or the author of K2XPC. It contains no part of the game: you need your own copy.
License of the changes: LICENSE.txt. Programs of others: THIRD_PARTY.txt.
EOT
if [ -n "$INVITATION" ]; then mkdir -p "$O/invitations"; "$TC/python/python" -B tools/package/invitation.py "$INVITATION" "$O/invitations/K2XPC-MP.k2invite" || exit 1; fi
{ printf '\357\273\277'; sed 's/$/\r/' tools/package/LEIA-ME.txt; } > "$O/LEIA-ME.txt"
"$TC/python/python" -B tools/package/package_check.py "$O" || { echo "NOT to be given out as it is"; exit 1; }
du -sh "$O" | cut -f1
