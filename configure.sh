#!/bin/bash
# configure.sh SOURCE OUT [VARIABLE=VALUE]...: write OUT/.config from the kernel's own defaults
# for PCs and virtual machines and from slopinux.config, with every driver built in. The
# variables go to the kernel's make. Fails if an option of slopinux.config did not take effect.
set -euo pipefail
top=$(cd "$(dirname "$0")" && pwd); src=$1; out=$2; shift 2; variables=("$@")
kernel_make() { make -s -C "$src" O="$out" ARCH=x86_64 "${variables[@]}" "$@"; }
kernel_make x86_64_defconfig kvm_guest.config
cp "$out/.config" "$out/base.config"
(cd "$out" && "$src/scripts/kconfig/merge_config.sh" -m base.config "$top/slopinux.config") >"$out/merge.log"
kernel_make olddefconfig
kernel_make mod2yesconfig
missed=0
while read -r line; do
    grep -qxF -- "$line" "$out/.config" && continue
    name=$(grep -oE 'CONFIG_[A-Z0-9_]+' <<<"$line" | head -1)
    echo "slopinux.config: '$line' has no effect; result: $(grep -E "^(# )?$name[ =]" "$out/.config" || echo 'unknown or hidden')" >&2
    missed=1
done < <(grep -E '^(# )?CONFIG_' "$top/slopinux.config")
if grep '=m$' "$out/.config" >&2; then echo "these drivers are modules" >&2; missed=1; fi
exit $missed
