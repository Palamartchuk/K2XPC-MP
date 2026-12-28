# Hosting a server

Two ways. Both give you a link; whoever opens it is on your server.

| | On your PC | On a Linux machine |
|---|---|---|
| Runs | while you play | always |
| Get | nothing more: it is in [K2XPC-MP](https://github.com/Palamartchuk/K2XPC-MP/releases/tag/v0.1.3) | `K2XPC-MP-server-linux-x64-….tar.gz` from [the same page](https://github.com/Palamartchuk/K2XPC-MP/releases/tag/v0.1.2) |

Nobody outside the project has tested its security. Invite people you trust, and use no machine with something important on it. You see the players' internet addresses, names and match passwords; they see your address.

## On your PC
1. In the launcher: **ONLINE**, **HOST ON THIS PC**, **HOST HERE**.
2. **WHO CAN JOIN**, **PLAYERS I INVITE**, then the address your friends use to reach your PC: in your home the one it suggests; over the internet your public address.
3. **INVITE**, **MAKE THE LINK**. The link is copied: paste it into a message.
4. Go **BACK** until you see **PLAY**, and press it. The server stops when you close the game.

## On Linux
Any 64-bit Intel or AMD machine with systemd, 1 GB of memory and root. Tried on Ubuntu 22.04 and Fedora 45.

```
tar xzf K2XPC-MP-server-linux-x64-*.tar.gz
sudo bash K2XPC-MP-server-linux-x64-*/install.sh
```

It asks for a name, the address and who may enter, and ends with the link. After that: `k2mp status`, `k2mp invite 4 30` (a link for 4 players, 30 days), `k2mp ban NAME`, `k2mp help`.

**From your Windows PC:** the folder `panel` in that file has a window with buttons for the same: who plays, kick, ban, notices, backup, update, and a warning when something is wrong. Copy the folder to your PC and start `panel.cmd`. It uses SSH with your key and opens no port.

![The panel, here with made-up players](../assets/server-panel.png)

## So that others reach you
- **Port 10443, TCP and UDP**, is all it needs. For players outside your home, pass it on to the server in your router ("port forwarding" or "virtual server"; [how, by router](https://portforward.com/router.htm)). At a hosting company, open it in the control panel.
- **Windows** may ask whether SVO.exe may use the network. Without a yes nobody else gets in.
- **Your address changes?** A name from a dynamic DNS service avoids new links.
- **Nobody gets in, though the port is open?** Compare the WAN address on your router's page with [your public one](https://ifconfig.me). If they differ, your provider shares one address among customers, and nobody can reach you from outside.

K2XPC-MP changes neither Windows' firewall nor your router. Undo both when you stop hosting.

## A server for everybody
**WHO CAN JOIN**, **ANYBODY** (Linux: `k2mp open`) makes one link for all, which you can post anywhere.

The servers in [online/server.txt](../online/server.txt) are there for every player without a link: the launcher offers one to new players, and JOIN GAME shows the matches of all of them, whichever server the player is on. For that anybody can ask a server that is open to everybody for its matches and how many play there; one for invited players tells its matches only to them. If you run one that stays up, it can be on the list too: [PUBLIC-SERVERS.md](PUBLIC-SERVERS.md) says how. Players see OWN RANKS beside it: its points count on it alone, and what they have elsewhere stays there.
