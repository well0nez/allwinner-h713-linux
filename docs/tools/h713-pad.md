# h713-pad - a gamepad as a keyboard

A Bluetooth gamepad shows up as an input device with buttons and sticks, which the launcher ([h713-keys](h713-keys.md)), the
[settings page](h713-settings.md) and Kodi do not read (Kodi needs a joystick add-on for that). `h713-pad` finds a gamepad,
takes it exclusively (`EVIOCGRAB`) and emits keys on a virtual keyboard named `h713-pad` (uinput). `h713-keys` and `h713-settings`
read that keyboard the way they read the IR receiver; Kodi sees an ordinary keyboard. A pad is paired in the settings page's Bluetooth area.

| Pad | Key | Where it counts |
|---|---|---|
| d-pad, left stick | the arrows | menus, the launcher, Kodi; a held direction repeats at the key repeat of `keys.conf` (default 25 a second after 600 ms) |
| A (the right button) | `KEY_ENTER` | OK |
| B (the bottom button) | `KEY_BACK` | back |
| Home | `KEY_HOMEPAGE` | the launcher where `keys.conf` `launcher_keys` names it, else Kodi's Home screen |
| Minus | the launcher key, when `keys.conf` `launcher_keys` names a key other than `KEY_HOMEPAGE`; else nothing | the way into the launcher where Home is Kodi's |
| Plus | `KEY_MENU` | Kodi's context menu |

The buttons are named by position, as the kernel's `hid-nintendo` reports them. `/etc/h713/pad.conf` changes a button
(`a = KEY_ENTER`; `none` takes the key away); the file lists the buttons and the keys. A held arrow or volume key repeats as repeated presses made by the daemon, at the rate of `repeat_rate` and after the delay of
`repeat_delay` in `/etc/h713/keys.conf` (the one setting for the remote and a keyboard too, `h713-repeat`; read when the
daemon starts): the compositor and Kodi would repeat a held key at their own rate and speed a held list up. The stick presses a direction above half
its travel and lets go below a third. A direction held by the d-pad and the stick together stays down until both let go. A pad
that goes away releases what it held. Several pads can steer the keyboard at once. The motion-sensor node of a pad ("... (IMU)")
is never taken.

```
h713-pad            # the daemon (h713-pad.service); it needs /dev/uinput
h713-pad list       # the gamepads found now: event node and name
```

**Needs `CONFIG_INPUT_UINPUT`** in the kernel (the A1 board defconfig has it); `h713-pad.service` is skipped without
`/dev/uinput`. The tests (`userspace/h713-pad/tests`, stdlib only) run the translation, the detection and the daemon over a FIFO
and a file in place of the pad and `/dev/uinput`.
