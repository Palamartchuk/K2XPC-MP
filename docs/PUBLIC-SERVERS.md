# The list of public servers

[online/server.txt](../online/server.txt) names the servers that every player of K2XPC-MP finds without a link. The program reads it at each start and every ten minutes, asks each server what is open there, and shows the matches of all of them in one list. Nobody has to choose a server.

A server does not have to be here. ANYBODY in the launcher gives you a link for everybody, and those who open it have your server on their own list ([HOSTING.md](HOSTING.md)).

## How a server gets in
Open an [issue](https://github.com/Palamartchuk/K2XPC-MP/issues) with the link of the server (the one for everybody, not an invitation). It is added by hand, if all of this is true:

1. It is open to everybody and costs nothing.
2. It has been up for a week, day and night, and somebody answers when it is not.
3. It runs the server of the newest K2XPC-MP version, or gets it within a week. Its changes, if there are any, are public.
4. Its name is its own. It does not look like the name of another server, of this project, or of a company. It says what language or region it is for, if it is for one.
5. What it says is true: how many play there, which matches are open, who may join.
6. It gives nobody's address, name or statistics to others, and it asks players for nothing: no money, no account elsewhere, no e-mail address.
7. Its rules are in its settings, so that players see them before they enter. Cheating is not allowed, and hate against people is not either.

There is room for 16. When it is full, servers that people use stay.

## How a server gets out
On request, or when one of the points above is no longer true. A server that has not answered for two weeks is taken out and can come back. For something that harms players it is taken out at once and without asking.

The line is removed from the file. Copies of K2XPC-MP that are running stop showing the server within about ten minutes, others at their next start. Players who put it on their own list keep it.

## The file
One link on each line, the most important first. Lines with `#` in front are for people. After a link there can be words, in any order; one that a version does not know is passed over. `main` marks the server of this project; the launcher and the game show it as the main server. A server cannot say that of itself.

## What K2XPC-MP does by itself
A server can say what it likes about itself, and no program can check how many people are really there. So:

- The link contains the fingerprint of the server's key. Another server at the same address gets no answer from K2XPC-MP.
- Two servers with one name: the second one is shown with the first four digits of its code, `Name #1a2b`. The main server always keeps its name.
- Numbers no such server can have are not shown and do not count for the order. A match with more players than room is shown as full, and full ones stand last.
- A name, a match or a rule with characters that would change the page around it is not shown.
- The delay is measured by the player's own copy.
- A player can leave a server out: ONLINE, choose it, HIDE. Its matches are gone from the list, and the game does not go there.
- Each server gets its own name for the player and its own statistics. It never gets the player's key, and it is not told of the other servers. It does see the player's internet address, as any server does.

What is left is trust in whoever runs it. That is why the list is short and made by hand.
