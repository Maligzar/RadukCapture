# RadukCapture: public live view specification

Written 2026-12-26 against `master` `17199e4`. A spec only: it changes no
code, creates no cloud resources, and queues nothing. Nothing here becomes
work until the owner gives it a row in
[Next, in order](ROADMAP-Next.md#next-in-order).

The owner's words, 2026-12-26:

> "I came across a project that has this view live whenever this person is
> imaging. [...] I want to do something similar with RadukCapture."

> "Whatever I do cannot cause any flags that anti-cheat software or
> corporate security for my work at home would be impacted."

> "I have a google cloud account setup so lets use that for the cloud
> server"

> "Write the spec first"

> "this will integrate with our Public Observatory backlog item"

So this document specifies a **public live view**: anyone with the link,
anywhere, can watch what the telescope is imaging while the owner shares
it, and look at past nights when nothing is live. It is built as part of the
Public Observatory ([PRD section 11](PRD.md#11-the-public-observatory)), as
a fourth audience surface beside the wall, the presenter strip and the LAN
guest viewer, reading the same seams
([architecture plan section 6](ARCHITECTURE-PLAN.md#6-the-public-observatory-in-the-architecture)).

**Decisions taken, 2026-12-26.** The owner answered three of the open
decisions the same day: "LV-1 yes change to remote viewers. Yes limit the
spend to $15 a month. Yes LV-9 stills only.", then "GIFS are fine. I just
mean it is OK not to have video". So the PRD is amended in the
same change as this spec (PO-17, NF-3, section 13, OD-5, and PO-19 to
PO-27), the Cloud Run spend cap is $15 a month, and past nights show stills the
owner marks public and his GIFs, with no video. Later that morning he named
the public address, "RAdukCapture would be the domain" and "Use
Cloudflare", and registered `radukcapture.com` there (LV-12). He then set
the site's shape: "RadukCapture will be maintained as the home landing page
for the site. Anything we add... Software details, Gallery, live, all are
sub pages", and confirmed paths: "yes that is much better. Paths are
right." So it is one site, `radukcapture.com/live`, `/gallery` and
`/software`, with `live.radukcapture.com` (the address he named first) kept
as a short redirect to `/live` (section 7.5). What has been
set up in his Google Cloud so far is in
[section 4.6](#46-what-exists-in-google-cloud-and-what-to-check-before-the-first-deploy).
His last word that day set how the app is configured: "the configurations
will reside under preferences. The default will be off. It must be
configured. Once configured it saves and only saves local just like any
other secret" (section 7.7, PO-27, LV-7). The other decisions stay open
([section 13](#13-open-decisions)).

## How this document relates to the others

| Document | Says | Does not say |
|---|---|---|
| [`PRD.md`](PRD.md) | The Public Observatory's requirements (PO-1 to PO-18) and principles (PX1 to PX7) | Anything reachable from the internet; PO-17 and NF-3 keep guests on the LAN today |
| [`ARCHITECTURE-PLAN.md`](ARCHITECTURE-PLAN.md) | The presented-image bus (A2.1), the night-state snapshot (A2.2), the guest listener (A2.6) | A cloud relay |
| [`BACKLOG.md`](BACKLOG.md) | Phase 2, Public Observatory 1, ranks 2.1 to 2.18 | The items below, which are proposed here as Candidates |
| [`UI-UX-Spec.md`](UI-UX-Spec.md) | The guest viewer page (8.6), the caption table (8.4), the presenter strip (8.5) | The remote viewer's differences from the guest page |
| **This spec** | The public live view: the publisher on StarMachine, the relay on Google Cloud, the viewer page, privacy, failure modes, cost, phases and open decisions | Status, or what is queued |

**Claim labels.** Unlabelled statements about the code were checked against
`master` `17199e4`. *(checked 2026-12-26)* marks a Google Cloud figure read
from Google's own pages on that date; prices change, so each is re-read
before the setup step. *(recalled)* marks something remembered and not
re-read. *(inferred)* marks this document's reasoning. *(proposed)* marks a
design or number the owner has not set.

---

## 1. The short version

- **StarMachine publishes; it never serves.** A publisher thread on
  StarMachine sends one capped stream of small JPEGs and a caption out over
  HTTPS. Nothing connects in to StarMachine: no open port, no UPnP, no
  peer-to-peer, no tunnel.
- **A relay on the owner's Google Cloud fans out.** One Cloud Run instance
  holds the newest frame and pushes it to every viewer over a WebSocket.
  StarMachine's upload is the same whether nobody watches or a hundred do.
- **Viewers see the operator's own image, labelled.** A downscaled live
  preview about once a second, and the latest stacked or best frame every
  15 s *(proposed)*, crossfaded, with deep zoom on the stacked frame. Every
  image carries its provenance (PX1): LIVE, LIVE STACK (n) or CAPTURED, in
  the viewer's own local time.
- **SHARE is off by default**, every time the app starts. When it is off,
  or StarMachine is asleep, the page says "Nothing live right now" and shows
  past nights.
- **Nothing private leaves StarMachine.** Captions are built from a fixed
  list of fields, not filtered from free text. No site coordinates, no
  altitude or azimuth (which with the time give the site away), no host
  name, no paths, no metadata in any image.
- **StarMachine holds no Google credential.** It holds one random publish
  token that can do exactly one thing: put a frame into this relay.
- **A spend cap stops the bill, not the capture.** The relay sits in its
  own Google Cloud project with a Cloud Run spend cap budget. If the cap is
  reached the page goes down; the night's recording is untouched.
- **The first slice lands after backlog 1.11**, on today's preview
  streamer. The full version, with the operator's stretch and the live
  stack, lands after phase 2's seams (2.1, 2.2, 2.3).

---

## 2. What we know about the example, and what we don't

The owner's example is a public page for a Seestar S30 Pro. What its author
says in the Cloud Nights thread *(checked 2026-12-26, read from the post)*:

- they use seestar_alp to talk to the scope;
- they run a home server with their own web app on it;
- viewers can watch live when the scope is out and sharing is turned on;
- the page shows "Nothing live right now" when the scope is off or it is
  cloudy, and past sessions stay viewable on the same page.

The post does not say how frames travel (WebSocket, HLS, polling or
stills), how often they update, or how the page is hosted. The page itself
returns only its title and metadata to a fetch from here, so its scripts
could not be read. Anything said about its smoothness beyond that is a
guess and is not used as a requirement.

What this spec takes from it: the sharing switch, the "Nothing live" state,
and past nights on the same page. What it does differently: the frames go
through a cloud relay rather than straight from a home server, for the
reasons in section 4.

---

## 3. Where it sits in the Public Observatory

### 3.1 A fourth surface

The PRD's Public Observatory has three surfaces: the audience wall, the
presenter strip and LAN guest viewers. This spec adds a fourth:

| Surface | Who | Where | Built on |
|---|---|---|---|
| Audience wall | Visitors at the telescope | StarMachine's screens | Presented image, snapshot (A2.1, A2.2, A2.3) |
| Presenter strip | The operator | Operator Studio | Command table roles (A2.4) |
| Guest viewer | Visitors' phones at the telescope | LAN, port 8766 *(proposed in A2.6)* | Presented image, snapshot, guest listener |
| **Remote viewer** *(new)* | Anyone with the link | The internet, through the relay | Presented image, snapshot, **the live publisher** |

The remote viewer page is the guest viewer page (UI spec 8.6) with a short
list of differences (section 7.2), so there is one page design, one caption
table and one provenance rule for both.

### 3.2 SHARE is not PUBLIC

The Public Observatory's `PUBLIC` switch turns on the wall, the strip and
the LAN listener for a public night. `SHARE` turns on the publisher. They are
independent *(proposed)*:

- A solo imaging night can be shared online with the Public Observatory
  off. This is the owner's example: live whenever he is imaging.
- A public night at a star party can run with SHARE off, for a site with no
  signal (PX7) or when the owner does not want it online.
- Both can be on. Both read the same presented image, so neither costs the
  other anything.

### 3.3 Where the PRD has to change

Five lines in the PRD kept every audience on the LAN or offline. The owner
answered [LV-1](#13-open-decisions) yes on 2026-12-26, so the PRD carries
these changes from the same pull request as this spec.

| PRD line | Before | With the remote viewer (in the PRD now) |
|---|---|---|
| PO-17 | "No visitor data stored, and guest access limited to the local network" | Unchanged for LAN guests. A new PO-19 covers remote viewers: read-only, through the relay only, nothing about them kept |
| NF-3 | "... no internet origin accepted" | Unchanged and still true: StarMachine accepts no connection from anywhere. Add: "the one outbound path to the internet is the live publisher, off by default" |
| D7, PX7 | Offline always works; nothing online is required | Unchanged. The remote viewer is optional; with SHARE off or no internet, nothing else changes |
| Section 13 | Out of scope: "A required community gallery or any cloud service" | Still out of scope as *required*. The relay is optional and owner-run |
| OD-5 | How a guest takes images home is deferred | Past nights on a public page are a take-home route, since a browser can save any image it shows. Settled for remote viewers by [LV-9](#13-open-decisions): stills the owner marks public and his GIFs, no video. OD-5 stays deferred for LAN guests |

### 3.4 How it relates to AD-1 and the other architecture decisions

**AD-1 is answered.** The backlog records the owner's word of 2026-12-25,
"AD-1 is fine", which takes the plan's pick (a): `AppShell` and mechanical
moves, one block per PR (backlog 1.10, then 1.11). The architecture plan's
own table in section 9 still shows AD-1 with no answer; that is a stale
line in that document, to fix in its next docs PR, and nothing here waits
on it.

What depends on AD-1's path:

- **The publisher's wiring.** It is fed from the preview streamer today and
  from the presented-image bus later. Both of those blocks are in `RunApp`
  until 1.11 moves them to their own files (`app/wiring/...`). Building the
  publisher before 1.11 would wire it into code that is about to move, so
  phase LV1 waits for 1.11 (the preview streamer's block at least).
- **The full image.** Phase LV2 reads `PresentedImageBus` and `NightState`,
  which are stage 2 (backlog 2.1 and 2.2) and land in the files stage 1
  makes.

What does not depend on AD-1: the relay, the viewer page, the setup script
and their tests. They are outside the C++ app and can be built and tested in
the cloud without StarMachine (section 11, LV1a).

The other decisions:

- **AD-2** (a separate read-only guest listener) is the same principle this
  spec applies to the internet: a surface with no command code cannot be
  talked into a command. The remote viewer does not use the guest listener
  and does not wait on AD-2.
- **AD-6** (the QR encoder) is not needed: there is no QR code for the
  remote page *(proposed; a QR to the public URL on the wall is a later
  nicety)*.
- **AD-7** (the layer check, answered "on"): the publisher sits in `net/`
  (a surface) and reads `core/` and `app/`, which is downward; the SHARE
  state lives with the Public Observatory's service in `app/observatory/`.
  No new upward include.

---

## 4. Architecture

```
 StarMachine (home LAN)                         Google Cloud (owner's project, its own)
 ┌───────────────────────────────┐              ┌───────────────────────────────────────┐
 │ capture thread ── ring ── ... │              │ Cloud Run "live-relay", max 1 instance │
 │            (untouched)        │   HTTPS POST │  POST /publish  (token)  ◀────────────┼── StarMachine only
 │ GUI thread: presented image   │ ───────────▶ │  newest frame + caption in memory      │
 │   (A2.1) or preview JPEG (LV1)│  1 stream,   │  GET  /            viewer page (static) │
 │        │                      │  capped      │  GET  /status.json "live" or "nothing" │
 │        ▼                      │              │  WS   /watch       push to viewers     │──▶ viewers
 │ publisher thread (net/)       │              │                                        │
 │  newest-wins, rate+byte cap   │              │ Cloud Storage bucket "live-images"     │
 │  caption from a field list    │              │  stacked frames, past nights           │──▶ viewers
 │  reads only the status code   │              │  (written by the relay's own account)  │
 └───────────────────────────────┘              └───────────────────────────────────────┘
        no inbound connection, no open port, no UPnP, no peer-to-peer
```

### 4.1 Why a relay, and why in the cloud

A server at home (the example's way, or a tunnel to StarMachine) sends one
copy of the stream per viewer over the home upload: ten viewers cost ten
times the bandwidth, on a network the owner describes as busy with gaming,
HD video and work VPNs. A relay in the cloud takes one stream from
StarMachine and makes the copies itself, so the home upload is fixed by
StarMachine's cap and no viewer can raise it *(inferred)*.

### 4.2 Why Cloud Run, as one instance

| | Cloud Run, one instance *(pick)* | e2-micro VM | A bucket only, polled |
|---|---|---|---|
| Push to viewers | WebSocket, up to 1,000 connections per instance *(checked 2026-12-26)* | Any | No: viewers poll |
| Live preview rate | Any | Any | About 1 Hz at most: Cloud Storage allows one write a second to the same object name *(checked 2026-12-26)* |
| Upkeep | None: Google patches it | An OS to patch and watch | None |
| Cost when nobody watches | Close to nothing once the instance scales to zero *(inferred from the billing rules in 9.1)* | The VM runs all month; one e2-micro is in the free tier in us-west1, us-central1 or us-east1 *(checked 2026-12-26)* | Storage only |
| Internet egress free tier | 1 GiB a month in North America *(checked 2026-12-26)* | 1 GB a month *(checked 2026-12-26)* | 100 GB a month in North America *(checked 2026-12-26)* |
| Spend cap budget available | Yes, Cloud Run is one of the covered services *(checked 2026-12-26)* | No | No |

**One instance, on purpose.** Cloud Run instances share nothing; Google's
own guidance is to sync through Redis or Firestore when there is more than
one *(checked 2026-12-26)*. With `max-instances = 1`, the publisher and every
viewer land on the same instance and the newest frame is just a variable in
memory. It also bounds the cost. One instance takes up to 1,000 connections,
far more than the viewer cap this spec sets (section 6.4).

**The bucket still earns its place** for the large, slow images: the
stacked frame every 15 s and past nights. They are written well under the
one-write-a-second limit, and Cloud Storage's 100 GB of free North American
egress is a hundred times Cloud Run's *(checked 2026-12-26)*. The live
preview, small and frequent, goes through the relay's WebSocket.

### 4.3 The publisher (on StarMachine)

A new class in `net/` *(proposed name `LivePublisher`)*, built like
`PreviewStreamer`: one thread, one pending slot, newest wins.

- **Source.** LV1: the JPEG `PreviewStreamer` already encodes for Browser
  mode, taken from its sink (one more consumer of a finished JPEG, no second
  encode). LV2 onward: its own consumer of `PresentedImageBus`, downscaled
  and encoded on the publisher's thread, so viewers see the operator's
  stretch and the live stack.
- **Transport.** One HTTPS `POST /publish` per frame through WinHTTP, the
  API `LeobenClient.h` already uses, with the publish token in a header. A
  short request each time, so there is no long-lived connection to keep, and
  nothing to reconnect at Cloud Run's 60-minute limit
  ([LV-4](#13-open-decisions)).
- **It reads nothing back but the status code** *(proposed)*. The relay
  cannot send StarMachine a command, because the publisher has no code that
  would act on one (PX3). The only reaction is to a code: 2xx continues, 429
  slows down, anything else backs off.
- **Rate and size caps.** Preview: 1 frame a second, 960 px wide, JPEG
  quality 0.8 *(proposed)*. Stacked frame: one every 15 s at up to 1920 px
  *(proposed)*. A byte budget over every 10 s *(proposed: 2 Mbit/s average,
  owner-settable)*: past it, the next preview frame is skipped. Nothing ever
  queues: a slow uplink costs preview frames, never camera frames.
- **Off the capture path.** Not a frame tap, not in the frame sink, not on
  the capture thread (architecture section 3's rule). Its cost to the GUI
  thread is one handoff of a finished image.
- **Off when SHARE is off.** The thread does not run and the bus has no
  consumer registered for it, so the cost is one branch, as phase 89's share
  view costs today.
- **Counts, for Operator Studio:** frames sent, skipped, bytes a second,
  last success, viewers (from a response header the relay sets, read as a
  number and nothing else).

### 4.4 The relay (on Google Cloud)

- **Service.** Cloud Run, `max-instances = 1`, `min-instances = 0`,
  concurrency 1,000, request timeout 3,600 s (the WebSocket ceiling)
  *(checked 2026-12-26)*, HTTP/2 end-to-end off (WebSockets need it off)
  *(checked 2026-12-26)*. Region us-west1 *(proposed; nearest to Arizona of
  the free-tier regions)*.
- **Endpoints, a fixed list:**
  - `POST /publish`: token required, compared in constant time. Body is one
    JPEG up to 512 KB and one caption JSON up to 2 KB *(proposed caps)*.
    The relay decodes the JPEG's header and refuses anything that is not a
    baseline JPEG within the size limits, re-encodes nothing, and stores the
    bytes as the newest frame. A stacked frame is also written to the bucket.
  - `GET /`: the viewer page, from files built into the container. No path
    in a request reaches a file system.
  - `GET /status.json`: `live` or `nothing`, the target name, the time of
    the newest frame, the past nights index. Small and cacheable for a few
    seconds, so idle viewers cost almost nothing.
  - `WS /watch`: read-only push of the newest preview frame and caption. A
    viewer can send nothing; anything received closes the socket.
- **Live or nothing.** "Live" while a publish arrived in the last 15 s
  *(proposed)*. After that the page shows the last frame labelled CAPTURED
  with its time for 10 minutes *(proposed)*, then "Nothing live right now"
  and past nights.
- **Viewer cap** of 100 connections *(proposed, [LV-8](#13-open-decisions))*,
  with at most 3 per address *(proposed)*. Past the cap the page shows
  "Lots of people are watching; the newest still refreshes every 30 s" and
  polls `status.json` instead of holding a socket.
- **Idle viewers let the instance sleep.** When status says `nothing`, the
  page closes its socket and checks `status.json` every 60 s with jitter
  *(proposed)*. Otherwise an open tab on a cloudy night would keep the
  instance billed all night (an instance with an open WebSocket counts as
  active, *checked 2026-12-26*).
- **Runtime account.** Its own service account with two grants and no
  others: create objects in the one bucket, and read the one secret that
  holds the publish token. No project-wide role.

### 4.5 The bucket

- One bucket, its own, in the same region, uniform access.
- Public read on objects only, so a viewer can fetch an image by name; no
  listing *(proposed)*. The relay writes the index.
- Object names carry no paths from StarMachine: `stack/<utc>.jpg`,
  `nights/<date>/<n>.jpg`, `nights/<date>/<name>.gif` *(proposed)*.
- A lifecycle rule removes stacked frames older than 7 days *(proposed)*;
  past nights stay until the owner removes them.

### 4.6 What exists in Google Cloud, and what to check before the first deploy

**Set up by the owner, 2026-12-26** (his word in chat; not read from Google
Cloud by this spec): a project with the ID `radukcapture` under his
organization; the Cloud Run, Artifact Registry, Cloud Build and Secret
Manager APIs enabled; a Cloud Run spend cap budget and an alert budget (the
figures prepared in chat were a $14 spend cap on Cloud Run, a little under
the $15 he set because enforcement is not instant, and a $15 alerts-only
budget on the project). Firebase Hosting is on in the same project (site
ID `radukcapture`), serving a placeholder landing page at
`radukcapture.com`, deployed from Cloud Shell (7.5). Nothing for the live
view exists yet; no service, bucket or
secret.

**Check before the first deploy (LV1a's first step):**

- **The organization's sharing policy: checked, clear.** Viewers reach the
  relay unauthenticated, which means granting the invoker role to
  `allUsers`, and an organization that restricts sharing to its own domains
  (`iam.allowedPolicyMemberDomains`) refuses that grant. The owner ran the
  check in Cloud Shell on 2026-12-26; the effective policy on project
  `radukcapture` is `listPolicy: allValues: ALLOW`, so the grant is not
  blocked. The setup script still reads it first and stops with a plain
  message if it has changed since.
- **The spend cap's coverage.** Whether Cloud Run's internet egress counts
  toward the Cloud Run spend cap (section 9.1); read in the billing console.
- **No service account keys** anywhere: the relay's runtime account needs
  none, and StarMachine holds only the publish token (5.2). If the
  organization blocks key creation, nothing here is affected.

**The address.** The live page is `radukcapture.com/live`, a sub page of
the owner's landing page, with DNS at Cloudflare (the domain registered
there by the owner, 2026-12-26), and `live.radukcapture.com` redirects to
it (7.5). How the page and the stream reach the relay, *(checked
2026-12-26)* against Google's pages:

| Route | Fits | Does not fit |
|---|---|---|
| **Firebase Hosting** with a rewrite to the Cloud Run service *(the route suggested in chat)* | The page, `status.json` and past nights: low cost, a custom domain with its own certificate, static files beside the service | The viewer WebSocket: Firebase Hosting has "a 60-second request timeout", returning 504 past it, and its docs say nothing about WebSockets through a rewrite. A live socket would be cut every minute at best |
| Cloud Run domain mapping | A hostname straight onto the service, sockets included; us-west1 is a supported region | Google calls it Preview and "not recommended for production services", citing latency; certificates take up to 24 hours |
| Global external Application Load Balancer | Everything, Google's recommended route | A standing monthly charge for a hobby page *(recalled, not priced here)* |

**This spec's pick** *(proposed, [LV-13](#13-open-decisions))*: the page,
status and past nights through Firebase Hosting at `radukcapture.com/live`
(the same site as the landing page, 7.5); the viewer WebSocket straight to
the service's own `run.app` address, which the page opens and which accepts
only `https://radukcapture.com` as its origin. Viewers see one address in the browser; the socket's address is in
the page's script. A second hostname on domain mapping
(`stream.radukcapture.com`) is the fallback if the `run.app` address ever
has to stay hidden.

**Cloudflare and Google's certificates** *(checked 2026-12-26)*: Google
notes that some third-party CDNs block its certificate validation, and that
CAA records must allow `pki.goog` and `letsencrypt.org`. So the
records for `radukcapture.com` and `live` at Cloudflare are DNS only (not
proxied) *(proposed)*, and if
the domain carries CAA records they name both.

---

## 5. Security and the owner's machines

### 5.1 What the network sees

From the home network's side, StarMachine makes HTTPS requests on port 443
to a `run.app` address, about once a second while SHARE is on, as a browser
would. Nothing else changes *(inferred)*:

- No port opened on the router, no UPnP, no port forward, no NAT
  traversal, no peer-to-peer, no VPN, no tunnel client.
- Nothing installed or changed on Elminster, the gaming PCs or the work
  laptop. Nothing runs on them.
- No driver, service or browser extension on StarMachine; the publisher is
  a thread inside RadukCapture.

**Anti-cheat and work security** *(inferred, not checked against any
vendor's documentation)*: anti-cheat software watches processes on the PC
the game runs on, and corporate endpoint tools watch the work laptop and
its VPN. Neither inspects another machine's ordinary outbound HTTPS. The
things that do get noticed on a home network (open inbound ports, UPnP
mappings, peer-to-peer traffic) are exactly the things this design does not
do. The one real effect is shared upload: section 6.

### 5.2 Credentials

| Where | Holds | Can do | If it leaks |
|---|---|---|---|
| StarMachine | One publish token, 32 random bytes made by the setup script, pasted into PREFS and kept in Windows Credential Manager for the signed-in user on this machine only (7.7); never in `rig.ini`, a profile, `telemetry.db`, a log, a report bundle or the repo | Put a frame into this relay | Someone can show their own pictures on the page until the token is rotated. They cannot read anything, reach StarMachine, or touch Google Cloud |
| Secret Manager | The same token | Read by the relay's runtime account only | As above |
| The relay's runtime account | Two grants (4.4) | Write to one bucket, read one secret | Writes to that bucket |
| The owner's Google login | Everything | Setup and teardown | Out of scope here; his account's own protection |

**This changes what was suggested in chat.** The first sketch gave
StarMachine a Google service account that could only publish. A token
checked by the relay is narrower still: StarMachine then holds no Google
credential of any kind, and nothing it holds can call a Google API
([LV-5](#13-open-decisions)).

Rotating the token is one setup-script command that writes a new secret
version and prints the new token once; the owner pastes it into PREFS, and
the old token stops working at the relay's next restart *(proposed)*.

### 5.3 The relay as a target

- Viewer endpoints are read-only and fixed. There is no command channel
  anywhere in the system: the relay has none to StarMachine, and viewers
  have none to the relay.
- Request size caps, the viewer cap, per-address limits and the 60-minute
  socket ceiling bound what one client can hold.
- `POST /publish` and the WebSocket framing are fuzzed in CI from their
  first commit, as phase 154.1 does for the server's framing (PO-26 below).
- The spend cap (section 9.3) bounds what a flood can cost.

### 5.4 The emulator build

The emulator build can publish only to a test relay URL set by hand; the
production URL is refused in that build *(proposed, [LV-10](#13-open-decisions))*.
UI spec decision UD-6 already asks that simulated frames never pass as a
live sky; refusing to publish them is the simplest way to keep that online.

---

## 6. The owner's network

### 6.1 What it costs the upload

Today's Browser-mode JPEG is "tens of KB" at 1,280 px and quality 0.9 (the
comment in `PreviewFrame.h`). At 960 px and 0.8, once a second, this spec
assumes about 40 KB a frame *(inferred; measured in LV1's acceptance)*,
about 0.3 Mbit/s, plus a stacked frame of up to about 400 KB every 15 s,
about 0.2 Mbit/s. So roughly half a megabit a second on average, held under
the publisher's 2 Mbit/s budget whatever the image does.

### 6.2 Sharing the line with gaming, video and VPNs

- The byte budget is the first guard. It is set in the app and shown with
  the live figure beside SHARE.
- A router QoS rule that gives StarMachine's outbound traffic the lowest
  priority is the second *(proposed; the owner's router, the owner's
  setting; this spec does not touch it)*.
- **Pause with a word.** If a game or a call stutters, turning SHARE off
  stops all of it at once; the page says "Nothing live right now".

### 6.3 What happens when the upload is saturated

The publisher's request times out or returns slowly; the next preview frame
is skipped, not queued. After three slow sends in a row the publisher halves
the preview rate until sends are quick again *(proposed)*. Viewers see the
preview age grow ("8 s ago") and the stacked frame keep arriving. The capture
is never involved.

### 6.4 Why a viewer cap

The relay can hold 1,000 sockets, but each viewer is internet egress the
owner pays for (section 9). 100 viewers *(proposed)* is ample for a family,
a club or a forum thread, and bounds the worst hour to a known figure.

---

## 7. What viewers see

### 7.1 The page

The guest viewer of UI spec 8.6, as a public page:

```
┌──────────────────────────────┐
│ ● LIVE              8 s ago  │  provenance and age
│ JUPITER                      │  target, large
├──────────────────────────────┤
│                              │
│         the image            │  live preview, crossfaded every second;
│                              │  the stacked frame fades in every 15 s
│                              │  tap: full screen; pinch: deep zoom
├──────────────────────────────┤
│ LIVE STACK (312)  21:47      │  the latest stacked frame, viewer's time
│ The largest planet. The dark │  explanation at the viewer's level
│ spot is the shadow of Io.    │  (LV2, from PO-6)
│ LEVEL [CHILD] [◆BEGINNER] …  │
├──────────────────────────────┤
│ PAST NIGHTS                  │  from the bucket
│ [Dec 12 Jupiter] [Dec 5 Moon]│
└──────────────────────────────┘
```

- **Smooth without video.** The preview arrives about once a second and the
  page crossfades between frames over 300 ms *(proposed)*. The stacked frame
  is fetched from the bucket at full size and zoomed in the browser, so
  zooming costs the owner nothing. This is a design choice, not a claim
  about how the example page does it.
- **Provenance on every image** (PX1, PO-3): LIVE for the preview, LIVE
  STACK (n) for a stacked frame (LV2), CAPTURED hh:mm when live has
  stopped. The age counter means a still never reads as live.
- **Times in the viewer's own zone.** The relay sends UTC; the page shows
  local time. No time zone of the site is ever shown.
- **No errors** (PX4): the caption table of UI spec 8.4, plus three of its
  own: "Nothing live right now", "Reconnecting to the telescope ..." and the
  busy notice of 4.4.
- **Night-friendly**: opens dark, with a red-screen toggle (NF-4).

### 7.2 Where the remote page differs from the LAN guest page

| | LAN guest (UI 8.6) | Remote viewer |
|---|---|---|
| Joining | QR code on the wall | A link the owner shares |
| Image | Public image every 10 to 30 s (PO-8) | Live preview about 1 Hz plus the stacked frame every 15 s |
| "NEXT" from the tour | Yes | No *(proposed)*: it gives away the night's plan and timing to strangers |
| Visitor questions (PO-13) | Later | No |
| Wall states (moving, resting) | Followed | Followed, from the same caption table |
| Sky map or "tonight from the site" | Wall W-1 | No: a sky render from the site gives its latitude away |
| Past nights | View only until OD-5 | Stills the owner marked public and his GIFs, to look at; saving is whatever a browser allows (LV-9) |
| Works offline | Yes (PX7) | No; it is the online surface |

### 7.3 Past nights

Stills and GIFs, no video (the owner, 2026-12-26, LV-9). From two sources:

- **Stills the operator marks public**: the gallery's stills (PO-9), each
  with a PUBLIC tick, uploaded at the end of the night or when ticked.
  Nothing reaches past nights without that tick.
- **GIFs made outside the app**: Red Spot GIFs and the like come from the
  post-processing pipeline, not RadukCapture (roadmap review row 24). The
  owner drops one into a watched folder on StarMachine *(proposed:
  `PublicGallery\`)* and the publisher uploads it with its night and target.
  A GIF is re-encoded frame by frame; a video file in the folder is refused.

Every image is re-encoded before it leaves StarMachine, so no EXIF, GPS,
XMP or FITS header can travel with it (section 8).

Past nights have one source, the bucket's index, so `/live` and `/gallery`
(7.5) show the same nights and nothing is published twice *(proposed,
[LV-15](#13-open-decisions))*. `/live` shows the last few nights and links
to `/gallery` for the rest.

### 7.5 The site, `radukcapture.com`

The owner, 2026-12-26: "we will use RadukCapture as a home page where I can
host my own gallery and details for the app", then "RadukCapture will be
maintained as the home landing page for the site. Anything we add...
Software details, Gallery, live, all are sub pages".

| Address | What it is | Phase |
|---|---|---|
| `radukcapture.com` | His landing page: what RadukCapture is, a "live now" badge from `status.json`, links to the sub pages | LV5 |
| `radukcapture.com/live` | The live view of this spec | LV1a |
| `radukcapture.com/gallery` | His gallery: past nights from the bucket's index, and his own pictures beside them | LV5 |
| `radukcapture.com/software` | Details of the app, from the README and wiki | LV5 |
| `live.radukcapture.com` | A redirect to `/live`, so the short address he named first keeps working | LV1a |

**Paths, not subdomains**: the owner's decision, 2026-12-26, "yes that is
much better. Paths are right."

- **Static files only** *(proposed)*: no server code, no accounts, no
  forms, so the site adds nothing to defend. The only dynamic piece is
  `/live`'s stream, which goes to the relay.
- **The same privacy rule** as the live view (section 8): no site
  coordinates in any image or caption, every image without metadata. App
  details come from the README and wiki, which already follow the
  no-coordinates rule for screenshots (backlog 1.14d).
- **Hosting** *(proposed, [LV-14](#13-open-decisions))*: one Firebase
  Hosting site in the `radukcapture` project serves every page, with a
  rewrite from `/live/status.json` to the relay. One deploy tool, one
  certificate, one alert budget. Cloudflare Pages could serve the static
  pages at the registrar, but `/live` would then need a second host.
- **Cost note** *(inferred)*: the Cloud Run spend cap does not cover
  Firebase Hosting or the bucket; the project's alert budget does. A
  gallery link that spreads costs Hosting or bucket egress, which the alert
  reports but nothing pauses. Firebase Hosting's own free allowance was not
  checked for this spec and is read before LV5.
- **Designed first.** The owner asked for the site to be "something that we
  need to design", so it is backlog item 2.19, a design to approve, before
  LV5 builds it.
- **A placeholder is already live** (the owner, 2026-12-26): a static
  landing page on Firebase Hosting (site ID `radukcapture`) at
  `radukcapture.com`, deployed from Cloud Shell. Its source is not in this
  repository yet; it is committed when 2.19 starts, so the site has one
  source of truth from then on (the owner agreed, 2026-12-26).
- **Phase LV5**, the landing page, `/gallery` and `/software`, is
  independent of the app: it can be built any time, since it needs neither
  StarMachine nor 1.11.

### 7.6 What the operator sees

- **`SHARE`** in the rail and the command palette, and on the presenter
  strip while the Public Observatory is on *(proposed)*. It never sits near
  STOP, READY or RECORD (UI spec R-10).
- A status-strip chip `◆ ONLINE 12` (sharing, 12 viewers) while on; amber
  `◆ ONLINE: relay unreachable` when sends fail *(proposed)*.
- A small panel (on the OUTPUT tab, *proposed*) with the public URL, the
  live upload figure against the budget, frames sent and skipped, and the
  last success.
- **SHARE starts off every time the app starts** ([LV-7](#13-open-decisions)),
  so a restart can never put the yard online unasked, and it cannot be
  turned on at all until the live view is configured in PREFS (7.7).

### 7.7 Configuration under Preferences

The owner, 2026-12-26: "when we build the Live view in RadukCapture the
configurations will reside under preferences. The default will be off. It
must be configured. Once configured it saves and only saves local just like
any other secret. Design this like an OBS would design secret access for
YouTube streaming."

**Off until configured.** A fresh install, or one where the settings were
cleared, has no relay and no token. SHARE is greyed with the tooltip "Set
up the live view in PREFS first", and the publisher has nothing to send to.
Nothing about the live view runs, and nothing leaves StarMachine.

**The LIVE VIEW section of PREFS** (the existing Settings window, rail
button PREFS), laid out the way OBS lays out its stream settings *(proposed
wording)*. It is a list of destinations, with one entry today, so later
destinations (YouTube and Twitch, parked below) fit without
redrawing the screen or changing how secrets are kept:

```
 LIVE VIEW
 ─────────────────────────────────────────────────────────────────────
 Destination    [ RadukCapture relay (private)  ▼]           not configured
 Server         [ https://live-relay-....run.app                  ]
 Publish token  [ ●●●●●●●●●●●●●●●●●●●●●●●●●●●●●●●● ]  [SHOW] [PASTE] [CLEAR]
                The token comes from the setup script in Cloud Shell.
 Public page    radukcapture.com/live                        (read only)
 Upload limit   [ 2.0 ] Mbit/s
 Rig line       [ 8-inch SCT, colour camera                       ]
                [ TEST CONNECTION ]   last test: OK, 84 ms, 21:02
```

- **The token field is masked** and stays masked after a restart. SHOW
  reveals it while held *(proposed)*, PASTE fills it from the clipboard,
  CLEAR forgets it (and turns SHARE off). There is no COPY: the token is
  made in Cloud Shell and only ever goes into this field, so the app never
  needs to put it back on a clipboard *(proposed; OBS has a copy-friendly
  field, but nothing here needs one)*.
- **TEST CONNECTION** sends one request to the relay with the token and a
  test flag; the relay checks the token and answers without publishing
  anything. The result shows in plain words: OK, "the relay refused the
  token", "the relay did not answer". It never shows the token or the
  relay's reply text.
- **Saved when the owner presses SAVE in PREFS**, as the other settings
  are. Configured means a server and a token are both saved and the last
  test passed *(proposed)*.

**What is taken from OBS, and what is not.** OBS's stream settings are the
model for the screen: a service, a server, and a masked stream key with a
button to show it. Its storage is not the model: OBS keeps the stream key in
the profile's `service.json`, under the field `key` (an OBS forum answer
gives the path, *checked 2026-12-26*), which reads as plain JSON
*(inferred; not checked in OBS's source)*.

**Where each setting is kept** *(proposed)*:

| Setting | Kept in | Why |
|---|---|---|
| Server, upload limit, rig line | `rig.ini`, a `[LiveView]` section, beside the other preferences | Not secret; the wiki check documents the keys like any other |
| Publish token | **Windows Credential Manager**, one generic credential per destination (named for it, such as `RadukCapture/LiveView/relay`) for the signed-in user, persisted to this machine only (not roaming) | Windows' own store for secrets, encrypted for that user *(recalled: protected with DPAPI)*; nothing in RadukCapture's folders holds it |

**Where the token must never appear**, each one gated by a test
*(proposed)*:

- `rig.ini`, profiles, `telemetry.db`, sidecars, results files, session
  logs, the crash log, report and diagnostics bundles (phase 171's REPORT
  button, `tools/collect_diagnostics`), screenshots and the UI tour;
- the repository, and any folder that syncs or is copied to `S:`;
- the publisher's own log lines, which name "the token" but never print it;
- memory longer than needed: it is read from the store when SHARE turns
  on, held only by the publisher, and wiped when SHARE turns off.

**YouTube and Twitch: parked.** The owner, 2026-12-26: "If it is easy to
include then allow for live streaming options on youtube and twitch along
with a private server. If that makes it more complicated then park the
public streaming services for now". It is not easy, so it is parked
([LV-16](#13-open-decisions)). Both services take a continuous video
stream over RTMP or a similar protocol, encoded as H.264 or newer
*(recalled; their current ingest requirements are read before this is
planned)*. That is a second pipeline beside the publisher: a video encoder
running all night at a steady bitrate, keyframes, and an upload of several
megabits a second that viewers cannot lower, where the relay sends one
small frame a second. The destination list, the masked key field and the
per-destination credential above are the parts a later YouTube or Twitch
destination would reuse; the encoder is the part it would add.

**The emulator build never reads it.** The emulator build has no code path
to the credential at all (refused at compile time, checked in CI), so an
indoor run cannot publish with the real token (LV-10).

---

## 8. Privacy: what may leave StarMachine

The owner's existing rule for screenshots is that no site coordinates
appear in any of them (backlog 1.14d). The remote viewer applies it to
every byte, and goes further, because a stranger can combine small facts.

### 8.1 Captions come from a fixed list

The caption is a struct with these fields and no others *(proposed name
`PublicCaption`)*; the serializer cannot emit anything not in it:

| Field | Example | Why it is safe |
|---|---|---|
| Provenance | `LIVE`, `LIVE_STACK`, `CAPTURED` | Required (PX1) |
| Stack count | 312 | A number |
| Target name | "Jupiter" | From the target model; no catalogue path |
| Frame time | UTC milliseconds | Shown in the viewer's zone |
| Explanation key and level | `jupiter.io_shadow`, beginner | Text comes from the page's own table (LV2) |
| Wall state | `moving`, `clouds`, `resting` | The caption table's keys |
| Rig line | "8-inch SCT, colour camera" | A fixed string the owner sets, not read from `rig.ini` |

### 8.2 What never leaves, and why

| Item | Why |
|---|---|
| Latitude, longitude, elevation, `rig.ini`, profiles | The site |
| **Altitude, azimuth, hour angle, parallactic or field angle** | Any of these with the time and the target's known position works the observer's position back out *(inferred)*. The local share view shows altitude; the public caption does not |
| The site's time zone or local clock | Narrows longitude; the page uses the viewer's clock instead |
| Sky renders from the site (sky map, horizon, W-1) | Show latitude from what is above the horizon |
| Weather station names and readings (Leoben, forecasts) | Locate the site |
| Host name, Windows user, IP addresses, file paths, run IDs, log lines | Machine identity |
| EXIF, GPS, XMP, ICC profiles with names, FITS headers, SER headers | Every image is re-encoded from pixels by the publisher with no metadata written |
| Anything typed by the operator, assistant text, notes | Free text can hold anything |

### 8.3 Viewers' privacy (PX6)

- No accounts, cookies, local storage, analytics or third-party scripts;
  the level chooser lives in the page's memory only, as on the LAN page.
- The relay logs counts, not people.
- **Cloud Run writes request logs to Cloud Logging by default, with each
  viewer's address** *(recalled; checked at setup)*. The setup step adds a
  log exclusion for the relay's request logs and keeps only its own error
  log, so nothing about a visitor is kept ([LV-11](#13-open-decisions)).

---

## 9. Cost

### 9.1 Google's figures *(checked 2026-12-26)*

| Item | Figure | Source |
|---|---|---|
| Cloud Run CPU, instance-based billing | $0.000018 per vCPU-second | Cloud Run pricing page, default price table |
| Cloud Run memory, instance-based billing | $0.000002 per GiB-second | Same |
| Cloud Run free tier, instance-based | 240,000 vCPU-seconds and 450,000 GiB-seconds a month, per billing account | Same |
| Cloud Run free internet egress | 1 GiB a month within North America | Same |
| Internet egress after that, Premium tier, to North America | $0.12 per GiB up to 1 TiB | VPC network pricing page (Google's stored copy dated 2026-10-27) |
| Cloud Storage free tier | 5 GB-months stored, 5,000 Class A and 50,000 Class B operations, 100 GB egress from North America, a month, US regions only | Free tier page |
| An instance with an open WebSocket | Counts as active and is billed | Cloud Run WebSockets page |
| Budgets | An ordinary budget only alerts; it does not stop spending | Cloud Billing docs |
| Spend cap budgets | Cover Cloud Run; at 100% "all new usage for the specific service in the specified project is paused"; not instant; no data deleted | Cloud Billing docs, spend cap budgets |

Not checked: whether Cloud Run's internet egress counts toward a Cloud Run
spend cap or only toward networking; the setup step confirms this in the
billing console before going public. Secret Manager's few accesses a day are
inside its free tier (6 secret versions, 10,000 accesses a month, *checked
2026-12-26*).

### 9.2 What a month might cost *(inferred from the figures above and 6.1's frame sizes)*

- **The relay running.** One vCPU and 512 MiB for a 4-hour shared night is
  14,400 vCPU-seconds, about $0.26 before the free tier. The free tier
  covers about 16 such nights a month.
- **A viewer watching.** About 40 KB a second through Cloud Run is about
  0.14 GiB an hour, about $0.017 an hour after the free GiB. The stacked
  frames come from the bucket, inside its 100 GB.
- **Ordinary month**: 5 viewers, 3 hours, 10 nights is 150 viewer-hours,
  about 21 GiB, about **$2.40**.
- **A link that spreads**: the cap of 100 viewers for 3 hours is about
  42 GiB, about **$5 a night**. Without a cap, a thousand viewers would be
  ten times that, which is why the cap and the spend cap exist.

### 9.3 Guarding the bill

- **Its own project**, so nothing else in the owner's Google Cloud shares
  its budget or its blast radius *(proposed)*.
- **A Cloud Run spend cap budget**: the owner set the limit at $15 a month
  on 2026-12-26, and the cap prepared in chat sits a dollar under it ($14)
  because enforcement is not instant (4.6). When it trips,
  the page goes down until the next month or until the owner lifts it; the
  capture is untouched.
- **An ordinary budget alert** on the project ($15 as prepared in chat), by
  email, so the owner hears before the cap trips.
- `max-instances = 1` and the viewer cap bound compute and egress per hour.

---

## 10. Failure modes

| Failure | What StarMachine does | What viewers see | Capture |
|---|---|---|---|
| Relay down, or Google's region down | Backs off 1, 2, 4 ... 60 s; amber chip; counts misses; never a dialog | "Reconnecting to the telescope ..." then "Nothing live right now" with past nights, if the bucket answers | Untouched |
| Home uplink saturated | Skips frames, halves the rate after three slow sends (6.3) | The age grows; stacked frames keep coming | Untouched |
| Home internet down | As relay down | As relay down | Untouched |
| StarMachine asleep, app closed or crashed | Nothing | After 15 s CAPTURED with its time; after 10 min "Nothing live right now" | n/a |
| SHARE turned off | Publisher thread stops; one final "nothing" publish *(proposed)* | "Nothing live right now" at once | Untouched |
| Cloud Run's 60-minute socket limit | n/a (publisher uses short POSTs) | The page reconnects with jitter before the hour; one frame may be missed | n/a |
| Spend cap reached | Sends fail; amber chip says the relay refused | The page does not load | Untouched |
| Viewer cap reached | Nothing | Busy notice, 30 s refresh | n/a |
| Publish token leaked | Owner rotates it (5.2) | Possibly someone else's pictures until rotated | Untouched |
| Bad frame from a bug (wrong image, private data) | SHARE off stops it at once; the relay keeps no history of preview frames | The last frame until SHARE is off | Untouched |
| Emulator build pointed at the public relay | Refused (5.4) | Nothing | n/a |

**The rule under all of them:** no failure online reaches the capture
thread, the recording or the GUI's frame time, and no failure online
reaches the operator as a modal dialog *(proposed; the PRD's D4 and PX4
applied to this surface)*.

---

## 11. Phases, mapped to the backlog

The requirement IDs below are in the PRD since the owner's LV-1 answer.
The phases are proposed as **Candidates** in the backlog's own word, and
their ranks slot into the backlog's existing phases. None is queued until the owner gives it a row.

### 11.1 The requirements (in PRD 11.4 since 2026-12-26)

| ID | Requirement | Pri *(proposed)* |
|---|---|---|
| PO-19 | Remote viewers: a read-only public page reached only through the owner's relay; nothing about a viewer kept; no path from a viewer to StarMachine | P1 |
| PO-20 | The SHARE switch: off at every start, independent of PUBLIC, in the rail, palette and presenter strip, with a status chip and viewer count | P1 |
| PO-21 | The live publisher: outbound HTTPS only, rate and byte capped, newest wins, off the capture path, reads only status codes | P1 |
| PO-22 | Public captions from a fixed field list; images re-encoded without metadata; nothing in section 8.2 ever leaves StarMachine | P0 within the remote viewer |
| PO-23 | "Nothing live right now" and CAPTURED states, driven by the relay's last publish time | P1 |
| PO-24 | Past nights: gallery stills the operator ticks PUBLIC, and GIFs from a watched folder; no video | P2 |
| PO-25 | The relay: one Cloud Run instance in its own project, a $15 a month spend cap, a viewer cap, request logs excluded | P1 |
| PO-26 | The relay's publish endpoint and WebSocket framing fuzzed in CI | P1 |
| PO-27 | Live view settings in PREFS: off and inert until configured; the token masked, kept only in Windows Credential Manager on this machine, never written to any file, log or bundle, and never read by the emulator build | P0 within remote viewers |

### 11.2 Phases

| Phase | What | Backlog rank *(proposed)* | Waits on | Venue |
|---|---|---|---|---|
| **LV0** | This spec | — | — | — |
| **LV1a** | The relay, the viewer page with the LIVE and Nothing-live states, the bucket, and a setup script (`cloud/live-relay/`, [LV-6](#13-open-decisions)), all tested against a fake publisher in CI and a test deployment | 1.11a | LV-3, LV-6, the viewer cap in LV-8 | bench, cloud |
| **LV1b** | The publisher on the preview streamer's JPEG; the LIVE VIEW section of PREFS and the token in Credential Manager (7.7); SHARE, chip and panel; `PublicCaption` with the LV1 fields (provenance LIVE, target, time); the emulator refusal | 1.11b | 1.11 (the preview streamer's block), LV1a | bench, emu, rig |
| **LV2** | The publisher on `PresentedImageBus`: the operator's stretch, LIVE STACK (n), the stacked frame every 15 s via the bucket; captions from `NightState`; wall states and explanation levels | 2.20 | 2.1, 2.2, 2.3, 2.7 | bench, emu, rig |
| **LV3** | Past nights: PUBLIC ticks on gallery stills, the GIF folder, and the page's past-nights strip | 2.21 | PO-9's gallery, which has no backlog rank yet | emu, rig |
| **LV4** | Hardening: fuzzing (PO-26), a load test of 100 simulated viewers against a test relay, a night shared with a game and a work call running on the LAN | 2.22 | LV2 | bench, cloud, sky |
| **LV5** | The landing page `radukcapture.com`, `/gallery` from the bucket's index, and `/software` (7.5) | — (outside the app); designed first as backlog 2.19 | 2.19, LV-14 | cloud |
| **LV6** *(parked)* | YouTube and Twitch as further destinations in PREFS: a video encoder and RTMP-style upload beside the relay publisher (7.7, LV-16) | — | The owner's word to unpark it | bench, rig |

**Why LV1 before phase 2.** The owner asked for this after 1.11, and the
preview streamer already makes a live JPEG; LV1 puts the night online with
honest LIVE labels months before stage 2's seams exist *(inferred)*. Its cost
is that LV2 moves the publisher's source from the preview streamer to the
bus, a small change in one file (LV-2). LV1a does not touch the app at all,
so it can be built while stage 1 is still moving code.

**Where it sits against the owner's current order** (backlog: 1.10, 1.11,
1.12, 1.14, 1.14a to 1.14d): after 1.11, as the owner said, and after
whatever of 1.12 to 1.14d is still open, unless the owner moves it up.

### 11.3 Acceptance criteria

- **LV1a.** CI runs the relay's unit tests: a publish without the token is
  refused; an oversized or non-JPEG body is refused; a viewer message closes
  its socket; `status.json` turns to `nothing` 15 s after the last publish.
  A Playwright test of the page against a fake publisher shows LIVE, the age
  counter, CAPTURED and "Nothing live right now" in turn, and fetches no
  third-party URL. The setup script creates the project's resources with
  the grants in 4.4 and nothing wider, and a teardown script removes them.
- **LV1b.** A bench test of `LivePublisher` with a fake transport: it holds
  the rate and byte caps, never queues more than one frame, sends nothing
  with SHARE off, and its caption serializer emits only `PublicCaption`'s
  fields. A test decodes a sent JPEG and finds no APP1 (EXIF, XMP) or other
  metadata segment. 146.4's throughput test and the drop ledger with SHARE
  on show no unexplained drop and the GUI pass within budget, against the
  same run with SHARE off. PREFS (PO-27): SHARE cannot turn on until the
  live view is configured; a test writes a token through PREFS, then
  searches `rig.ini`, the profiles, `telemetry.db`, the session log, the
  crash log and a REPORT bundle and finds it in none of them; the emulator
  build has no path to the credential (a CI check). The owner watches his
  own night on his phone over mobile data.
- **LV2.** Every image the page shows carries a provenance, checked by a
  scenario against the presented image's own; the stacked frame matches the
  operator's view; wall states and explanation levels follow the snapshot.
- **LV3.** A still ticked PUBLIC appears in past nights after upload with no
  metadata; an unticked still never leaves StarMachine; a GIF dropped into
  the folder appears with its night and no metadata; a video file there is
  refused; removing a night
  removes it from the page.
- **LV4.** The fuzz targets run in CI with no crash or hang over their set
  time; 100 simulated viewers on a test relay hold the frame rate; on a
  shared night with a game and a video call running on the LAN, the owner
  reports no stutter with the byte budget at its default.

---

## 12. What this spec does not do

- Change any code, create any Google Cloud resource or spend anything. The
  setup script in LV1a is run by the owner, on his word, when LV1a is
  queued.
- Stream video. Raw frames at the camera's rate would need tens of megabits
  a second of upload and would show viewers nothing the 1 Hz preview and the
  stacked frame do not *(inferred)*.
- Let anyone on the internet control, request or influence anything on
  StarMachine.
- Replace the LAN guest viewer, which stays for star parties with no signal.

---

## 13. Open decisions

Each with this document's pick, in the style of the PRD's section 15.
Six were answered or parked on 2026-12-26 and are marked; the rest are open.

| # | Decision | Options | Pick |
|---|---|---|---|
| LV-1 *(answered: (a))* | Amend the PRD for an internet surface | (a) add the remote viewer as a fourth Public Observatory surface, with PO-19 to PO-26 and the clarifications in 3.3; (b) keep it outside the PRD as a separate feature | **Answered (a)**, 2026-12-26: "LV-1 yes change to remote viewers". The PRD is amended in this change |
| LV-2 | When the first slice lands | (a) LV1 on today's preview streamer after 1.11, moved to the bus in LV2; (b) wait for phase 2's bus (2.1, 2.2) | **(a).** The night goes online months sooner with honest LIVE labels; the move in LV2 is one file |
| LV-3 | Relay hosting | (a) Cloud Run, one instance; (b) an e2-micro VM; (c) a bucket polled by the page | **(a).** No server to patch, scales to zero, WebSockets, and the only option a spend cap covers. (c) cannot refresh faster than once a second per object |
| LV-4 | How StarMachine sends | (a) one HTTPS POST per frame through WinHTTP; (b) an outbound WebSocket | **(a).** Reuses `LeobenClient.h`'s API, nothing long-lived to reconnect at 60 minutes, and nothing to parse but a status code |
| LV-5 | StarMachine's credential, and where it is kept | (a) a publish token checked by the relay, entered in PREFS and kept in Windows Credential Manager; (b) a Google service account key limited to invoking the relay | **(a).** Narrower: no Google credential on StarMachine at all, and the token is kept the way the owner asked, "only saves local just like any other secret" (7.7). This revises the chat's first sketch |
| LV-6 | Where the relay's code lives, and its language | (a) this repository, `cloud/live-relay/`, Node; (b) a separate repository; (c) this repository, Go | **(a).** One place for the page, which shares the guest page's design, and Node is already used for the Playwright specs. Go would make a smaller container; nothing here needs it |
| LV-7 *(answered: (a), plus configuration first)* | SHARE at start | (a) off at every start, on per session; (b) remembered; (c) on by itself when READY and a target is locked | **Answered (a)**, 2026-12-26: "The default will be off. It must be configured." SHARE is off at every start and cannot be turned on until the live view is configured in PREFS (7.7). (c) could still come later as a setting |
| LV-8 *(spend cap answered)* | The spending guards | (a) its own project, a $15 a month Cloud Run spend cap, alerts at 50% and 90%, 100 viewers; (b) the same with other figures; (c) alerts only | **Spend cap answered: $15 a month**, 2026-12-26 ("Yes limit the spend to $15 a month"). Still open, with this document's picks: its own project, alerts at 50% and 90%, and the 100-viewer cap |
| LV-9 *(answered: (a), no video)* | Past nights and OD-5 | (a) stills the operator ticks PUBLIC and GIFs from a watched folder; (b) no past nights until OD-5 is decided | **Answered (a)**, 2026-12-26: "Yes LV-9 stills only", then "GIFS are fine. I just mean it is OK not to have video". Stills and GIFs, no video. This settles OD-5 for remote viewers; it stays deferred for LAN guests |
| LV-10 | The emulator build and the public relay | (a) refused, test relay only; (b) allowed with a SIMULATED label (UD-6) | **(a).** Simplest way to keep a demo from passing as the sky |
| LV-11 | Viewer request logs | (a) exclude the relay's request logs, keep its error log; (b) keep Google's default logging | **(a).** PX6: nothing about visitors kept |
| LV-12 *(answered: (b))* | The public address | (a) the `run.app` address first; (b) a custom domain from the start | **Answered (b)**, 2026-12-26: "RAdukCapture would be the domain", "Use Cloudflare", and "Software details, Gallery, live, all are sub pages". `radukcapture.com/live`, with `live.radukcapture.com` redirecting to it; DNS at Cloudflare (4.6, 7.5) |
| LV-14 | Where the site `radukcapture.com` is hosted | (a) one Firebase Hosting site in the `radukcapture` project for every page; (b) Cloudflare Pages for the static pages, Firebase Hosting for `/live`; (c) GitHub Pages from a repository | **(a).** "All are sub pages" fits one site best: one deploy tool, one certificate, one alert budget |
| LV-16 *(answered: parked)* | YouTube and Twitch as destinations | (a) build them with the private relay; (b) park them, with PREFS shaped as a destination list so they can be added later | **Parked (b)**, 2026-12-26: the owner asked for them only "if it is easy", and they need a video encoder and a steady multi-megabit upload, a second pipeline (7.7) |
| LV-15 | Where past nights are shown | (a) one index in the bucket, read by `/live` (the last few nights) and `/gallery` (all of them); (b) only on `/gallery`; (c) only on `/live` | **(a).** "Nothing live" still has something to show, the gallery has one home, and nothing is uploaded twice |
| LV-13 | How `radukcapture.com/live` reaches the relay | (a) Firebase Hosting for the page, status and past nights, with the WebSocket straight to the `run.app` address; (b) Cloud Run domain mapping for everything; (c) a global load balancer | **(a).** Firebase Hosting's 60-second request limit rules it out for the socket, domain mapping is Preview, and a load balancer is a standing charge (4.6) |

---

## 14. Glossary

- **Live publisher**: the thread on StarMachine that sends frames to the
  relay *(proposed name `LivePublisher`)*.
- **Publish token**: the random secret that lets the publisher put a frame
  into the relay, and does nothing else.
- **Relay**: the Cloud Run service that holds the newest frame and pushes
  it to viewers.
- **Remote viewer**: anyone watching the public page from outside the
  owner's network.
- **SHARE**: the operator's switch for the live publisher; off at every
  start.
- **Spend cap budget**: a Google Cloud budget that pauses a service's new
  usage when reached, unlike an ordinary budget, which only alerts.
