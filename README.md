# M5Dial Music

Bluetooth (BLE) media remote on the M5Stack M5Dial (ESP32-S3), for **iPhone, Android and Windows**.

- **iPhone**: native **Apple Media Service (AMS)** → controls + title, artist, progress, shuffle / repeat,
  plus time (CTS), calls and notifications (ANCS).
- **Android**: **BLE HID** remote (standard media keys) for the controls; title, artist, progress, time, calls and
  notifications through [Gadgetbridge](https://gadgetbridge.org/) (free app), which takes the M5Dial for a Bangle.js watch.
- **Windows**: **BLE HID** remote for the controls; title, artist, progress, time and notifications through a small
  Python app on the PC ([`tools/windows`](tools/windows/m5dial_pc.py)).

**One firmware per platform**, picked in the [web flasher](https://poppnn.github.io/m5dial-music/) (iPhone by
default): each one only runs what its platform needs. When updating, leave **"Erase device"** unchecked in the
web flasher: settings and paired phones are kept (ticked, the whole M5Dial is wiped). After that,
updates can also come **over the air** through the phone's hotspot (Settings › Update).

| Firmware | Bluetooth name | Track info, notifications | Build |
|---|---|---|---|
| iPhone | M5Dial Music | AMS, ANCS, CTS (built into iOS) | `pio run -e m5dial` |
| Android | Bangle.js M5Dial | Gadgetbridge (Bangle.js protocol over Nordic UART) | `pio run -e android` |
| Windows | M5Dial Music | `tools/windows/m5dial_pc.py` (same protocol) | `pio run -e windows` |

Android: pair **Bangle.js M5Dial** in the Bluetooth settings (controls), then in Gadgetbridge tap + and add it, and
allow notification access. The name has to start with "Bangle.js": Gadgetbridge only recognises its watches by name.

Windows: pair **M5Dial Music** in Settings › Bluetooth & devices (controls), then on the PC:

```bash
pip install -r tools/windows/requirements.txt
pythonw tools/windows/m5dial_pc.py
```

It reads what Windows shows in its media panel (Spotify, Apple Music, browser...) and the Windows notifications
(Settings › Privacy › Notifications must allow access). To start it with Windows: shortcut in `shell:startup`.

8 pages, vertical swipe (up = next): **Music**, **Headlights**, **LED**, **Scenes**, **Timer**, **Clock**, **System**,
**Settings**. Their order
is set in the **Web UI** (Page order); the first one opens after the boot screen.

- Wheel: volume − / + (LED: brightness or hue, Timer: ± 1 min, Headlights and Scenes: pick)
- Wheel press: play / pause, the wheel only (a touch never pauses the music). LED: on / off, Timer: start / pause (press or tap)
- Short hold (0.6 s) on the wheel: LED page, switch the wheel between brightness and hue
- Hold (2 s) on the wheel: power off on battery (on USB: deep sleep, unplug / replug to restart)
- Battery saving: screen dims after 20 s without input (any input wakes it), automatic power off after 10 min
  without a connected Bluetooth device; the WAKE button turns it back on. Both delays are adjustable.
- Swipe left / right: next / previous track (LED: colour, Timer: reset)
- Music screen: time of day, NOW PLAYING / PAUSED, title, artist, a **transport row** (tap ⏮ or ⏭; play / pause in an
  accent disc shows the state: press the wheel to change it), elapsed and remaining time, and the progress arc (round ends).
- iPhone: **shuffle** and **repeat** icons at the bottom (accent = on, a "1" badge = repeat one): tap them to change.
- Turning the wheel for the volume turns the outer ring white and moves it to the level (iPhone), then it fades
  back to the page's own ring; no other screen.

## Calls and notifications (iPhone)

Through Apple's ANCS service (no app to install, pairing is enough):

- **Incoming call**: full screen on any page: initials avatar with green ripples, caller name, a red button
  (decline) and a green one (answer) to tap. Or with the wheel: **press** = answer, **hold** (0.8 s) = decline. The screen
  then goes back to the previous page.
- **Notification**: a rounded card that drops in from the top over the dimmed page. For safety while driving, the **app name**, the
  **sender** (contact name in messaging apps) and the notification count (5 s). Settings › Notifs: **off** (none shown), **sender** (default), **full** (plus
  the message text, 8 s). Press, tap or swipe = close (it flies back up). Emojis are removed (the screen fonts have none; they would show as squares).
- Simple gestures only (wheel, press): no precise swipes on these screens.
- If the iPhone does not offer notifications for "M5Dial Music": iOS Settings › Bluetooth › (i) ›
  "Share System Notifications".

**Install from the browser (Chrome / Edge):** https://poppnn.github.io/m5dial-music/
Or download a version's binaries from [Releases](https://github.com/poppnn/m5dial-music/releases).

## Photos

<!-- Drop the photos into docs/img/ with these names, then remove the comment markers around the lines. -->
<!-- ![M5Dial mounted on the steering wheel](docs/img/volant.jpg) -->
<!-- ![Music page (iPhone)](docs/img/page-musique.jpg) -->
<!-- ![Govee LED page](docs/img/page-led.jpg) -->
<!-- ![Timer page](docs/img/page-chrono.jpg) -->
<!-- ![System page](docs/img/page-systeme.jpg) -->
<!-- ![Printed mount, back with the battery](docs/img/support-dos.jpg) -->
*Photos coming: `docs/img/volant.jpg`, `page-musique.jpg`, `page-led.jpg`, `page-chrono.jpg`, `page-systeme.jpg`,
`support-dos.jpg`.*

## Govee H7090 LEDs

Swipe vertically to the LED page. The M5Dial connects to the bar over BLE (unofficial Govee protocol):
wheel = brightness, press = on / off, swipe left / right = colour (9 presets).
**Short hold** (0.6 s) on the wheel = **hue** mode: the ring becomes a colour wheel and the wheel scrolls the hue
(5° per detent, one wheel turn is about one colour circle); another short hold goes back to brightness. The bottom
line shows the bar connection: **Connected** in green, **Disconnected** in red (connecting runs in the background,
the page never freezes). The last colour (preset or hue) and brightness are remembered and sent to the bar
on every connection.
Close the Govee Home app: the bar only accepts one connection.

## Headlights

For LED headlight bulbs sold with a 433 MHz remote (up to 8 modes / buttons). A relay in the car, an **ESP32-C3 SuperMini** with a
**CC1101** radio ([`headlights/`](headlights/src/main.cpp)), sends each mode exactly like the remote, from codes
recorded with a **Flipper Zero** (`.sub` files: Read RAW, or a decoded Princeton key). The M5Dial (Headlights page,
in every firmware) talks to the relay over Bluetooth, next to the phone and the Govee LEDs.

- **Wiring** (CC1101 → SuperMini): VCC → 3V3 (never 5 V), GND, SCK → GPIO 4, MISO (GDO1) → GPIO 5, MOSI → GPIO 6,
  CSN → GPIO 7, GDO0 → GPIO 3.
- **Install**: web flasher, section Headlights, "Install on the ESP32-C3".
- **Codes**: press the relay's BOOT button (blue LED on), join the Wi-Fi **M5Dial Phares** (password `phares2026`),
  open http://192.168.4.1, pick one `.sub` file per mode (up to 8; Read RAW: about 2 seconds, 60 KB at most), name it, tap Test. BOOT again (or 10 min after the phone
  leaves) turns the Wi-Fi off. Files are checked on upload (frequency in the CC1101 bands, RAW or Princeton).
- **M5Dial**: Headlights page, only the modes that have a file (one arc each), turn = pick a mode, press = send.
  Accent arc = mode last sent (the bulbs do not report their state; remembered across power off), white arc = picked,
  not sent yet. No mode is offered while the relay's radio does not answer (check the CC1101 wiring). Mode names are remembered too: shown before the relay connects, and in the Web UI scenes.

## Scenes

The **Scenes** page applies up to 4 scenes in one press, set up in the **Web UI** (Scenes): a name (empty = hidden),
the LEDs (unchanged, off, or on with a preset colour or a hue, and a brightness) and a headlight mode (or unchanged).
Turn or swipe = pick a scene, press = apply: the M5Dial connects to the LED bar and sends, then to the relay (one
Bluetooth connection at a time). The chip says **Done**, or which device was not found (20 s each at most).
- The relay only accepts the first M5Dial that connects: it gives it a secret key over an encrypted link. "Forget the M5Dial" in its page to pair another one, or the same M5Dial after an install with "Erase device".

## Timer, Clock, System and Settings

- **Timer** (countdown, it replaces the stopwatch): turn = ± 1 minute (before starting: the duration, 1 to 180 min;
  while running: the time left), press = start / pause, swipe = back to the set duration. At zero it beeps on any
  page and wakes the screen, until the next input (1 min at most), which only stops the beeping.
- **Clock**: phone time and date, seconds ring. The M5Dial RTC keeps the time while
  disconnected and off; it is set again on every connection (and when daylight saving time changes).
- **System**: last boot reason (normal, crash, watchdog, brownout), connected phone and its signal, Govee LEDs,
  headlights relay (its version once connected since power-on, and whether it is connected now),
  CPU frequency and temperature, frames per second and render time, free RAM, uptime. Battery level cannot be
  measured: the M5Dial has no battery voltage or charge signal wired to the ESP32 (it would need a voltage divider
  soldered to an ADC GPIO).
- **Settings** (stored in the M5Dial memory, kept across power off and updates): turn = choose a row,
  press = edit (turn = value, applied immediately), press = done.
  - Encoder pulses per detent (1 to 4), dim delay (never to 120 s),
    power-off delay without a device (never to 60 min), day and night brightness, notifications (off / sender /
    full), **accent** of the interface, a two-colour gradient (Ember, Ocean, Lime, Gold, Rose, Mono: arcs, play button,
    avatars, active icons, the glow at the top of the screen), **Click**: a buzzer beep on every wheel detent and press, the same as the factory firmware (wheel 7000 / 6000 Hz by direction, press 2000 Hz, 20 ms; the
    M5Dial has no vibration motor), on by default.
  - **Update** (over the air, no computer needed): shows the saved hotspot ("Wi-Fi…" if none). Hotspot on
    (iPhone: Personal Hotspot screen open, Maximize Compatibility, 2.4 GHz only), first press = "confirm?", second
    press: Bluetooth stops and the M5Dial lists the Wi-Fi networks it sees (saved one first, then "Scan again",
    "Cancel"); turn the wheel and press to pick one. For a new network, type the password with the wheel: turn = character
    (OK, DEL, then a-z, 0-9, A-Z, space, symbols), press = add it, hold = done (DEL on an empty password goes
    back). The network that works is saved for next time (or type it in the Web UI). Then it
    reads the published version and, if it differs, downloads this platform's firmware
    over HTTPS (certificate checked against pinned roots), writes it to the second app slot, checks it and
    restarts on it. Once connected it waits for the hotspot to reach the internet (up to 20 s, the iPhone needs a few seconds) and tries the version check 3 times. Up to date or any error: it says so (with the cause and the free memory) and restarts as before. Press during "Connecting" to go
    back to the list (wrong password: it asks again).
  - **Web UI** (from the phone, no computer): press twice, pick the hotspot like for Update, then open the address
    shown on the M5Dial (`http://172.20.10.x` on an iPhone hotspot) in the phone's browser. The page changes every
    setting (same as here, plus the **page order**, LED colour, hue and brightness, and the hotspot), **exports** them as a JSON file (without the hotspot)
    and **imports** one (all values checked first: a wrong file changes nothing), **checks for and installs a firmware update** (progress shown on the page and on the M5Dial, which restarts at the end), lists the paired devices
    ("Forget": done at the next restart, Bluetooth being off meanwhile). Bluetooth is off during the session; "Done", a press on the
    M5Dial or 15 minutes without use restarts it. No password on the page: only devices on your hotspot reach it, and orders from any other web page are refused.
  - Brightness: day, night or **auto** (night between "Night from" and "Night until", 21:00 → 7:00 by default,
    from the iPhone time; unknown time = day).
  - Paired devices (name read on connection, connected one in green): "Forget" a device, or "Erase all".
    First press = "confirm?", second press = do it; turning the wheel or leaving the page cancels. The forgotten device must also
    forget "M5Dial Music" in its Bluetooth settings before pairing again.
  - **Pairing a new device**: once one device is paired, a new one is only accepted during the **first 2 minutes
    after power-on** (pairing needs no code, so a stranger nearby could otherwise pair and show fake calls or
    notifications). Already paired devices reconnect at any time. To add a phone: power the M5Dial off and on,
    then pair within 2 minutes.

## Interface

The **M5Dial Fluid** design: blue-black ground with a soft glow of the accent from the top, a two-colour accent
gradient, thin round-capped arcs, **Manrope** anti-aliased fonts (SIL Open Font License,
`tools/fonts`), status chips, page dots on the right edge after a swipe, and a curved list in Settings where rows glide
through a fixed pill.

- Spring animations (values travel to their target and settle with a hair of overshoot): progress arc, volume, LED
  brightness and hue, Settings scrolling, the notification card. Pages cross-fade with a small lift between them; the
  title slides and fades on a track change.
- Texts the Manrope fonts cannot draw (Japanese, Cyrillic...) fall back to the efont font, as before.
- Fonts: `python tools/fonts/make_fonts.py Manrope.ttf` regenerates `src/ui_fonts.h` (ASCII + Latin-1 for text,
  digits only for the large figures, to keep the flash small).
- Up to ~60 fps while animating, 4 fps at rest to save battery.
- DMA output to the screen in ping-pong bands (2 × 19 KB) in internal SRAM: the encoder and BLE stay responsive
  during the transfer.
- Every text is fitted to the round screen: long titles, names and settings rows are truncated with "…" to the
  width available at their height.

## Boot screen

While no device is connected, the M5Dial shows a logo (by default three concentric gradient arcs turning at
different speeds), its Bluetooth name and "Waiting for phone". **Press to open**: a press or tap opens the pages anyway, a swipe up / down goes straight to the next / previous page, without a phone (LEDs,
timer, clock, settings; the Music page says "No phone"). When the phone connects later, the UI stays; when it
disconnects, the boot screen comes back. Hold 2 s = power off, as everywhere. On connection from the boot screen, an accent badge pops
up with a check mark drawing itself and a ring expanding towards the edge (0.8 s), and a fade leads to the UI. The Bluetooth setup (GATT discovery) runs in the background meanwhile, so
the screen never freezes.


## Steering wheel mount (3D printed)

Made for the **GT2i PRO 70** steering wheel, reference **MR-VOL003-NN-70** (suede, black), **Ø 350 mm, 70 mm dish**,
3 spokes, 6 × 70 mm bolt circle: [gt2i.com](https://www.gt2i.com/fr/volants/73555-volant-gt2i-pro-70-peau-retournee-noirnoir-70mm-3661768522202.html).
The M5Dial sits between the **bottom spoke and the right spoke**, held by one M5 screw in each spoke's hole nearest
the hub (Ø 20). Other wheels: edit the dimensions in the Fusion 360 script (below); the earlier OMP Corsica
(95 mm dish) values are in its comments.

The print files will also be on **MakerWorld** (link coming).

### Parts to print

| File | Qty | On the bed | Supports |
|---|---|---|---|
| [`support_volant_test.stl`](hardware/support_volant_test.stl) | 1, **print it first** | flat underside | none |
| [`support_volant.stl`](hardware/support_volant.stl) | 1 | flat underside (as exported) | only from the bed under the M5Dial ring |
| [`coque_batterie.stl`](hardware/coque_batterie.stl) | 1 | floor down (as exported) | none (the top bridges 38 mm) |
| [`support_volant_lipo.stl`](hardware/support_volant_lipo.stl) | **with the LiPo shell** | instead of `support_volant.stl` (bayonet at the tube foot) | same as the mount |
| [`couvercle_batterie.stl`](hardware/couvercle_batterie.stl) | 1 | **lay it on its flat plate** | none |
| **Or, removable 16350 battery:** | | | |
| [`support_cartouche_16350.stl`](hardware/support_cartouche_16350.stl) | 1 | floor down (as exported), **instead of the shell and lid**, with `support_volant.stl` | none (the top bridges 29 mm) |
| [`cartouche_16350.stl`](hardware/cartouche_16350.stl) | 1 per battery | bottom down (as exported) | none |
| [`bouchon_cartouche_16350.stl`](hardware/bouchon_cartouche_16350.stl) | 1 per battery | end plate on the bed (plug and cover up) | none |
| [`chargeur_cartouche_16350.stl`](hardware/chargeur_cartouche_16350.stl) | optional | charging dock, base plate down (as exported) | none |
| [`couvercle_chargeur_16350.stl`](hardware/couvercle_chargeur_16350.stl) | with the dock | **upside down** (plate on the bed, lip up) | none |
| [`rondelle_m5x25.stl`](hardware/rondelle_m5x25.stl) | 2, unless you have metal ones | flat (as exported) | none |
| [`cache_ecrou.stl`](hardware/cache_ecrou.stl) | 2 | flat base | from the bed, in the washer recess only (not in the nut socket) |
| [`cache_factice.stl`](hardware/cache_factice.stl) | 1 | peg on the bed | under the dome rim |
| [`capot_ecran.stl`](hardware/capot_ecran.stl) | optional | top face on the bed (as exported) | none |

PETG or ASA (PLA softens in a car in the sun), 4 perimeters, 30–40 % infill for the mount, 3 perimeters for the
other parts. The test part (two pads joined by a bar, ~17 cm³) checks the fit on the wheel before the full print: the
30° slope of the spokes is an estimate. Before printing the caps, measure the spoke thickness too (see Design notes).

### Hardware

- M5Stack **M5Dial** (v1.1).
- LiPo **103450** (50 × 34 × 10 mm) with its protection board and a lead long enough to reach the M5Dial.
  **Or** the removable cartridge: per battery one **16350** Li-ion cell, **850 mAh** (Ø 16 × 35 mm, the cell of a
  **JNR** disposable puff, with solder tabs: + on one end, - on the other) and **2 female Dupont jumper ends** (2.54 mm, 14 mm housings, wire attached); for the holder
  **2 male Dupont jumper ends** (6 mm pins), their wires going to the M5Dial battery plug. Vape cells have **no protection circuit**:
  check they read above 3.0 V before use, and a small protection board (DW01) on the cell is safer.
  Charging dock: the **charge board of a JNR puff**, marked **SIC C023-M22 V1.5** on the back (28 × 22 mm plus an
  11 mm tab with the USB-C socket underneath,
  "188 %" display on top, red + / black - battery wires), 2 more male Dupont jumper ends and 3 M1.4 × 4-5 mm
  self-tapping screws. It charges the same
  cell it came with. **Make sure it can't heat**: unsolder the puff sensor (or its heater wires) before use.
- Per spoke (bottom and right): **M5 × 16 hex screw**, **M5 × 25 washer** (2 mm thick at most; the spoke hole is Ø 20, an M5 × 20 washer drops into it) with a 1 mm **M5 × 20 washer** on top, **M5 nut**.
  Prefer a **metal** M5 × 25 washer for driving: all the clamping force goes through it, and the printed one
  (`rondelle_m5x25.stl`) slowly gives way in a hot car.

### Assembly

1. Install the firmware for your phone or PC from the [web flasher](https://poppnn.github.io/m5dial-music/).
2. Put the M5Dial into the flat ring from the top, then screw its **clamp ring on from underneath** through the tube
   (the 3 large windows leave room for the fingers).
3. Plug the battery into the M5Dial (check the polarity), slide it into the shell through the open end, its lead
   going up through the slot in the top, then **clip the lid** on (to open it: press the 2 bumps through the side holes).
   **Removable 16350 cartridge instead** (polarity rule: **the jumper on the "+" side is +**: engraved "+" next to the
   holder pocket and on the cartridge cap, on the same side as the cartridge's wire slot). The connection sits on top
   of the cell, so the cartridge is short:
   - Holder: drop the 2 male jumper ends side by side into the pocket at the back of the holder, from above (inside
     the collar), pins towards the open end through the front lip; their wires go straight up to the M5Dial battery
     plug. Tight fit; a drop of glue if they move. Put a small **compression spring** (ballpoint pen spring, Ø 5 mm
     max, 14 mm or longer) into the round hole at the back of the holder.
   - Cartridge: solder one female jumper wire to each end of the cell, slide the cell in through the open end; both
     wires come up through the **long open slot** beside the cradle (no hole to thread), the far-end one runs back
     along the top channel; drop the 2 female ends into the cradle (sockets towards the inner end, + on the "+"
     side, wires over the back step). Then **slide the cap on**: its cover goes into the channel's side grooves and
     hides the wires, its plug enters the cell bore, and it clicks into place.
   - Swap: slide the cartridge in, cradle up and connector end first, until both side arms click (the spring pushes
     it against the hooks: no play); to remove, **pinch the two arm ends** that stick out and the spring pushes it
     out. Upside down or the wrong way round it stops against the pin tips long before any contact: don't force it.
   - Charging dock: drop 2 male jumper ends into the dock's pocket (in the bay, + on the "+" side), put a spring in
     its back hole, join the board's **red wire to the + end and black to the -** behind the board, then lay the
     board display up on its rails, tab forward, USB-C socket in the front notch and its back edge against the two
     stops, and fix it with **3 M1.4 × 4 (or 5) self-tapping screws** through its holes into the posts; press the lid
     on (the display shows through its window). Slide the cartridge in like in the car.
4. Push the shell's (or holder's) round collar into the tube from underneath (3 lugs into 3 notches) and **turn it
   35° clockwise as seen from below** until it clicks.
5. Fit the mount behind the bottom and right spokes, one screw per spoke through the hole nearest the hub: screw head
   in the hex pocket at the back of the pad, then on the driver side the Ø 25 washer against the spoke, the 1 mm
   M5 × 20 metal washer and the nut. Tighten gently (about 1 N·m: there is plastic under the screw head), then press a
   **nut cap** onto each nut, and clip the **dummy cap** into the left spoke's hole (nothing is fixed there; the
   three spokes look alike).
6. Before driving: turn the wheel lock to lock and check that nothing touches the stalks. After the first hot days, pull
   the nut caps off and tighten the nuts again.
7. Parked in winter: push the optional **screen cover** over the knob, open end first, until it rests on the mount's
   ring; pull it off by its tab. It grips the knob, so the knob may turn a little.

### Design notes

- **Pads** as wide as the spoke at their rim end minus 1 mm (they do not stick out past the spoke edges), sloped like
  the spoke (30°); on the M5Dial side each pad carries on with the same slope into the tube wall, so pads and tube
  are one body. The low end of each slope is the first layer (`PAD_MIN` 0.2 mm): the part is 30.7 mm tall.
- Pads from the GT2i front photo (scale: the 6 × 70 bolt circle): both holes **64.6 mm from the hub centre**, the
  right spoke 15.5° above horizontal (105.5° from the bottom one), spokes 46 mm wide at the hole, ~6° taper per side.
  The **30° slope is estimated** (the round holes look oval on the photo: 28 to 32°): print the test part first
  (`TEST_FIT` 1) and set `R_TILT` / `B_TILT` to what you measure. A 1 mm gap at one end of a 24 mm pad is 2.4° (gap at the
  rim end: the spoke is steeper than 30°; at the hub end: less steep).
- **Spoke thickness assumed 5 mm**, not measured on the GT2i: it only matters for the caps, which fit 4.6 to 5.2 mm.
  Otherwise set `SPOKE_T` in the CacheEcrou script and export them again; it refuses a screw that is too long or too
  short for that spoke (then change `SCREW_L`, and the screw).
- **M5Dial** centre 65.2 mm right of and 49.6 mm below the hub centre (on the bisector of the two spokes, 82 mm
  from the hub as before, so the horn button keeps its room), 27.2 mm above the part's underside
  (`DIAL_RISE`): its body goes through a flat 3.5 mm ring (Ø 45.6, 6 crush ribs), its clamp ring (Ø 51 × 5)
  goes on from underneath through the Ø 52.8 bore. The ring sits on a 3.5 mm tube with 3 arched windows (up to
  the ring) between 3 narrow pillars, kept clear of where the pads meet the tube; USB-C and the battery lead go
  through them.
- **Battery shell**: cavity 54 × 38.5 × 11 mm, long side pointing away from the hub. Quarter-turn bayonet with
  3 lugs (30° wide, 2.4 mm tall) in a groove of the tube foot, a bump under each lug clicks into a dimple. Snap-on
  lid with 2 flexible tabs; vent slots in the floor, the sides and the top (into the tube). Remove the shell to
  reach the M5Dial clamp ring. Parameters `BAT_L`, `BAT_W`, `BAT_T`, `SHELL_WALL`, `BAT_ROT`, `BAT_TWIST`.
- **16350 cartridge** (`BAT_TYPE` = 1; 0 = LiPo shell): same bayonet as the shell, but the holder rises **inside
  the tube**, 3.4 mm under the M5Dial's lowest point, its connector feet (17.7 mm behind the ring's top face, from the
  official drawing; `CLAMP_H` and `BAT_GAP` set this height). It hangs only **18 mm** below the mount (the LiPo shell: 14.2, the first cartridge:
  27). For that the holder is centred with rounded corners (it turns inside the Ø 52.8 bore for the quarter turn),
  the bayonet crown is level with its top, the lug entry notches start at the tube foot, and a notch in the tube
  foot lets the end of the cartridge out on the rim side (pinch the arms below the mount). So this mount
  (`support_volant.stl`) only takes the cartridge holder; the LiPo shell goes with `support_volant_lipo.stl`.
  The connection rides **on top of the cell**: 2 Dupont jumper ends side by side (2.54 mm pitch, 14 mm housings),
  male ones in a block of the holder right under the M5Dial (wires straight up), female ones in a cradle on the
  cartridge (sockets recessed behind a 0.6 mm lip: no exposed live contact in a pocket). Holder 42.8 × 32.5 ×
  27.6 mm; cartridge 47.2 + 1.6 mm cap, 28.7 mm wide with its arms, cell in a Ø 16.9 bore, its first 17.5 mm
  lowered under the holder block, 4 mm rounds underneath and 1 mm on top (cap to match). Two flexible side arms
  (1.5 mm, 26 mm long) click 0.9 mm hooks into **blind pockets** of the holder walls (the wall stays closed outside,
  the hook bears on a solid 2.5 mm edge); the pocket edge sits exactly on the hook's slightly undercut face, so the
  arm's spring pulls the cartridge against its stop (no end play). Pinching the arm ends over their 2.4 mm gap moves
  the hooks back about 1.15 mm, enough to release them (0.9 % bending on insertion: PETG or ASA rather than PLA). Vents:
  4 slots centred under the cell and 2 on each front flank, matched by slots in the holder floor and walls. Wires: a 4 mm
  slot opens the cell bore into the top channel over the whole length, 6.5 mm wide over the last 7 mm, and the
  cap plug is notched on that side, so the far-end wire comes up past the plug. Cap: end plate, plug in the bore (0.05 mm
  clearance), and an 11 mm cover sliding in 0.6 mm grooves of the channel walls with two 0.2 mm click bumps.
  Ejection: Ø 5.4 × 9 mm spring pocket behind the holder's back wall, centred on the cartridge's inner end (on the
  car mount it stays below the mount). No keying rib: the cradle-up, connector-first shape is the only way the
  sockets can meet the pins.
- **Charging dock**: the same pocket, clip, spring and male jumper block as the car holder on a wider base plate,
  symmetric, with a 32.4 mm wide bay on top (the base widened to match) for the **JNR puff charge board**, display
  up and readable from the front (the cartridge side) through a window in the lid. The board rests on two rails and
  **3 screw posts** (Ø 3.4, 1.1 mm pilot holes for M1.4 self-tapping screws, at its 3 holes: `HOLES`) 4.2 mm up,
  1.9 mm off-centre in the bay so the top post clears the jumper pocket (its USB-C socket is under the tab, on a
  1 mm pad, so the plug clears the cartridge end). The tab ends at the front face, so the **socket sits right at
  the edge**, through a 9.2 mm notch and a tab slot (`TAB_IN`, `TAB_OFF`, `DISP` if your board differs); two stops
  behind the board take the plug's push, the wires join behind it; the push-on lid has a tongue that fills the slot
  above the tab and holds it down.
- **Washers**: Ø 25 × 2 mm, Ø 5.5 hole, against the spoke, then a 1 mm metal M5 × 20 washer and the nut.
  **Nut caps**: low dome Ø 28.8 × 10 mm pushed onto the nut (hex socket 8.1 mm across flats) over both washers
  (stepped recess: Ø 25.6 × 2.3, then Ø 20.8 up to 3.3); an M5 × 16 screw ends inside it. **Dummy cap**: the same dome,
  same size, with a peg split into 4 fingers that clips into the Ø 20 hole (hook 0.3 mm under the 5 mm spoke). Source
  [`hardware/fusion/CacheEcrou`](hardware/fusion/CacheEcrou): `NUT_AF` 8.0 if too loose, 8.2 if too tight.
- **Screen cover** (optional, keeps damp and frost off the screen): covers the knob and the screen only, Ø 55.4 × 17.2 mm
  plus a 5 mm tab. It rests on the mount's flat ring, 0.6 mm above the glass; 3 bumps grip the Ø 50 knob. Not tried yet:
  `BUMP` 0.7 if too loose, 0.5 if too tight, in [`hardware/capot/capot.py`](hardware/capot/capot.py) (plain Python: run it to
  rebuild the STL).
- **Source model**: Fusion 360 script [`hardware/fusion/SupportVolant`](hardware/fusion/SupportVolant). Utilities ›
  Add-Ins › Scripts › "+" › pick the folder › Run. Dimensions are user parameters (Modify › Change Parameters);
  run the script again, then export the STLs. `TEST_FIT` = 1 builds the test part, 0 the full mount. **Start from a new
  design** when you change wheels: a document made for another wheel keeps its old dimensions.

## Build

```bash
pio run -e m5dial -t upload    # iPhone ; -e android or -e windows for the other firmwares
pio run -d headlights -t upload  # headlights relay (ESP32-C3)
```

## Roadmap

To do next (owner's list):

- [ ] **GT2i PRO 70**: print the test part, check the 30° slope, measure the spoke thickness.
- [ ] **GT2i PRO 70**: print and fit the mount, washers and caps, then check the stalks lock to lock.
- [ ] Try the screen cover on the knob.
- [x] OMP wheel: print the new mount, battery shell and lid; bayonet and lid clicks, 38 mm bridge of the shell top, thin low
      end of the pads: all fine.
- [x] OMP wheel: mount it, lock to lock: the stalks and the bottom spoke are clear.
- [x] OMP wheel: print the flatter nut caps and the dummy cap.
- [x] Release **v1.2.0** (three firmwares, M5Dial Fluid interface).
- [ ] Test the **Android** firmware with Gadgetbridge (does it accept "Bangle.js M5Dial", track info, notifications,
      calls).
- [ ] Test the **Windows** firmware with the PC app (`tools/windows`).
- [ ] Publish the print files on **MakerWorld** and add the link here and on the web flasher.
- [ ] Add photos to `docs/img/` (wheel, pages, mount).
- [ ] Later: battery level (needs a voltage divider to an ADC pin).
- [ ] Later: **ENV III** sensor (temperature, humidity, pressure) on the Port A connector.
- [ ] Later: **IMU** (motion sensor), e.g. to keep the screen upright or detect bumps.

## License

[MIT](LICENSE).

## Notes

- The ESP32-S3 has no Bluetooth Classic: A2DP / AVRCP are impossible, hence AMS (BLE).
- AMS does not send album art: title + artist are shown instead.
- Android and Windows have no built-in BLE service for track info: Gadgetbridge (Android) and the PC app (Windows)
  fill that gap with the Bangle.js text protocol (`src/gb.cpp`).
- Encoder pulses per detent: 2 on this M5Dial; adjust in Settings › Wheel if one detent does not give one step.
- Code: `src/main.cpp` (loop, gestures, pages), `ble_phone` (AMS + HID + CTS), `ancs` (calls, notifications), `gb` (Gadgetbridge / PC app lines),
  `govee`, `display` (DMA rendering), `encoder` (wheel on the PCNT hardware counter), `webui`, `ota`, `clock`, `power`, `settings` (NVS), `pages/` (one file per page).
  Settings defaults: `src/config.h`. Code comments are in French.
