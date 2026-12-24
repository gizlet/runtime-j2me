#!/bin/sh
# Runs in the build VM: installs the locked Debian forky packages from /in/debs
# with mmdebstrap (ensuring /usr/share/man/man1 exists for openjdk postinst
# update-alternatives) and packs a deterministic read-only SquashFS to /out.
set -eu
out=$1
suite=$2
directories=$3
root=/tmp/root
repo=/tmp/repo

mkdir -p "$repo"
cp /in/debs/*.deb "$repo/"
(cd "$repo" && apt-ftparchive packages . > Packages)
packages=$(cd /in/debs && ls -- *.deb | sed 's/\.deb$//' | paste -sd, -)

mmdebstrap --mode=root --variant=custom --include="$packages" \
    --aptopt='Acquire::Languages "none"' \
    --dpkgopt='path-exclude=/usr/share/doc/*' --dpkgopt='path-include=/usr/share/doc/*/copyright' \
    --dpkgopt='path-exclude=/usr/share/man/*' --dpkgopt='path-exclude=/usr/share/info/*' \
    --dpkgopt='path-exclude=/usr/share/locale/*' --dpkgopt='path-include=/usr/share/locale/locale.alias' \
    --setup-hook='mkdir -p "$1/usr/share/man/man1"' \
    --extract-hook='mkdir -p "$1/usr/share/man/man1"' \
    --customize-hook='rm -f "$1/etc/apt/sources.list"' \
    "$suite" "$root" "deb [trusted=yes] copy://$repo ./"

for directory in $directories; do
    mkdir -p "$root/$directory"
done

rm -rf "$root/dev"
mkdir -m 0755 "$root/dev"
rm -f "$root"/etc/ssh/ssh_host_*
: > "$root/etc/machine-id"
rm -f "$root/var/lib/dbus/machine-id"
rm -rf "$root"/var/cache/apt/* "$root"/var/lib/apt/lists/* "$root"/var/log/*
mkdir -p "$root/var/lib/apt/lists/partial" "$root/var/cache/apt/archives/partial"

epoch=$SOURCE_DATE_EPOCH
unset SOURCE_DATE_EPOCH
mkdir -p "$(dirname "/out/$out")"
mksquashfs "$root" "/out/$out" -comp zstd -noappend -all-time "$epoch" -mkfs-time "$epoch" -no-progress -quiet
