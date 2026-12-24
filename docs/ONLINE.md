# Online play (experimental, off by default)

The game brings its own online client: Sony's Medius for lobbies and matches, and web-like menu pages (SVO). What it needs from the console is small:
sockets, "the network is up" and a signed-in identity. `runtime/src/net.cpp` has these. Without the environment variable `KZ_NET` nothing of it is
used and `offline.cpp` answers as before (SERVICES.md, "Offline").

Tried on 23 December 2026: two copies on one PC in one Warzone match on Pyrrhus Rise, both at 60 fps, with the same clock; one picked up the
propaganda speaker, and the other saw its marker turn red and move with the carrier. Not tried: two PCs, more than two players, one player hitting
another, a match to its end.

**It is not ready for players.** It works against a test server on the local network and refuses every other one.

## Settings
`KZ_NET=C:\test\net.cfg` names a file with one `name = value` a line:

| Name | What |
|---|---|
| `server` | IPv4 address on the local network. The names of the closed servers lead there |
| `name`, `region` | online name (3 to 16 characters) and country of the account |
| `ca` | root certificate (DER, X.509, RSA with SHA-1, at most 958 bytes) the menus' https server is checked against. The game trusts one root only, of the closed servers; this takes its place in memory, the check stays |
| `key` | 96 bytes (P-256: x, y, d) to sign the test tickets with, for a server that has the public half |
| `log` | 1: one line in the log for every call |

## The way into a match
Ports are the server's: universe 10071, sign-in 10075, lobby 10078, matches 10073 (TCP) and 50000 up (UDP), address check 10070 (UDP), menus 10060
(http) and 10061 (https).

- A guest joins the **party** of the match first and the match after it. The host must be told of the guest there: the game asks for notices with
  0x21 in its connect message, without the 8 that servers know.
- `Sync_Profiles.jsp` is opened as a popup on entering a match, which goes on when the page closes itself.
- The match browser filters with "field 5 greater than 0", the field on the left.
- `game/tempgame.jsp` belongs to the statistics. Without it the game offers to play without them.

## The server
Tried with [MultiServer3](https://github.com/GitHubProUser67/MultiServer3) (commit eec8fdc, 14 December 2026) on the same PC. As it is, it does not get
two players into a match. It needed these changes, which are not in this repository:

- App id 20404 (Killzone 2) in the lists of supported games, and the public half of the test key for tickets signed by "TEST".
- An answer to `MediusSetGameListSortRequest`; the game waits for it.
- The match browser's filter compared the other way round (see above).
- The party's world made on the same connection to the match server that players are later sent to.
- A player found by session key *and* world, because they are in the party and the match at once, and removed from one without being lost in the other.
- The notification flag assumed for this game (see above).
- `Sync_Profiles.jsp`, a page that closes itself, and GET requests without a body accepted.

## What the rest of the port had to learn
These three also apply without `KZ_NET`:

- `cellAudioPortOpen` takes attribute 1, the headset's port: the voices are mixed into the one output.
- `cellAudioSetPortLevel` takes levels above 1: the voice library asks for 3.5 and ends the match (network error 9031) when that is refused.
- `ppu_thread_join` returns ESRCH for a thread that was joined before, and for a detached one that has ended. The voice library joins until it gets that.

## Tests
`services_tests <EBOOT.elf> <empty folder> net` checks the sockets, the name service and the ticket within its own process. It runs only by name.

## Missing
- A real sign-in. The tickets are made here and signed with a tester's key or not at all; a public server refuses them, and `net.cpp` does not send
  them outside the local network. RPCN would be the way, and the people who run a server have to agree first.
- Microphone, friends, messages, clans.
