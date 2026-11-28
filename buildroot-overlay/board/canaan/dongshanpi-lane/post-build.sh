#!/bin/sh
set -eu
target=$1
board_dir=$(dirname "$0")
# eudev handles device events. The vendor overlay installs an mdev init script.
rm -f "$target/etc/init.d/S01mdev"
# Release DRM master after the one-shot panel init and before Weston starts.
sed -i 's/^    vo_init &$/    vo_init/' "$target/etc/init.d/S31canaan_isp"
install -D -m 0755 "$board_dir/S99weston" "$target/etc/init.d/S99weston"
install -D -m 0644 "$board_dir/weston.ini" "$target/etc/xdg/weston/weston.ini"
install -D -m 0644 "$board_dir/qt-lane.sh" "$target/etc/profile.d/qt-lane.sh"
install -D -m 0644 "$board_dir/qt_file.png" "$target/usr/share/pixmaps/qt-lane.png"
