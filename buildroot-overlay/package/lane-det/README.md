# DongshanPi lane detection

Build the SD image with `make CONF=k230_canmv_dongshanpi_lane_det_defconfig`.
This profile targets the LPDDR4-2667 board, GC2093 camera and ST7701
480×800 DSI panel used in the original application setup.

Weston starts the Qt viewer automatically, including on boards with no input
device. The viewer starts live detection on the first available GC2093 ISP
channel. The camera selector lists the ISP outputs in channel order, using
their current V4L2 device names. Use the desktop icon to reopen the viewer
after closing it, or select a video file in the viewer. The display uses the
Wayland Qt platform plugin, the Weston DRM backend and the Pixman renderer.

For the native V4L2/DRM overlay, run these commands from the serial console
or an SSH session. Weston and the native application both need DRM master.

```sh
/etc/init.d/S99weston stop
lane_det_mutiThread
# Press q to quit the preview, then restore the desktop.
/etc/init.d/S99weston start
```

The native application uses video channel 1 for preview and channel 2 for
detection. Both executables install in `/usr/bin`. Weston writes its startup
log to `/var/log/weston.log`, and the ISP service writes to `/tmp/isp.err.log`.
