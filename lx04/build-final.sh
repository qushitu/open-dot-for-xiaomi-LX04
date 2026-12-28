#!/bin/bash
set -euo pipefail
project="$(cd "$(dirname "$0")" && pwd)"
dev="${LX04_BUILD_ROOT:?Set LX04_BUILD_ROOT to your device-specific linux-dev folder}"
work="$(dirname "$dev")"
build="${LX04_FINAL_BUILD:-$dev/build-final}"
test ! -e "$build"
mkdir -p "$build"
r="$build/rootfs"
b="$build/initramfs"
mkdir -p "$r"/{bin,sbin,usr/share/lx04,proc,sys,dev,run,tmp,root,etc/lx04,lib,vendor}
mkdir -p "$b"/{bin,sbin,proc,sys,dev,newroot}
cp -a "$dev/build-probe/rootfs/lib/." "$r/lib/"
ln -sfn ../lib/firmware "$r/vendor/firmware"
ln -sfn lib "$r/system"
for dest in "$r" "$b"; do
    install -m755 "$dev/busybox-1.37.0/busybox" "$dest/bin/busybox"
    for app in sh mount umount mkdir mknod mdev cat sleep echo ifconfig ip ln insmod ls dmesg reboot poweroff hexdump uname dd stty udhcpc switch_root cp mv rm chmod grep tail date sync ps kill nc tar ping sha256sum setsid nohup df mountpoint; do
        ln -sfn busybox "$dest/bin/$app"
    done
    ln -sfn ../bin/busybox "$dest/sbin/mdev"
done
for name in fbprobe mtinit mtdaemon tinymix; do
    install -m755 "$dev/build-probe/rootfs/bin/$name" "$r/bin/"
done
for name in tinycap tinyplay; do
    install -m755 "$dev/tinyalsa-1.1.1/utils/$name" "$r/bin/"
done
for name in wpa_supplicant wpa_cli; do
    install -m755 "$dev/wifi-build/wpa-2.11/wpa_supplicant/$name" "$r/bin/"
done
for name in wifi-init audio-init udhcpc-script; do
    install -m755 "$project/src/$name" "$r/bin/"
done
install -m755 "${LX04_VOICE_BUILD:-$dev/voice-build}/lx04-voice" "$r/bin/"
cp "${LX04_VOICE_BUILD:-$dev/voice-build}/ui/"*.raw "$r/usr/share/lx04/"
install -m755 "$project/src/init-final" "$r/init"
ln -sfn /run/resolv.conf "$r/etc/resolv.conf"
install -m755 "$project/src/init-boot" "$b/init"
# Recovery has physical serial access even if the persistent root fails.
sed -n '/mount -t configfs/,$p' "$project/src/init" | sed '/cat \/run\/display.log;/s/cat \/run\/display.log;//' | { printf '#!/bin/sh\n'; cat; } >"$b/recovery"
chmod 755 "$b/recovery"
if [ ! -e "$b/dev/console" ]; then sudo -n mknod -m600 "$b/dev/console" c 5 1; fi
if [ ! -e "$b/dev/null" ]; then sudo -n mknod -m666 "$b/dev/null" c 1 3; fi
# No Wi-Fi or relay credentials are embedded in the reusable image.
for credential in wifi.conf relay.token relay.crt; do
    test ! -e "$r/etc/lx04/$credential"
done
image="$(mktemp "$build/system-a-linux-small.XXXXXX")"
truncate -s 134217728 "$image"
mkfs.ext4 -q -F -d "$r" -O ^metadata_csum,^64bit,^orphan_file -I 256 -L lx04-linux "$image"
e2fsck -fn "$image"
mv "$image" "$build/system-a-linux-small.img"
(cd "$b"; find . -print0 | sort -z | cpio --null -o --format=newc --owner=0:0 >"$build/rootfs-initramfs.cpio")
(
    cd "$build"
    "$work/build/magiskboot" unpack "$work/firmware-safe/boot_a.img"
    python3 "$project/patch-kernel.py" kernel kernel
    cp "$build/rootfs-initramfs.cpio" ramdisk.cpio
    "$work/build/magiskboot" repack "$work/firmware-safe/boot_a.img" lx04-linux-final.img
    test "$(stat -c%s lx04-linux-final.img)" -eq 16777216
    sha256sum lx04-linux-final.img system-a-linux-small.img
)
