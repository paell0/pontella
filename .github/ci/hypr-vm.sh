#!/bin/bash
# Boot a disposable Arch guest with a software virtio GPU and no network.
set -euo pipefail
kernel=${KERNEL_VERSION:-$(basename "$(dirname "$(find /usr/lib/modules -name vmlinuz -print -quit)")")}
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
root=$tmp/initrd
mkdir -p "$root"/{bin,lib,dev,proc,sys,tmp,etc,usr,run,app,root,var/tmp,var/lib/dbus}
ln -s lib "$root/lib64"
ln -s ../lib "$root/usr/lib"
cp /usr/lib/initcpio/busybox "$root/bin/sh"
cp -L /usr/bin/{mount,insmod} "$root/bin/"
ldd "$root"/bin/* | awk '/=> \// {print $3}' | sort -u | xargs cp -Lt "$root/lib"
cp -L /lib64/ld-linux-x86-64.so.2 "$root/lib/"
cp -rL /etc/fonts "$root/etc/"
cp /etc/os-release "$root/etc/"
echo 'root:x:0:0::/root:/bin/sh' > "$root/etc/passwd"
echo 'test:x:1000:1000::/tmp:/bin/bash' >> "$root/etc/passwd"
printf 'root:x:0:\ntest:x:1000:\n' > "$root/etc/group"
cp build/{tests,test-hyprland} "$root/app/"
cp app/tests/run_hyprland.sh "$root/app/live.sh"
# Include only modules needed before mounting the read-only userspace.
modprobe -S "$kernel" --show-depends -a virtio_pci 9pnet_virtio 9p virtio_gpu virtio_rng |
    awk '$1=="insmod" && !seen[$2]++ {print $2}' |
    while read -r mod; do
        file=$(basename "$mod" .zst)
        zstd -dcf "$mod" > "$root/$file"
        echo "/bin/insmod /$file" >> "$root/modules"
    done
cat > "$root/init" <<'GUEST'
#!/bin/sh
set -ex
export PATH=/usr/bin:/bin
/bin/mount -n -t devtmpfs dev /dev
/bin/mount -n -t proc proc /proc
/bin/mount -n -t sysfs sys /sys
. /modules
/bin/mount -n -t 9p -o trans=virtio,version=9p2000.L,ro,cache=loose system /usr
ln -s /usr/bin/bash /bin/bash
ln -s /proc/self/fd /dev/fd
mkdir -p /dev/shm
mount -t tmpfs tmpfs /dev/shm
chmod 1777 /tmp /var/tmp
chmod 666 /dev/dri/renderD*
ip link set lo up
dbus-uuidgen --ensure=/etc/machine-id
cd /app
if setpriv --reuid=1000 --regid=1000 --clear-groups bash live.sh .; then
    echo PONTELLA_VM_PASSED
fi
/bin/sh -c 'exec -a poweroff /bin/sh -f'
GUEST
chmod +x "$root/init"
(cd "$root"; find . -print0 | cpio --null -o -H newc --quiet) > "$tmp/initrd.img"
LIBGL_ALWAYS_SOFTWARE=1 SDL_VIDEODRIVER=x11 xvfb-run -a timeout 200 qemu-system-x86_64 -accel kvm -cpu host -smp 2 -m 3072 -nodefaults \
    -serial stdio -display sdl,gl=on -no-reboot -nic none -device virtio-rng-pci -device virtio-gpu-gl-pci \
    -virtfs local,path=/usr,mount_tag=system,security_model=none,readonly=on \
    -kernel "/usr/lib/modules/$kernel/vmlinuz" -initrd "$tmp/initrd.img" \
    -append 'console=ttyS0 quiet panic=1' | tee "$tmp/console"
grep -q '^PONTELLA_VM_PASSED' "$tmp/console"
