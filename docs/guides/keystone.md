# Keystone

A projector that does not stand square to the wall throws a trapezoid. The vendor's firmware corrects that
by warping the picture before it is projected, and so does this: `h713-warp` bends the HDMI picture into a
quadrilateral on the Mali-G31, and `h713-keystone` can drive that quadrilateral from the projector's own
tilt sensor. This page is the whole chain - the first half for whoever wants a rectangle on the wall, the
second for whoever wants to know what it costs. The comfortable way to set it is the
settings page on the wall, with the remote ([settings guide](settings.md), Keystone), or the web page
([settings-page.md](settings-page.md)); everything below is what the pages send.

## The four corners

Eight numbers, two per corner, in per-mille of the panel, **positive inward**. 0 leaves a corner where it
is; 150 pulls it a seventh of the way towards the middle of the picture.

```
h713-warp ctl keystone set tl x 150     # absolute, 0..1000
h713-warp ctl keystone nudge tl x -10   # relative, -1000..1000
h713-warp ctl keystone reset            # all eight back to 0
h713-warp ctl status                    # the eight values and where the corners land
```

`tl tr bl br` are the corners of the projected picture **as you see it on the wall** - verified on the
HY310 on 22.09.2026 by pulling `tl` in and looking at which corner moved. `x` and `y` are the two
directions. Every change is clamped and written to `/etc/h713/warp.conf` at once, whole and atomically, so
it survives a reboot.

**The clamp** is the vendor's own: the `x` of a corner is limited by the corner at the other end of its row
(`tl` by `tr`, `bl` by `br`), the `y` by the one at the other end of its column, and the two together may
not exceed 1000. So the picture can never be pulled past its own width or height. When a value runs into
that limit, **the value being set gives way and the partner keeps what it has** - which is how a key press
behaves on the vendor's remote, and what `h713-warp ctl keystone set` answers with
`(clamped against the corner at the other end)`.

## The matrix

The eight insets become a projective homography - the vendor's own `getKeyStoneMatrix`, ported function by
function and tested against it. The four panel corners are mapped onto the four inset corners, in the
vendor's slot order, and every intermediate value is rounded through float32 exactly where the vendor's is,
so the same eight numbers give the same matrix bit for bit. Two refusals are the vendor's too, and both
keep the picture that is on the wall: a solve that would put a corner outside the panel leaves the previous
matrix standing, and so does a degenerate quadrilateral - two corners in the same place - which would
otherwise divide by zero. Each is one line in the journal.

## By hand, or by itself

**By hand** is the four corners above, or the drawing on the settings page. Nothing moves them afterwards.

**By itself** is `h713-keystone`. It reads the SC7A20 accelerometer on `twi1` (kernel patch `0162`, the
node probes as `iio:device2` named `sc7a20`), turns the tilt into the vendor's two angles, runs the
vendor's own corner geometry and pushes the eight values in. Three poses on the bench on 22.09.2026 decided
the axis map, which is why it is a configuration key and not a device-tree claim: pitch is raw `+y`, roll
raw `-x`, vertical `+z`. Out of the box it corrects against the **ideal level pose** (0, 0, 1 g) - which is
what the vendor's own chain does on a unit whose factory jig value (`GsInitXYZ`) is missing, as it is on this
HY310 - and every result line says so: `reference ideal (0, 0, 1 g) - h713-keystone reference refines it`.
A reference taken by hand refines it:

```
h713-keystone reference      # optional: with the projector on a surface a spirit level has passed
h713-keystone once --apply   # the eight insets for the tilt it has right now
h713-keystone status         # configuration, sensor, reference (ideal or file), whose values the warp carries
```

The reference is stored in `/etc/h713/keystone-ref` in the vendor's units, with the axis map it was taken
under, and `reference` prints the pose's offset against the ideal - on a level surface that is the sensor's
mounting offset, the number that says how far the ideal is from the truth on this unit. A pose more than 45
degrees off flat is refused - that is the vendor's own gate - and so is a reference from another axis map,
because its numbers describe a different pose; a refused file is said once in the journal, the automatic
corrects against the ideal meanwhile, `status` says `reference  refused (why)` and the settings page's strip
`ref refused`, until `reference` is taken again. A reference taken at first boot would be wrong: the
projector rarely stands where it throws (Marco, 23.09.2026), so nothing asks for one.

### After a move, once - and the gate

`h713-keystone watch` is what the unit `h713-keystone-auto.service` runs, and it is **not a control loop**.
Nothing happens while the projector stands still, whatever a hand has set. When the tilt changes by more
than `move_degrees` (3) and the readings have then been still within `settle_degrees` (1) for
`settle_seconds` (2), the automatic runs **once**:

| `after_move` | what happens after a move |
|---|---|
| `off` (the shipped default) | the move is logged, nothing is applied |
| `keystone` | the automatic runs once |
| `keystone+focus` | the automatic runs once, then `focus_command` (`h713-autofocus run`) |

That is the gate: a keystone set by hand stays until the projector is moved again. `h713-keystone status`
says whose values are standing - `keystone by  auto` when they are the last automatic set untouched,
`manual` when a hand has changed them since. The comparison is against `/var/lib/h713-keystone/last-auto`,
which is what the automatic wrote last.

The key lives in `/etc/h713/keystone.conf`; the settings page's "After a move" buttons write it and restart
the unit.

A knock is not a move: when the projector comes to rest where it was, nothing is applied (since 31.12.2026). And a projector that
is switched on where it stands is never moved, so nothing would correct it: `at_start = on` in the same file adds one run when the box
starts. It is off as shipped and does nothing while `after_move = off`.

### The calibration mask

```
h713-warp ctl test mask tl      # the mask with tl marked
h713-warp ctl test off          # back to the picture
```

A grey field with a white frame, a circle with a crosshair and a centre dot, the marked corner ringed, and
four labels reading `tl x 210/740  y 312/1000` - value and the most that corner may still take - plus the
zoom. It needs no source plugged in, which is the point. While the mask is up, `keystone set` and
`keystone nudge` mark the corner they touch.

## The zoom is part of the same matrix

`h713-warp ctl zoom PERCENT` (10 to 100, 100 = none) makes the picture smaller about its own centre,
inside the keystone: the panel's square, scaled by the percentage, is carried through the keystone's own
homography, and the four corners that come out are clamped the vendor's way and solved as one matrix. So
the zoomed picture keeps the keystone's perspective and stays a rectangle on the wall. Until 06.10.2026
every corner was pulled in by `(100 - percent) * 5` per-mille instead; on a skewed keystone that turned the
picture as it got smaller.
There is no second pass and no second cost: at 60 per cent the picture is smaller on the wall, sharp, and
nothing is cut off.

The display firmware's own "zoom out" was retired on 23.09.2026. Measured at the DE's picture scaler, a
destination window smaller than the frame left the ratio at unity and the firmware put the top left crop
into it: that scaler only enlarges. The vendor shrinks with the GPU inside the keystone matrix, and so do
we. What is left of the firmware's is the magnifier, `h713-tv ctl zoom in F`, and it is refused while the
warp draws, because then the plane does not show the ring at all.

## What it costs

Since 23.09.2026 the warp renders **NV12 onto the video plane**, not RGB onto the primary one: two passes,
luma at full size and chroma at half, through the same matrix and with no colour arithmetic at all. That is
the channel the firmware runs its nine picture controls on, so brightness, contrast and the rest act on the
warped picture exactly as on the ring. Measured on the HY310, same stream, one minute each:

| | RGB on the primary plane | NV12 on the video plane |
|---|---|---|
| `h713-warp` CPU | 9.5 % | 12.9 % |
| `h713-tv` CPU | 4.3 % | 2.1 % |
| system busy (four cores) | 35.2 % | 39.9 % |
| GPU clock | 600 MHz 83 %, 696 MHz 17 % | 432 MHz 73 %, 600 MHz 8 %, 696 MHz 17 % |
| SoC / GPU zone over the minute | 57.6 to 58.6 C, rising | 57.7 to 55.6 C, falling |
| frames | 59.4 fps, 0 dropped | 59.4 fps, 0 dropped |
| bytes per frame, read + write + scanout | 4.15 + 8.29 + 8.29 = 20.7 MB | 4.15 + 3.1 + 3.1 = 10.4 MB |
| the nine picture controls | do not act | act |

The three target buffers cost 24.9 MB of CMA. With all eight values 0 and the zoom at 100 none of this
happens: the daemon does not open the render node, and the picture path is the one a fresh image has.

## The latency, and why

Since 11.10.2026 (kernel patch 0255) the warp adds **no frame** of its own: the display driver hands the
slot on that the capture finished at the last frame boundary (its own write index, not the firmware's
pointers), the slot is whole for two more frame periods, and the warp draws it at once (`hold off`, the
default). What follows is the story of the frame it used to add, and why `hold on` is still there as the
self-check's control for a kernel from before 0255.

The warp added **one frame, 16.8 ms**, on purpose. The display firmware handed a ring slot on before it had
finished writing it: measured through `/dev/mem` on 22./23.09.2026, the bottom line of a published slot
still changed up to 11.5 ms after the publish and the middle up to 8.5 ms. A raster display never notices,
because it reaches those lines later than the writer does; the GPU reads the whole slot in a millisecond
and mixed the previous frame's bottom under the new frame's top - vertical lines on fast motion. A fixed
wait of 4 ms covered the median and not the tail. So the warp keeps a slot back and draws the one from the
previous vsync: by then the write is over, and the next write into that slot begins no earlier than 33 ms
after its publish (5 % at 34.4 ms, median 39.6). A held slot older than 28 ms is given back undrawn - a
dropped frame, never a torn one - which is what happens when something stalls the loop.
`h713-warp ctl hold on` is that old timing; since 0255 it is the self-check's control, not a setting - with 0255 it would read the slot up to 36 ms after its boundary, when the capture is back writing it.

## The self-check

```
h713-warp ctl check 900      # then wait 20 s
h713-warp ctl status         # "check   900 frames, 0 with differing rows"
```

Every third slot is drawn a second time into a scratch buffer 4 ms after the first draw and compared in 32
sampled rows. A row that differs was read out of a slot the firmware had not finished writing. Zero
differing rows over a few hundred frames of motion is the pass; a band of differing rows at the bottom is
the source race. Measured with the settings page polling: 900 frames, 0 differing, 0 late samples, worst
frame 4.5 ms. The control run with `hold off`: 106 of 212 frames differed. On the `v0.95-beta` image as
installed, twice: 300 frames, 0 differing.

The check costs frames while it runs: the second draw and its readback hold the loop long enough that
the next held slot is often past the 28 ms and is skipped - `stale slots skipped` on the status line grows
by about 1.6 per checked frame and the rate drops to about 30 fps for those seconds. Skipped is dropped,
not torn. It is a diagnostic; it ends by itself.

This is the way to check tearing without standing in front of the wall. `ctl trace N` logs the next N
dequeues with their timestamps, the gaps between pumps and any slow phase.

## Without a signal

`h713-tv` refuses `warp claim` while there is no signal, and releases the warp when the signal goes: the
ring would keep handing out its last frame and the warp would go on drawing it, so the wall would freeze.
The page "No signal on HDMI" comes up instead (the console on an image without `h713-osd`), the daemon falls
back to bypass and waits on the capture node's event, and the warped picture is back about 0.2 s after the signal
is, with no straight picture in between (17.10.2026, [h713-warp](../tools/h713-warp.md)).

## Open points

**Edge blending.** Done (27.09.2026). The vendor softens the edges of the warped quadrilateral (its
`draw_edge` pass: a ring of about 6 panel pixels that keeps 20/255 of the picture at the very edge and
ramps up linearly). `h713-warp` does the same: `edge = 4` in `/etc/h713/warp.conf` (the vendor's width, the
default), `h713-warp ctl edge N`, 0 for the old hard edge. Judged on a dark wall on 02.10.2026: a soft border
at `edge = 4`, a hard one at 0, and 59.5 fps either way (`doku/134` A2). Since 11.10.2026 it is drawn as the
vendor draws it, a blended ring over the picture, instead of inside the picture shaders - that halved and
more the GPU's time per frame (6.1 to 1.8 ms, `doku/201`); the pixels are the same within 1 LSB (host test T1d).

**The throw ratio.** The automatic computes with 0.8176, the ratio implied by the optics constants in the
device's own `camprjspe.ini`, because nobody has measured this projector with a tape. If the real ratio
differs, every automatic correction is too strong or too weak by that factor. `throw_ratio` in `/etc/h713/keystone.conf` takes a
measured number - image width divided by distance - and the correction scales with it. Setting corners by
hand is unaffected.

Details: [h713-warp](../tools/h713-warp.md), [h713-keystone](../tools/h713-keystone.md),
[settings-page.md](settings-page.md), and the device readings behind every number above.
