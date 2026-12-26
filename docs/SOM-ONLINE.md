# Playing together

START, **Net**. One hosts, one joins as player 2. The host's machine plays the
game; its finished picture and sound go to the guest, the guest's pad comes back.

Why the picture and not two games in step: classes, camera, light, panels and the
people's lives are the core's own memory, not part of a save state. Two copies
would drift apart, and a state sent across would miss half of what is drawn. The
picture is always right, the guest's own save is never touched, and no game data
is exchanged.

| File | What |
| --- | --- |
| `src/som_online_codec.h` | picture (8x8 blocks against the last one, moved with the camera) and sound (IMA ADPCM) |
| `src/som_online_link.h` | the TCP connection: direct, through FlXtR's Tailscale, or through a relay; never waits |
| `src/som_online_menu.h`, `src/som_online_play.h` | the Net page, and the game's side of it |
| `tools/som_relay.py`, `deploy/som-relay/` | the relay, and its Kubernetes setup |

## Ways

- **Direct**, TCP port 43935. A host takes calls only from the home network,
  Tailscale (100.64.0.0/10) and its own machine, and only while hosting.
- **Tailscale.** On the Steam Link, *Tailscale* on the page asks FlXtR to download
  and start its own (`docs/TAILSCALE.md`) and shows the sign-in code. That one lives
  in user space: calls out go through its SOCKS door, calls in arrive locally. On a
  PC the official app is used, as everywhere in FlXtR. FlXtR's built-in Tailscale on
  Android cannot carry this yet; there the official app or the server is the way.
- **Server.** Both call the relay; the host gets six letters. It passes bytes on,
  looks at none and stores nothing. The line to it is **not encrypted**: whoever
  runs it, or sits on the way, could watch the game. Reached over Tailscale it is.

A build of one's own can fill the server in: put `ADDRESS:PORT` into
`build/som-server.txt` (not in git) before `scripts/build-som-core.sh`. Such a
package says `private_server=yes` and `scripts/publish-som-core.py` refuses it.

## The relay

    python3 tools/som_relay.py --port 43936
    kubectl kustomize --load-restrictor LoadRestrictionsNone deploy/som-relay | kubectl apply -f -

In Kubernetes it listens on port 30936 of the node, without rights, with a
read-only disk and at most 192 MB.

## Numbers (PC, headless, 512x224)

About 6 KB a picture at 60 a second and 32 KB/s of sound: roughly 400 KB/s, and
0.2 to 0.5 ms of work a picture. The Steam Link sends every second picture. **Its
cost there is not measured yet**, nor is a line between two homes.

## Checks

`make test-som-online` (codec, hostile input, connection, real relay),
`tests/som_relay_test.py`, scenarios `act_net*`, and two whole games:
`tools/som_headless/online_pair.py --rom ROM --states DIR --out DIR`.
