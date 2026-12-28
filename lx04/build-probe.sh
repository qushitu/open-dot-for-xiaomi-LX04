#!/usr/bin/env bash
set -euo pipefail
project="$(cd "$(dirname "$0")" && pwd)"
dev="${LX04_BUILD_ROOT:?Set LX04_BUILD_ROOT to your device-specific linux-dev folder}"
work="$(dirname "$dev")"
build="$dev/build-probe"
test ! -e "$build"
mkdir -p "$build/rootfs"/{bin,sbin,usr/bin,usr/sbin,proc,sys,dev,run,tmp,root,lib/modules,lib/firmware,vendor}
r="$build/rootfs"
cp "$dev/busybox-1.37.0/busybox" "$r/bin/busybox"
for app in sh mount mkdir mknod mdev cat sleep echo ifconfig ip ln insmod ls dmesg reboot poweroff hexdump uname dd stty udhcpc; do
    ln -s busybox "$r/bin/$app"
done
ln -s ../bin/busybox "$r/sbin/mdev"
install -m755 "$project/src/init" "$r/init"
install -m755 "$project/src/wifi-init" "$r/bin/wifi-init"
arm-linux-gnueabihf-gcc -O2 -Wall -Wextra -static "$project/src/fbprobe.c" -o "$r/bin/fbprobe"
for name in mtinit mtdaemon; do
    install -m755 "$dev/openmttools/bin/$name" "$r/bin/$name"
    arm-linux-gnueabihf-strip "$r/bin/$name"
done
for name in wmt_drv.ko wmt_chrdev_wifi.ko wlan_drv_gen2.ko; do
    cp "$dev/hardware/modules/$name" "$r/lib/modules/"
done
for name in ROMv2_lm_patch_1_0_hdr.bin ROMv2_lm_patch_1_1_hdr.bin WIFI_RAM_CODE_8167 WMT_SOC.cfg; do
    cp "$dev/hardware/firmware/$name" "$r/lib/firmware/"
done
ln -s ../lib/firmware "$r/vendor/firmware"
ln -s lib "$r/system"
if [ -d "$dev/tinyalsa/build-static" ]; then
    for tool in tinycap tinyplay tinymix; do
        if [ -x "$dev/tinyalsa/build-static/$tool" ]; then
            install -m755 "$dev/tinyalsa/build-static/$tool" "$r/bin/$tool"
        fi
    done
fi
# /dev/console is required before PID 1 runs.
sudo -n mknod -m600 "$r/dev/console" c 5 1
sudo -n mknod -m666 "$r/dev/null" c 1 3
(
    cd "$r"
    find . -print0 | sort -z | cpio --null -o --format=newc --owner=0:0 > "$build/rootfs-initramfs.cpio"
)
(
    cd "$build"
    "$work/build/magiskboot" unpack "$work/firmware-safe/boot_a.img"
    # Use the device-specific original kernel, and change its verified single marker.
    python3 "$project/patch-kernel.py" kernel kernel
    cp "$build/rootfs-initramfs.cpio" ramdisk.cpio
    "$work/build/magiskboot" repack "$work/firmware-safe/boot_a.img" lx04-linux-probe.img
    test "$(stat -c%s lx04-linux-probe.img)" -eq 16777216
    sha256sum lx04-linux-probe.img
)
