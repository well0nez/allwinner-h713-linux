# `rootfs/kodi/` - Debian's Kodi with one fix

`build-kodi.sh` builds Debian trixie's `kodi-bin` again with the patches in `patches/`. The image of the profile `desktop` installs
that package in place of Debian's; `kodi`, `kodi-data` and everything else stay Debian's.

| | |
|---|---|
| why | Kodi 21.2 leaks kernel memory while it plays a video through VA-API: about 35 objects per second with a 25 fps video on the 60 Hz panel. The owner of an L018 saw Kodi killed for lack of memory after about eight hours ([issue #24](https://github.com/well0nez/allwinner-h713-linux/issues/24)) |
| patches | `0001`: `CRendererVAAPIGLES::AfterRenderHook()` makes an EGL fence after every render and overwrote the one before, so every frame shown more than once left one behind. Now it destroys the old one first, as Kodi's own `master` and `Piers` branches do. Kodi's `Omega` branch (21.x), which Debian ships, does not |
| measured | HY310, 31.12.2026 and 01.01.2027, 25 fps H.264 in a loop: DRM sync objects held by `kodi.bin` +34.6 per second with Debian's package, 0.0 with the patch; 0.0 paused and after seeking, no growth with HEVC. Not measured: eight hours in one go, other boards |
| version | `<Debian's>+0h713.<n>`. It sorts above Debian's package and below a rebuild (`+b1`) or a security update (`+deb13u1`) of it, so `apt upgrade` on the device takes Debian's update when one comes. That update has the leak again unless Debian fixed it |
| build | On the host, with `podman`: the script starts a container `debian:trixie` of its own (the build container is Ubuntu, Kodi links Debian's libraries) and removes it afterwards. About a quarter of an hour with six jobs. It ends with a comparison against Debian's package: same files, same libraries. `release/build-all.sh` runs it as step 6e and keeps the result as long as this directory is unchanged |
| a new Kodi in Debian | the script stops and names the version: set `KODI_VER`, `H713_REV=1`, and see whether the patch is still needed. An image build with the old package stops too, in the bootstrap or in the acceptance check `kodi: kodi-data and kodi are Debian's of the same version` |
| licence | Kodi is GPL-2.0-or-later (Debian's `copyright` in the image has the details), the patch too. The source is Debian's source package `kodi` of the version before `+0h713`, plus `patches/` and `build-kodi.sh`; the image carries those two under `/usr/local/share/doc/kodi-h713/` |
