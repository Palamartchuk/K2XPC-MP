# Online play (off by default)

To try it: [ONLINE-SETUP.md](ONLINE-SETUP.md).

The game brings its own online client: Sony's Medius for lobbies and matches, and web-like menu pages (SVO). What it needs from the console is small:
sockets, "the network is up" and a signed-in identity. `runtime/src/net.cpp` has these. Unless it is switched on nothing of it is
used and `offline.cpp` answers as before (SERVICES.md, "Offline").

Tried on 23 December 2026: two copies on one PC in one Warzone match on Pyrrhus Rise, both at 60 fps, with the same clock; one picked up the
propaganda speaker, and the other saw its marker turn red and move with the carrier. On 24 December one of them shot the other, one left the running match and
came back, and a match went to its end and on to the next. Not tried: two PCs, more than two players.

25 December 2026, two copies of the package on one PC, everything through the launcher: one hosted and made an invitation for four players, the other opened it. WARZONE listed
three servers: one that did not answer, one without a tunnel and the host's behind its tunnel; the player went from one to the next. A match with a password refused a wrong one and let the right one in.

Mouse and keyboard, 24 December 2026: one of the two players used only these, from the title screen to walking, aiming and shooting in the match
(`KZ_KBM_LIVE`, INPUT.md). The list of matches was tried with three of them, two made by a test client.

With RPCN accounts, 24 December 2026: both players signed in at an RPCN server on the same PC, the game server checked their tickets, and they met in one match.

**It is not proven for players.** There is no voice and no text chat in a match, and of the messages only invitations to clans work. It was only tried with a modified game server and an RPCN server of our own: on one PC, with the server on a second PC at home, and with the server on a rented machine in Miami. Never with players in two homes.

## Settings
The launcher's ONLINE page (`launcher_online.cpp`) lists the servers the player has added, this PC first if it hosts. PLAY uses the marked one. The other
pages are OPEN INVITATION, HOST ON THIS PC, FRIENDS and MORE (name, ONLINE PLAY on or off, a K2XPC-MP server by its address, other servers with address,
certificate and RPCN sign-in, under ADVANCED). The pages are in English, and in Portuguese on a Windows that is (`launcher_text.cpp`; `KZ_LAUNCHER_LANG=en` or `pt` for tests). All text is typed in the launcher (`launcher_entry.cpp`), with a drawn keyboard for the controller and the mouse.

What the launcher writes, in `userdata`: `servers.json` and `online_list.cfg` for the added servers and who the player is, `online_here.cfg` for the server on this PC,
`online.cfg` for a server given by hand, or by an invitation of version 1. k2xpc.cfg has `online` (0 or 1), `online_server` (`list`, `host` or
`address`) and one `online_name <id> <name>` for each server the player has entered. While ONLINE PLAY is on and something is missing, PLAY leads to the page.
A made invitation is put into the folder `invitations` beside K2XPC.exe.

### The first start
Who never had a server (no `servers.json`) and does not host is offered the newest good invitation in `invitations` as soon as the game is ready: PLAY asks for a name, joins and starts the game.
Without one there, the launcher looks for a link: first among what is copied, then in `online/server.txt` of this repository, from raw.githubusercontent.com (so GitHub sees the player's address, and the server there does too).
It says nothing when the file has no link, and nobody's address is in the program. Of several public servers it offers the first that answers; all are asked at once.
K2XPC Skip Launcher stops at that page too. When none in the folder is good any more, the launcher's first page says why. Without any, that page says that WARZONE needs a server.
In the game WARZONE then says the same; chosen again within half a minute it ends the game, and `K2XPC.exe --online <process>` opens the launcher on its ONLINE page (`offline.cpp`, `kz_online_page`).

### A server that comes with the package
`INVITATION=file` in `make_package.sh` puts an invitation of an open server into the package as `invitations/K2XPC-MP.k2invite`, without a code or a last day (`invitation.py`; anything else is refused).
It is offered like any other, after a friend's. There is none by default. The link in `online/server.txt` does the same without a new package.
A newer package that is copied over the old one can bring a new address: when a player's list has the same server (the same certificate) it takes over what the file says. Other servers are not touched.
A server with another certificate is another server: players who have a list already get it only through ONLINE, OPEN INVITATION, where the file is listed. One in `online/server.txt` is there for them too (see "All servers at once").

For tests, `KZ_LAUNCHER_KEYS=2.0:right,2.1:enter,4.0:=text,5.0:pad-a,6.0:click=x/y` steers the launcher by itself, a key at each second. `KZ_LAUNCHER_CLIP=file` stands for the clipboard, `KZ_ONLINE_PUBLIC=file or address` for `online/server.txt`.

For tests, `KZ_NET=C:\test\net.cfg` names another file, whatever the launcher says. Both have one `name = value` a line; lines with `#` in front are comments:

| Name | What |
|---|---|
| `server` | IPv4 address, or a host name, looked up when the game starts and again if that failed. Without an invitation or a sign-in only one on the local network or this PC. The names of the closed servers lead there |
| `name`, `region` | online name (3 to 16 letters, digits, `-` or `_`; `Player1` if not given) and two-letter country of the account (`gb` if not given). With a sign-in the name is the account's |
| `ca` | file with the root certificate the menus' https server is checked against (.pem or .der, see below) |
| `key` | file of 96 bytes (P-256: x, y, d) to sign the test tickets with. Only for a server that checks signatures and has the public half; without it they are not signed |
| `player_key`, `server_name` | from an invitation: the key that signs the player's tickets, encrypted for this Windows user (DPAPI), and what the host calls the server |
| `tunnel` | the encrypted way to the server: 64 hex digits, and `:port` when it is not 10443 (see "The tunnel") |
| `told` | another address or name the server gives for itself; it leads to `server` as well (see "Who may send") |
| `rpcn`, `rpcn_user` | RPCN server and the name of the account there; empty: no sign-in |
| `rpcn_secret`, `rpcn_token` | what that server gets for the password, and the token from its mail; encrypted for this Windows user (DPAPI) |
| `rpcn_cert` | SHA-256 of the RPCN server's certificate; needed for a sign-in |
| `servers` | file with the servers the player has added (see "Several servers"). With any in it they take the place of `server`, `ca` and `server_name` |
| `log` | 1: most network calls in the log, one line each |

`KZ_NET_ALL=file` is a second file of the same kind, which the launcher hands over as well (`online_list.cfg`): with it WARZONE is over all servers (next but one section). With `KZ_NET` alone there is only what that file says.

### The certificate
The game checks the menus' server against one root certificate, of the closed servers. The one of the settings takes its place, the check stays. With
MultiServer3 it is `MultiServer_rootca.pem`, which the menu server (SVO) writes into `static/SSL` when it first starts: choose that file as it is.
MultiServer3 has the key of this root in its public source, the same for everyone: it lets the game in, but does not prove whose server it is.
It may be any RSA root of up to 2048 bits. The game's TLS knows nothing newer than SHA-1, so `net.cpp` (`set_root`) hands it the root without the check of the
root's signature of itself. The certificate the server shows must be signed with SHA-1 (see "The server").

### Players
`userdata/player.cfg` (the second player: `userdata/player2/player.cfg`) has the player's own key, P-256, made on this PC when it is first needed and encrypted
for this Windows user. It is the same for every server; a server only gets the public half. People compare keys by the mark, `AB12-CD34`, the start of its
SHA-256. A file from another PC cannot be read: the launcher says so and offers the ways out (below); `player_aside` puts the old file beside the new one.

### Keeping your account
There is no password and no address of a player: the key is the account (`account.h`). It lasts longer than K2XPC's folder in two ways.
- **A file.** ONLINE, MORE, MY ACCOUNT, SAVE MY ACCOUNT writes `K2XPC-MP account NAME (keep private).k2account` into Documents: JSON with the name and the key as they are, and first a
  sentence that whoever has the file is the player. It is a file and not a code on the screen, because people post pictures of their screen; it is not written into K2XPC's own folder, because people pass that on.
  `saved` in `player.cfg` says when; until then the launcher's first page reminds of it. I HAVE AN ACCOUNT, beside the first name, finds such files in Documents, Downloads, on the desktop and on USB drives, and one can be dropped on the window.
- **A copy on this PC**, encrypted for this Windows user like `player.cfg`, in `%LOCALAPPDATA%\K2XPC-MP\<mark>`. A new K2XPC-MP in another folder offers it before it asks for a name. It is made when the launcher opens, never by a hidden one of a test (`KZ_LAUNCHER_SHOTS`); `KZ_ACCOUNT_HOME=<folder>` stands for all these places.

A folder copied to somebody else does not take the account along: its keys cannot be read there, and the launcher says that. Another account can take the place of the one in use; the first stays in the list of this PC.
**CHANGE NAME** and **DELETE MY ACCOUNT** ask the servers of the player's list at once (`POST /k2mp/account`), and the public ones that answer, where WARZONE may have led. A name can be changed once in 30 days, and nobody else gets the old one
for that time; points, matches and clan go along. If one server says no, the name stays as it was when none said yes; else that server goes on with the old one, and the launcher says which. Deleting forgets the key only when it is done everywhere on the list.
**One account at two places:** the second sign-in is refused (-997) while the first one lives, and the game says that the account is playing already. A session that has been silent for 12 seconds, after a crash, makes room.
**A key that is lost:** only the host can help, `k2mp-admin give NAME NEWNAME` (`Servers/SVO/Join/Accounts.cs`). It takes a week, and ends if the name's own key comes in that time. A key that was stolen cannot be called back by its player; the host can give the name to a new one.

### Entering a server
`join.h` asks a server who it is (`GET /k2mp/info`) and enters the player there (`POST /k2mp/join`), at the port of the game's https, 10061, with TLS 1.2 or later.
The certificate must be signed by the root the player has from the invitation, before anything is sent. The request has the name, the public key and the
invitation's code, and is signed with the key over the server's id and the time, so it is of no use at another server. `POST /k2mp/account` is signed in the same way: `what` is `rename` or `delete`. Asked with an address only
(`server_look`), the root comes from the server itself: whoever is in between then could give their own.
Certificate and tunnel key of an entry have to belong together. Whoever makes a file with the certificate of one server and a tunnel of their own would stand
between the two, read along and could sign in there as the player. So `server_join` first asks what the server's tunnel key is, with TLS that only that
server can answer, and tells nothing when it is another one (`Join::astray`). The game does the same each time WARZONE goes to a server. One that is
too old to say its key, or has no tunnel, is entered as before.

The ticket the game signs in with names its server too: its serial begins with the server's id (the first 8 bytes of the SHA-256 of its root), and a server takes
no others. Client and server have to be new enough together: the server refuses an older client.

### Invitations
A `.k2invite` file, version 2, has the server (name, address, root certificate, rules), a code and an end date. One code can be for one player or a group. The
code lets in whoever has it as long as it counts, but it does not let anybody play as somebody else: the key stays on the player's PC. The server
keeps only the code's SHA-256, in `server/access.json`, with the uses left.
- `runtime/src/invite.h` has the file, the host's `players.json`, `access.json` and `host.json` (where the server listens, what address players are told) and
  the tickets. Launcher, `k2mp-admin` and server can change the lists at the same time: each holds `<file>.lock` meanwhile. Entries of newer versions stay.
- The file is JSON, at most 16 KB, and is refused whole if anything in it is wrong: an unknown entry, a damaged
  certificate, an address that is not one, a server name with invisible characters.
- The same as a link: `https://github.com/Palamartchuk/K2XPC-MP#join=<address>/<tunnel key>/<code>`, without the code for an open server. What stands behind `#` never leaves the browser. The key decides who may answer at that address
  (see the tunnel below); the certificate, the name and the rules then come from the server itself.
- Version 1 is still read: it is for one player and has the private key in it, so whoever has the file plays as that player.
- The tickets have "K2MP" as their signer, otherwise they are like the test tickets. A server that knows the key is needed. The key itself is never sent.
- With a key the server may be outside the local network, but then only through its tunnel.
- A refused invitation: the game itself only says "check network connection". `net.cpp` (0x4CA098, the game's function for the answer to the sign-in) shows a
  notice with the likely reasons when the server answers `MediusLoginFailed` (-995), and only then; the error page after it says the same. The server has to send the whole answer, as for a success: the game drops a shorter one.
- `services_tests enter <file or address> <name> <folder>` does what the launcher does with an invitation; `KZ_NET=<folder>/online.cfg` then plays there.
  `KZ_TEST_JOIN="<address>|<server folder>"` lets the test `join` try all answers of a running server.

`KZ_TEST_VECTORS=<folder>` with the test `invite` writes tickets, good and bad, to try a server's check with.

### All servers at once
Nobody has to point their copy at a server. WARZONE is over the player's own servers and the public ones together: JOIN GAME has the matches of all of them in one list, and choosing one goes there, whatever server it is on.

- **Which servers** (`server_browse.h`). The player's own, and those in `online/server.txt`: links of open servers, one in each line, the most important first, at most 16. The launcher and the game read the file at
  each start, every ten minutes while they run, and keep it as `userdata/servers_public.txt` for when it cannot be reached. K2XPC-MP before 0.1.2 takes the first link and passes over the others.
  `main` after a link is the project's own server (MAIN SERVER): a mark in our file, never in what a server says. [PUBLIC-SERVERS.md](PUBLIC-SERVERS.md) has the rule for the list.
- **The order** (`browse_before`), in the launcher as in OPTIONS, CHANGE SERVER: those that answer, then where more people are, then the shorter delay. The delay is how long the server's port took to answer the TCP connection of such a request, the shortest
  of the last four (`tunnel_delay`); a server without a tunnel is on this PC or in the home network and has none. It is the way to the server. A match runs over its server, so the way of its host comes on top.
- **Left out by the player** (HIDE in the launcher, `userdata/servers_hidden.txt`, a server's key in each line): it is asked once at each start, for its name, its matches are not shown and WARZONE does not begin there. SHOW, or joining it with its link, takes it back.
- **What it says of itself** is not proof. More than 4096 players or 2048 matches count as nothing said. When two servers have one name, all but the first show the start of their `id` behind it, and the main server keeps its own.
- **News in the same file** (`public_news.h`), in lines that every version before passes over: `# newest 0.1.4` shows "NEW VERSION" and a button to the release page in an older K2XPC-MP, which does not update itself; `# meet Saturday 20:00`
  (UTC, every week) shows on the launcher's first page when everybody meets, in the player's own time. Neither is there by default, and a line that is not exactly so is passed over.
- **What they are asked.** `GET /k2mp/matches` at the entrance, before any sign-in: what `/k2mp/info` says, and with it `list`, the open matches, each with the fields that the game's own list has of one. A server for
  invited players gives the list only to those: the client then comes to port 10061 as a player, with the proof of the tunnel. Everybody else sees the numbers alone. The others are asked without the player's key or
  name; an open server gets them only when the player goes there. No server is told of other servers. A server from before answers 404; then `/k2mp/info` says how many matches there are, and the list has one row for that server.
- **Who was there, and who waits.** A player who finds nobody leaves after a minute, and so does the next one. So a server also says in `/k2mp/info` when somebody was there last (`last`), on how many of the last seven days for each hour of the
  day, UTC (`hours`), and how many launchers wait (`waiting`). The launcher's first page shows it: "Nobody is online now, last player 42 minutes ago, most come from 20:00 to 23:00", the last part once at least four visits show it.
  WAIT FOR PLAYERS asks with `GET /k2mp/wait/ID` instead, every 20 seconds. ID is 32 hex digits, new at each press, so the server learns nothing of the player; it counts the launcher for 70 seconds more and keeps no more than eight from one
  address. When somebody comes or waits as well, the launcher makes a sound and its button in the taskbar blinks. Times and numbers are all that is kept (`data/company.json` at the server, `Company.cs`).
- Each server is asked on a thread of its own when the launcher opens and every minute while its first page is shown, when WARZONE is chosen and when JOIN GAME searches. The search waits up to 2.5 seconds for answers that are still to come. One that is off holds up nothing.
- **Where WARZONE begins** (`choose` in `warzone.cpp`): at the server on this PC or one entered by hand, if that is what the launcher started with; else at the one chosen in the launcher or joined last (`use`), if it answers;
  else where the most people are; else at any that answers. One that turns out to be gone, or does not let the player in, is passed over for the next. Only when none is left a message says so: the game waits up to 9 seconds for that,
  as a server that was off may be back. The game is told the server before it signs in, so its own page with the servers does not open.
- **JOIN GAME** (`edit_others` in `port_menu.cpp`) puts the rows of all servers in one order (`rank_of`): more people first, then the shorter delay, full matches last. `search_filters` gives the filters of the page to `match_fits`, so they count for all. Beside the list,
  the place where the closed servers had their region says on which server the chosen match is and how far that is, `NAME  -  45 MS` (in Japanese, Korean and Chinese it is a column). Behind the size stands how many bots the match has, `1/32  BOTS: 6`: the server counts only
  players, and the match's own settings have the bots. QUICK JOIN takes a match here first, then one of another server that is open, without a password and not full.
- **JOIN GAME opens on the list** of what is there. The page with the search settings, which came first, is one step back (CIRCLE, ESC). They are remembered as before.
- **The list is asked for again** every 15 seconds while the player looks at it, without the box that says so. The chosen row stays chosen, also when others come before it. Not while a box or OPTIONS is open, nor on further pages.
- **Nobody has a match open**, the usual case of a small project. The menu of WARZONE says so beside JOIN GAME, and the list has rows to press. START WITH BOTS is the first and leads into the running match without another press: it makes the
  match (`creategamepresetmenu.jsp`, `edit_create`), up to 11 bots and never a ranked one, takes a team after one second instead of thirty (`edit_faction`) and says in the lobby that the player is ready (`edit_lobby`), where a player alone read
  "Waiting for Players to Join" and waited in vain. START A MATCH makes the usual one, whose lobby waits for others. Below stands who is online where. If matches are open that only the player's search leaves out, the page says how many, and SHOW ALL
  MATCHES resets the search. CREATE GAME has the match with bots as its second line, but not in Japanese, Korean, Chinese and British English, whose page has no room for a line more; there START WITH BOTS is the way.
- **A match has the name of the player who made it** (GARZA5), not WARZONE like all others: that is how friends find each other in the list. The matches a player saved keep the names they were given.
- **One page for all servers.** The game takes a page of the server for the last one only when it is empty. With one match on the own server the others' therefore stood on a second page (0.1.2). A page that is not full is the last one now.
- WARZONE's menu has, beside JOIN GAME, how many matches are open and how many people are online on all servers, looked at again every five seconds. A single one online is the player, and is not mentioned.
- **The change.** The page goes back to the main menu, which signs out as always, and then signs in again by itself (`edit_network`): `enter` in `warzone.cpp` joins the server (it says at once when it knows the key),
  `net_go` in `net.cpp` makes it the one the game's sockets reach, the ticket is made for it, and `online/menu.jsp` and `joinsearch.jsp` go on into the match. It took 10 to 17 seconds in the tries. If the match ended
  meanwhile, the list opens instead. The game ends a sign-in that begins while the last one is still being taken down; the page then tries again, up to five times.
- An open server takes a new player at the first visit. When somebody else has the player's name there, it gets an end, `-` and four digits of the key, and a notice says so. A server takes 30 tries in ten minutes from one address, which many players may share; where it was let in once since the start, the game goes on without another.
- Each server has a licence page with its rules. The game remembers one; the port remembers all that were accepted (`userdata/servers_accepted.txt`), so each is shown once.
- **CREATE GAME** makes the match on the server the player is at. The WARZONE menu names it, and CREATE GAME says it again. OPTIONS, CHANGE SERVER opens the game's page with the servers (`universeselect.jsp`), each with its players, matches and delay, or NO ANSWER.
- Friends, clans and statistics are the server's: they are those of the one the player is at.
- **Points on several servers** (`ranks.cpp`). The word `official` behind a link in `online/server.txt` marks a server whose points are the official ones. Only servers that share one progress may have it; today that is one. The
  list alone says so, never a server about itself. The pages show OFFICIAL RANKS or OWN RANKS beside a server, and a notice comes when the player signs in at a server with other points than the last one (`userdata/ranks_last.txt`). Without
  the list nothing is claimed. Versions up to 0.1.2 do not see the word: they end a link at the first space.
- Text from servers is checked before it is used, all of a match or nothing of it (`match_of` in `join.cpp`), and `<`, `>` and `&` of a server's name do not reach the page.

`KZ_TEST_BROWSE="<server folder> <link> <link>"` lets the test `browse` ask two running servers that are open to everybody.

### Several servers
A player can add up to ten servers (`userdata/servers.json`, `server_list.h`). K2XPC has none built in. The game has a page for the choice,
`universeselect.jsp`, which shows up to ten names and skips itself when there is one. The closed servers sent that list. Now the game makes it from
the player's file (`sub_004B1EC8` in `net.cpp`), so no server is asked and none can put another one into it.

- The address in the list is `s<id>.k2xpc.scee.com`. When the game goes there (`sub_004B1FA0`), K2XPC takes that server's address and root certificate. The game's
  sockets reach only the server chosen, until another is chosen.
- `use` in the file names the server to begin at. When it is empty, or that server is off or does not let the player in, it is the main server, and if that is off too, where most people are (see "All servers at once").
- `id` is the start of the SHA-256 of the root certificate, so a server that changes its certificate is another server.
- Names and rules are text of other people: length, control characters and letters that turn the line around are checked, and `<` and `>` do not reach the page.
- A server outside the local network is used only with an encrypted connection (`tunnel`).
- The player's key and name are the same everywhere. Each server gets only signed tickets, never the key.
- A file that is damaged or from a newer version is not overwritten. Entries it does not know are kept.
- The game asks for its ticket before the page opens. At the choice K2XPC replaces it with one for the server chosen (`renew_ticket` in `net.cpp`).
- A server that is off, does not answer or has an unknown name ends in the game's error page (code -10 or 4002; 5021 when the host leaves during a match; -16 when the server ended the session, also after a ban). The game
  called that an "unrecoverable error" of the player's network; now the page says that the host has left, the server is off or the connection failed (`edit_error` in `port_menu.cpp`). With a tunnel K2XPC knows more:
  the server sends something every 10 s, so when 13 s passed without anything and it answers again, the page says that the connection was interrupted (`TunnelEar` in `tunnel.cpp`). From there
  WARZONE shows the list again, and another server can be chosen. For one that does not answer at all, a connection is given up after 7 s, and those the game tries right after it at once.
- UPLOAD TO KILLZONE.COM in the campaign's statistics would open the first address of the list without a choice (`campaign/syncstatistics.jsp`), and crashed the game after it. A K2XPC server has no place for them:
  the button now only says that nothing was sent (`edit_upload` in `port_menu.cpp`).

### Private matches
CREATE GAME has a password under OPTIONS. The search shows such a match with a padlock, and the server compares the password when a player joins.

- With a wrong one the game says "THE PASSWORD IS INVALID." and the player stays in the search. For that the server's refusal must have its full length:
  the game drops a shorter one and reports a lost connection.
- QUICK JOIN sends the word "password" as the password. The server refuses it like any other wrong one.
- The keys of the match's party do not open the match.
- The server knows the password, so whoever runs the server can read it.

### Who may send
Datagrams are given to the game only when they come from the server, from 127.0.0.1, or from an address the game has written to. Others are dropped, and `select`
does not report them. A sender's address can be forged, so this keeps out strangers, not somebody who knows the server's address and the port. With the server at
127.0.0.1 the game's ports are open on 127.0.0.1 only.

A host who plays on the server's own PC reaches it at 127.0.0.1, while the server tells all players its outside address. `told` names that address, and it
leads to 127.0.0.1. The PC's own addresses on the local network do so without it.

### The tunnel
A server on the internet is reached through one port, 10443 TCP and UDP. Everything between the game and the server goes through it encrypted, and nothing goes
past it: when the tunnel does not work, the game is offline.

- `tunnel` is the SHA-256 of the server's public key, from the invitation. Another key at that address: nothing is sent, and the log says so.
- The server asks for proof as well: only a player on the host's list gets through to the game's servers. Anybody else gets to the entrance, where one asks what
  server it is and joins (see "Entering a server"). A player who is banned or taken off the list loses the open connections within about two seconds.
- The proof is made with the player's own key. `tunnel_as` says which; without it `tunnel.cpp` reads the settings the game runs with (`KZ_NET`). So a server with
  a tunnel needs an invitation, or an open server's entry: a sign-in at an RPCN server is not enough.
- Each connection of the game is a TLS 1.3 connection (Windows' own TLS; Windows 10 has only 1.2). Datagrams are sealed with AES-256-GCM, with keys that come over
  TLS and are new for each connection. A packet that was changed or comes twice is dropped.
- `tunnel.cpp` leads the game's sockets to sockets on 127.0.0.1 and sends on from there. The game knows the server by an address nobody has (192.0.2.64 and up).
- After a lost connection the datagrams go on by themselves, within 60 seconds with the same ports at the server. The game's own TCP connections end, as without a tunnel.
- Each datagram grows by 36 bytes. The largest one the game sent in the matches tried was 237 bytes. Up to 60000 pass; those too large for the network are split by it.
- Whoever runs the server sees everything: it ends there.

The server's side is a part of its menu server (SVO, `Tunnel/`). What goes over the wire, numbers with the high byte first:

- TLS, ALPN `k2mp/1`. The client checks the key before it sends anything, then sends `K2T2`, a byte (1 a stream, 2 datagrams, 3 the entrance) and the server's
  port (2 bytes, 0 for datagrams).
- For 1 and 2 the gateway sends a challenge, 32 random bytes. The client answers with its public key (64 bytes) and its signature (64, ECDSA with SHA-256, r and s) under
  the text `k2mp-tunnel|<server id>|<SHA-256 of the gateway's key>|<challenge>|<kind>|<port>|<public key>`, all in small hex digits, kind and port as decimal numbers. What
  is signed for one server is of no use at another, nor a second time.
- Then the answer, a byte: 0 connected, 1 the server behind is not running, 2 not a port of the game, 3 too many connections, 4 the client is too old, 5 not a player
  of the list, or a wrong signature.
- The entrance answers 0 and is then the service of "Entering a server" itself, with TLS of its own. SVO answers it in its own process: nothing goes on to a port.
- A client from before the proof sends `K2T1` and gets 4, except for port 10061, which leads to the entrance: there it reads the server's number, 2, and tells the player
  to get the new version. Client and server have to be of the same number (`kServerVersion`, `NewPlayers.Version`).
- A stream then carries the bytes of the game's connection as they are.
- For datagrams the client adds, after its signature, the session (8 bytes) and the secret (16) of the connection it lost, or zeros. After the 0 the gateway sends a new session, a new
  secret and two keys of 32 bytes, to the server and from it. Both sides send a zero byte every 10 seconds; after 35 without one the connection counts as lost.
- A packet: session (8), number (8, from 1, never twice), then sealed: the game's own port (2), the server's port (2) and the datagram; then the tag (16). The nonce
  is four zero bytes and the number, and the first 16 bytes are the additional data. Numbers more than 1024 behind the highest are dropped.

### Sign-in
Without an invitation or a sign-in, K2XPC makes the tickets itself. They prove nothing, so they only go to servers on the local network. For any other server without an invitation the player needs an account
at an RPCN server, the stand-in for PSN of the RPCS3 project. `rpcn.cpp` signs in there, takes a signed ticket for the game and signs out. It cannot make accounts.

- RPCN servers make their certificates themselves. The first one seen is kept (`rpcn_cert`). If another is shown later, nothing of the account is
  sent, and SIGN-IN asks before it takes the new one.
- `rpcn_look` gets the certificate's SHA-256 without sending anything of the account, so that it can be shown before the first sign-in.
- SIGN-IN in the launcher tries the account at once and keeps it only if it works. The game asks for a new ticket each time WARZONE is chosen.
- When it fails in the game, the game shows "disconnected from the network" with code -2147309046. The reason is in the log; choosing WARZONE again tries again.
- MultiServer3 knows the tickets of RPCN's public server and adds `@RPCN` to the name on its side. The game does not show it.

**Ask first.** Neither the public RPCN server nor a public game server was tried, and nobody who runs one has been asked yet. RPCN's author gives no support for
programs other than RPCS3.

#

## The server on this PC
A package can carry a game server in `server/` (`Horizon/` and `SVO/`; `SERVER=` of `make_package.sh`). The normal package has none, and then the launcher does
not offer it. With one, the ONLINE page has HOST ON THIS PC (`online_server` in k2xpc.cfg: `address` or `host`). Nothing is chosen
at first, and the server never starts unless the player chose to host and ONLINE PLAY is on. It has no window, listens on 127.0.0.1 only until the host changes WHO CAN JOIN (`server/host.json`), and ends with the last
K2XPC that uses it (`local_server.cpp`).

### What the server may do on this PC
Others send it data, so it has fewer rights than K2XPC. `services_tests ... local_server` checks this with stand-ins for both programs.

- **Horizon** (lobby and matches, the large and old part) is shut in: a restricted token. It cannot open what belongs to the Windows user alone, such as their documents or
  the player's key, nor the server's own private keys. It reads `server/`, and there writes only to `Horizon/static/MediusSimulatedDatabase` and `status.json`; in
  `Horizon/static` it can add a settings file that is missing. For this the launcher adds entries for the SID `S-1-9-1261590608-1398097494-1` to the access lists in `server/`.
- **SVO** (tunnel, menus, statistics) has no administrator rights and no privileges, but opens files as the user does. Shut in it does not start: Windows' TLS
  takes only keys from the user's own key store, which such a program cannot write to. This was tried with a restricted, a write-restricted and a low-integrity token.
- Neither can start other programs. Together they get 1.5 GB of memory, each at most 1 GB. The network is not limited by this.
- Before the start the launcher tries whether the program could open what it needs. In a folder where it could not, it gets the next larger rights, and K2XPC's log says so.
- `userdata/server_horizon.log` and `server_svo.log` begin anew with each start. At 8 MB one is moved to `server_horizon.old.log` or `server_svo.old.log`, which is replaced each time.
- With a tunnel in `host.json` and `"InvitationOnly": false` in `Horizon/static/medius.json` neither program starts; the log says why.

SECOND PLAYER starts `K2XPC.exe --player 2 --play`. The built game, the update and the player's files are shared; settings, saves, log and the driver's cache are
in `userdata/player2`. While two K2XPC run, a controller acts only on the one in front (`pad_mine`, two_copies.cpp).

## The way into a match
Ports are the server's: universe 10071, sign-in 10075, lobby 10078, matches 10073 (TCP) and 50000 up (UDP, one for each connection to a match), menus 10060
(http) and 10061 (https).

- A guest joins the **party** of the match first and the match after it. The host must be told of the guest there: the game asks for notices with
  0x21 in its connect message, without the 8 that servers know.
- `Sync_Profiles.jsp` is opened as a popup on entering a match, which goes on when the page closes itself.
- The match browser filters with "field 5 greater than 0", the field on the left.
- What JOIN GAME asks is a list of comparisons that 0x269C58 makes: 4 maps, 5 the player's group of ranks (MY RANK ONLY), 6 missions, 7 password, 9 region, 10 size, 11 has missions, 12 ranked or not; compared with 1 <, 2 <=, 3 >, 4 >=, 5 ==, 6 !=. The
  port changes two (port_menu.cpp, `search_filters`). With RANKED MATCH on ALL, a value the port adds, 12 is left out: a match with bots is unranked and was found only by who set
  NO. And 5 is always 0, as every match has it here (net.cpp, one group for all): the game asked for the group of the player's points, so that from 200 points on nobody found a match.
- Japanese, Korean and Chinese have the disc's page for JOIN GAME, which calls `InitFilteredGameList` with nine values where 1.29 takes eleven: in Japanese it did not find a match that was there. The port adds the two.
- A match gets the game's word for WARZONE as its name. In Russian and Korean CREATE GAME ended in error 25 half a second after the match was made: the server filled its text fields up to so many
  letters, not bytes, so with other letters than ASCII the message grew and what follows moved ("СЕТЕВАЯ ИГРА": 75 bytes in a field of 64). The server measures bytes since 26 December 2026.
- For the match the game takes UDP ports from 6000 to 6999, and gives up (network error 5015) when one is in use, as with two copies on one PC. `net.cpp` then
  gives it a free one. The game does not learn the other number, so this needs a server that answers to where a packet came from, as MultiServer3 does.
- The line under the title of eleven pages of a match says whether it is ranked (port_menu.cpp, `edit_titles`): the rules of the match lie behind 0x11B077C, +60, there +759 ranked, +748 the number of bots.
- If a result does not count in full, the server says why in its answer to `Game_Finish_Submit.jsp`: `ceTrace("PORTw...")` before `gScoreProcessor:Close()`. The page that sent it cannot be reached from there (its scripts
  run in another browser of the game), and without `Close` the game waits 25 seconds and calls it a server error. The box in which it says that a player was removed shows the text (`edit_results`).
- `game/tempgame.jsp` belongs to the statistics, which the server keeps (`server/data`). On a server without that page the game offers to play without them.
- The game hands the players it met to the console's list (`sceNpBasicAddPlayersHistoryAsync`) and keeps the number of that request until it is told that it is
  done. It does not leave the network while another player waits to be handed over. `net.cpp` answers with 0, "nothing pending". A number that was never
  finished left some players at "DISCONNECTING FROM THE NETWORK..." or kept WARZONE from opening again.
- When the host of a party leaves, the game waits 3 seconds and joins another player's. If the server went down in between, the party was gone and the game
  read address 0 and closed. `game_fixes.cpp` (0x4B1118) leaves that step out when there is no party. Seen once in play; checked by calling the function without a party.
- The page CHEATS (PC_SETTINGS.md) has no effect online: `net_online` in `net.cpp` says whether the game is signed in at a server or in a match
  with others. The campaign and SKIRMISH keep the cheats.

## Friends
The game has a list of friends of its own: WARZONE, JOIN GAME, tab JOIN FRIEND. It shows the friends who are in a match, and CROSS joins them. On the console
the names came from the PSN account. Here they are in `userdata/friends.json`, next to the settings of the player, and the launcher changes them (`friends.h`):

`{ "version": 1, "friends": [{ "name": "Anna", "mark": "AB12-CD34" }], "blocked": [], "met": [{ "name": "Bobby", "mark": "", "when": 1798160000 }] }`

- **Both have to add each other.** The server says that a player is online, and in which match, only to those whom that player has added too. Everybody else gets
  the same answer as for a name that does not exist. The server forgets the lists when the player signs out.
- A change to the file reaches a running game within two seconds, and the server with it.
- While the player is online and not in a match, the game looks every 30 seconds and says once for each match: "ANNA IS PLAYING: JOIN GAME / JOIN FRIEND".
- `met` holds the last 50 players the game reported from matches, without friends and blocked players: the source for adding a friend.
- The console's messages are not there. The game used them only to ask for a friendship; it never sent an invitation to a match with them.

What blocking somebody does:

- The two are no friends any more in this file, and neither sees whether the other is online or in which match, even if the other keeps the friendship.
- The server does not pass on the blocked player's messages in the lobby (requests of the game's own, such as for clans).
- It does **not** keep the blocked player out of a match: the match server does not know who has blocked whom. The host of the server can remove or ban a player.

This needs a server with the changes for it (`Killzone2/Friends.cs`): as it is, MultiServer3 takes the block list for the friend list.

## The server
Tried with [MultiServer3](https://github.com/GitHubProUser67/MultiServer3) (commit eec8fdc, 14 December 2026) on the same PC. As it is, it does not get
two players into a match. It needed these changes. They are not in this repository but in the server's source, `K2XPC-MP-server-…-source.zip` on the release page:

- App id 20404 (Killzone 2) in the lists of supported games, with the address of its menus. The test tickets need no change: this version is built without the
  check of PSN signatures (`DISABLE_PSN_XI5_VERIFICATION`).
- An answer to `MediusSetGameListSortRequest`; the game waits for it.
- The match browser's filters applied, field on the left (see above). For this game they were stored and ignored.
- The party's world made on the same connection to the match server that players are later sent to, and kept when its creator joins it.
- The host's reports about the party used for the party while the host is also in the match.
- A player found by session key *and* world, because they are in the party and the match at once, and removed from one without being lost in the other.
- The notification flag assumed for this game (see above).
- Only for an RPCN server of one's own: its public key in `XI5Ticket.cs`, in place of the public server's. The test with accounts was done so.
- The menus' pages reached at `/KILLZONEPS3_SVML/`, `Sync_Profiles.jsp` as a page that closes itself, and GET requests without a body accepted.

And these settings. With the defaults the game stays at "LOGGING IN...":

- `static/svo.json`: `https_bypass` false and `certificate_hashing_algorithm` `SHA1`. Each was tried without the other; both are needed.
- `static/MultiServerLibrary.json` of both servers: the address given to the players (`fallback_server_ip`), with `enable_server_ip_auto_negotiation` and
  `use_public_ip` false.
- Only for a server in a container on the same PC: `NATIp` in `static/medius.json` must be a name that has no IPv6 address. With 127.0.0.1 the server finds
  `::1` first and the game is told 0.0.0.1.

## What the rest of the port had to learn
These three also apply with online play off:

- `cellAudioPortOpen` takes attribute 1, the headset's port: the voices are mixed into the one output.
- `cellAudioSetPortLevel` takes levels above 1: the voice library asks for 3.5 and ends the match (network error 9031) when that is refused.
- `ppu_thread_join` returns ESRCH for a thread that was joined before, and for a detached one that has ended. The voice library joins until it gets that.

## Tests
`services_tests <EBOOT.elf> <empty folder> net` checks the sockets, the name service and the ticket within its own process. It runs only by name, and so do `rpcn` and `strangers`. `servers` checks the list of servers and what may be in an entry, `tunnel` the encrypted connection, `entry` the typing in the launcher. `strangers` sends datagrams from 127.0.0.2 and checks that the game never sees them. `invite` checks invitations (also 6000 damaged ones), the saved accounts, the host's files and the tickets. `net_settings` checks the settings file and the certificates. `friends` checks the list of friends, also with damaged files.
`tunnel` checks the sealed packets by itself; with `KZ_TEST_TUNNEL="<address> <key>[:port] <server folder>"` also a gateway that has `tools/net/echo.py` behind it: who gets in, and that a ban ends what is open. It writes to that folder's lists.
`rpcn` checks the sign-in and needs an RPCN server with a test account: `KZ_TEST_RPCN="host user password"`. `KZ_NET_BUSY=1` makes the game find its ports in use.

## Missing
- The consent of the people who run public servers, and a try with one (see "Sign-in").
- The changes to the server, published where its players can use them.
- A try with players on two PCs, in two homes.
- Voice, messages other than invitations to clans, clan matches, and text chat in a match.
- Statistics are there, but each server has its own: points and rank do not go along to another one. Those of the campaign are not sent anywhere.
