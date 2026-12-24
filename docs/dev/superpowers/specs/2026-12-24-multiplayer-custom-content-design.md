# Multiplayer with custom content (design, 2026-12-24)

## Intent

The user wants to race Racing 8 DX players and other players (Eden, a console) together without anything breaking. They also
want every custom thing to work wherever it can: custom tracks, characters and karts between Racing 8 DX players, and CTGP DX
with real CTGP DX players.

## Goals

1. **Anyone can join.** A Racing 8 DX player with any mods can play with a vanilla player (Eden, console):
   - Their own custom character and kart show on their own screen.
   - Everyone else sees the character and kart it is based on (that is what the network already carries).
   - More than CTGP tracks are hidden for everyone while a non-Racing 8 DX player is in the room.
2. **CTGP DX works with real CTGP DX players.** Same matchmaking pool (`CTGPDelux010101`), course ids above 127 sent in full,
   and the same CTGP tracks.
3. **Between Racing 8 DX players, everything carries over.** Custom tracks, characters and karts all appear for everyone.
   - Whatever a player is missing is sent in the background during character and kart select.
   - The course vote only offers tracks every player has, so the vote can never stall on a missing track.

## Non-goals

- Sending CTGP DX itself (4.5 GB). CTGP tracks need every player to have CTGP DX.
- Nintendo's own online servers.

## Anti-goals

- Anything that can desync a race or freeze a lobby.
- Anything that changes what vanilla players or consoles receive.

## Known risk (checked first)

Real CTGP DX only runs on game version 3.0.3; Racing 8 DX runs 4.0.1 (and 3.0.4). The local-wireless protocol checks the game id
and a local-communication version, and the game may also refuse other versions in its own session data.

- If 3.0.3 and 4.0.1 refuse each other, CTGP-mode Racing 8 DX could announce itself as 3.0.3. That only works if the race
  messages themselves are the same between versions, which is unknown.
- The user is told the result before any of that is built.

## Approach (chosen)

- **Recognising Racing 8 DX players.**
  - On joining, each Racing 8 DX copy sends a short hello over a private side channel. The hello carries its version and a list
    of its custom content by content hash (tracks, characters, karts).
  - A player that sends no hello within a few seconds counts as non-Racing 8 DX.
- **One side channel for both kinds of play.**
  - **LAN Play:** a TCP connection to the peer's real address.
  - **Wireless Play over a room:** our own packets to the peer's virtual address, which the room passes on without reading them
    (this works whoever hosts the room). Chunks of 32 KB, with acknowledgements and resend.
- **Received content.**
  - Kept in a cache keyed by hash, so the second session needs no transfer. Capped at 2 GB, oldest first out.
  - Used only for that session. It is not added to the player's own library or lists.
- **Choices on screen.**
  - The engine already serves custom files per racer (the character and kart slot code).
  - A remote Racing 8 DX player's custom pick arrives as a slot hash next to the base id the game sends. Their racer is then
    served from the cache.

## Rejected

- **Sending a track after the vote picks it:** delays every race start.
- **Only offering tracks everyone already has, with no sending:** simple, but the user asked for streaming.
- **The room server's own packet types:** Eden's or suyu's room server could drop them.

## Order

1. Fix the vote freeze. Both copies froze at "Waiting for everyone to suggest a course" in LAN Play with the same custom track
   (run lanc1); a baseline vote of a normal track is still to run.
2. Check 3.0.3 against 4.0.1: Eden with real CTGP DX against Racing 8 DX.
3. Eden vanilla (4.0.1) against Racing 8 DX: custom character, kart and tracks behave as in goal 1.
4. Hello and side channel; hide custom tracks with non-Racing 8 DX players.
5. Content transfer, and per-racer serving of remote players' picks.
6. Verify every case in LAN Play and over a room:
   - Racing 8 DX against Racing 8 DX, with and without the content;
   - Racing 8 DX against Eden vanilla;
   - Racing 8 DX against Eden with real CTGP DX.

## Test setup

- Two Racing 8 DX copies on one PC, each in its own network namespace (`local/exp/lanrun2.sh`).
- Eden: `eden-cli -g <game> -m nick:@address:port` for rooms; inside a namespace for LAN Play.
  - A virtual controller drives Eden (`local/exp/vpad.py`); Racing 8 DX ignores that controller.
  - The user allowed installing the game, its updates and mods into Eden.
