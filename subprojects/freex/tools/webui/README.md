# freex settings (web UI)

A settings page for the Free2 / Free3 with the freex firmware (fw `0x0011` or later). It talks to the
keyboard over USB (Web Serial); nothing is installed, nothing is sent anywhere.

## Use

1. Open `index.html` from this folder in **Google Chrome or Microsoft Edge** (Linux, Windows, macOS). A double
   click on the file is enough (`file://`); no server is needed.
2. Plug the keyboard in with a USB cable and press **Connect**, then choose it in the list.
   Next time the page connects by itself if that keyboard is the only one plugged in.
3. Change what you like, then press **Write to device**.

If the browser cannot connect (no Web Serial, or access refused: Firefox, Safari, some company setups), the
page says so, and it can still be used as a **settings file editor**: see below.

### Without a USB connection: edit a settings file

On the start page, under "Edit a settings file", choose the model (Free3 / Free2; the Free2 has no third key)
and **Open a file…** (a file saved by this page or by `tools/fxctl.py config get FILE`) or **Start from the
default settings**. The editor is the same; the bottom bar counts the changes not saved yet, and **Save file**
saves them (the browser's download). Keyboard-only things are not shown (writing, the profile in use,
brightness, battery); the body colour only changes the picture here.

To put the file on the keyboard: open the page in Chrome / Edge, connect, **Import** the file and **Write to
device**; or `python3 tools/fxctl.py config set FILE`. In a browser that can connect, **Connect…** in the
file editor connects a keyboard and keeps the settings being edited, ready to write.

### Linux: permission for the serial port

If the port cannot be opened, your user may not have access to serial devices. Either add yourself to the
group that owns them (Arch, Fedora, Debian, Ubuntu: `dialout`; some systems use `uucp`), then log out and in:

    sudo usermod -aG dialout $USER

or allow the logged-in user to use this keyboard only, with a udev rule:

    echo 'SUBSYSTEM=="tty", ATTRS{idVendor}=="4c4a", ATTRS{idProduct}=="4658", TAG+="uaccess"' |
        sudo tee /etc/udev/rules.d/70-freex.rules
    sudo udevadm control --reload && sudo udevadm trigger

The port can also be busy if another program (another browser tab, `tools/fxctl.py`, a terminal program)
has it open.

## The settings

The keyboard has 4 **profiles**. Each profile gives every key its own actions and keycap light. The tabs above
the picture choose the profile you edit; the green dot marks the profile the keyboard uses now, and
**Use on device** switches the keyboard to the profile you are looking at (for the current host).
Click a key in the picture to edit it. Holding it down in the picture shows its light as the keyboard
would (the key-down colour, then the fade after the release).

### Actions

A key can do something on four triggers:

- **Press**: follows the key: down while the key is down, up when it is released, without delay. Can be
  used together with the others.
- **Tap**: a short press, released before the hold time. If a double tap is set too, a tap waits for the
  double-tap time first.
- **Double tap**: two taps within the double-tap time.
- **Hold**: the key is held longer than the hold time. Without a hold action a long press is a tap.

**Timing**: the hold time (default 200 ms) and the double-tap time (default 250 ms) of this key; empty =
default.

What a trigger does:

- **Keyboard key**: click the key button, then press the key on your computer's keyboard; modifier keys held at
  the same time are recorded too. Pressing only modifier keys and releasing them records "modifiers only".
  Keys the browser cannot catch (for example the Windows key or Print Screen on some systems) can be chosen
  from the list next to the key button. The key is the physical key position (a US key name is shown); what it
  types depends on the computer's keyboard layout.
- **Media key**: volume, playback, screen brightness, browser back / forward, or any HID consumer usage by its
  code (Other).
- **Mouse button**: one or more buttons, held while the trigger is held.
- **Mouse move / scroll**: a move (X, Y), a wheel and a horizontal scroll step (-127..127). With an interval the
  step repeats while the key is held; 0 = once.
- **Switch profile**: the next profile, a given profile, or a profile only while the key is held.
- **Macro**: a list of steps: tap / press down / release a key, media key, mouse button, mouse move, a click or
  touch at a screen position, or wait. Play once (a number of times), repeat while held, or start / stop on
  each press. A macro can have up to about 200 steps in total over all keys.
- Advanced (for tablets and phones): **click at a screen position**, **touch at a screen position**, **swipe**.
  Positions are 0..32767 from the left / top edge to the right / bottom edge of the screen.

### Keycap light

- **Off**, **Always on** (one colour), **On press** (lit while the key is down, then it fades out), or
  **Custom** (any colour for key up and for key down).
- Each colour has a **brightness** (the slider or the number after the colours, 1..100 %, as the eye sees it: 50 % looks
  half as bright). The settings keep only the resulting RGB value, so a very low brightness can shift the
  colour a little (each channel is 0..255). The device brightness (below) applies on top.
- **Fade out**: after the release, the light goes from the key-down colour back to the key-up colour in this
  time (0..10000 ms).
- **Lights off** (all profiles): the keycap lights fade out after this long without a key press, to save the
  battery; any key brings them back.
- **Brightness** is set on the keyboard only: hold the power button and press k1 (see "Using the keyboard"
  below). The page shows the current steps. The picture always shows the colours at full brightness, and a
  dim colour as less light.

### Writing, import, export, reset

- Changes stay in the page until **Write to device**; the bar at the bottom counts them. The settings are sent
  first and switched over at the end in one step: if the cable is pulled while writing, the keyboard keeps
  its previous settings. If the keyboard refuses a setting, the page shows which one.
- **Export** saves the settings as JSON, the same form as `tools/fxctl.py config get`, so the file can also be
  written with `tools/fxctl.py config set FILE`. **Import** loads such a file into the page (write it to
  use it).
- **Reset to default** makes the keyboard forget its settings (built-in: keys a, b, c, no lights). It asks
  first.
- **Body colour**: the colour of your keyboard, for the picture. It is stored on the keyboard (not part of the
  settings, so import / reset keep it).
- The Free2 has two keys: its third key is not shown, and its stored values are kept as they are.

### Using the keyboard (the power button)

The page **Using the keyboard** (**Keyboard guide** in the top bar, or `index.html#guide`) shows these with
pictures; it needs no connection. The power button itself cannot be given a key action.

| Gesture | Does |
| --- | --- |
| power, short press | next profile (its mode light blinks white 3 times) |
| power held 3 s, then released | off (a red bar grows; refused on USB power: two red blinks) |
| power + k1, released within 3 s | brightness mode: k1 darker, k2 brighter, power switches mode lights / keycap lights; ends after 3 s idle, saved |
| power + k1 held 3 s | Bluetooth pairing for the current slot (blue bar, blue blinks while waiting, two green blinks when paired) |
| power + k2 | battery level while held (one light per 25 %: green / amber / red) |
| any key while resting on USB power | battery level; a second press while it shows wakes the keyboard (neither is typed) |

## Files

- `index.html`, `style.css`, `favicon.svg`: the page.
- `app.js`: the UI (state, rendering, events; device and file editing modes, the guide `#guide`).
- `config.js`: config blob <-> JSON, the same as `tools/fxconfig.py`.
- `lights.js`: the keycap light behaviour, the same integer math as `src/freex/lights.cpp`.
- `proto.js`: the configuration protocol (`src/freex/proto.hpp`) over Web Serial.
- `device.js`: the picture of the keyboard (SVG).
- `i18n/ja.js`: the Japanese texts (keyed by the English text).

No build step and no libraries. `meson test` (`tests/check_webui.js`) checks `config.js` against
`fxconfig.py` (same bytes, same JSON, same error places) and `lights.js` against the firmware code (a table of
light frames written by `tests/lights.cpp`).
