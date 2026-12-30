# Builds the Linux kernel of the Slopinux images from the source that kernel.lock pins.
#
#   make           build/install/lib/modules/RELEASE/vmlinuz, with the list of its drivers
#   make check     boot it in QEMU with tests/init.c as the only program
#   make release   build/release/slopinux-kernel-VERSION-REVISION.tar.gz, its SHA-256 and the
#                  kernel's source archive, which the GPL asks to publish with it
#
# After a change of kernel.lock, delete build/ first.
# Use make -j. README.md lists the tools.

VERSION  := 7.4
REVISION := 2
RELEASE  := 7.4.0-slopinux
# The date in the kernel's version line; fixed, so that every build gives the same file.
export KBUILD_BUILD_TIMESTAMP := 2026-12-30 00:00:00 UTC
export KBUILD_BUILD_USER      := slopinux
export KBUILD_BUILD_HOST      := slopinux
export KBUILD_BUILD_VERSION   := 1
export LC_ALL                 := C

SOURCE   := $(CURDIR)/build/source
OUT      := $(CURDIR)/build/out
MODULES  := build/install/lib/modules/$(RELEASE)
NAME     := slopinux-kernel-$(VERSION)-$(REVISION)
# The kernel's configuration notes the versions of rustc and pahole, which this kernel does not
# use. Under these names it finds neither, so the configuration is the same on every machine.
ABSENT   := RUSTC=no-rustc PAHOLE=no-pahole
KERNEL   := $(MAKE) -s -C $(SOURCE) O=$(OUT) ARCH=x86_64 $(ABSENT)
TIMEOUT  ?= 120
CC       ?= gcc

.DELETE_ON_ERROR:
.PHONY: all check release
all: $(MODULES)/vmlinuz

build/source.stamp: kernel.lock
	@if [ -e build/source ]; then echo "build/source is there already: delete build/ first" >&2; exit 1; fi
	@set -eu; read -r sum url <kernel.lock; file=build/$${url##*/}; mkdir -p build; \
	if [ ! -e "$$file" ]; then \
	    curl --fail --silent --show-error --location --proto '=https' --output "$$file.part" "$$url"; \
	    mv "$$file.part" "$$file"; \
	fi; \
	echo "$$sum  $$file" | sha256sum --check --strict --quiet; \
	mkdir build/source build/out; tar -xf "$$file" -C build/source --strip-components=1
	@touch $@

build/config.stamp: build/source.stamp slopinux.config configure.sh
	@./configure.sh $(SOURCE) $(OUT) $(ABSENT)
	@touch $@

$(MODULES)/vmlinuz: build/config.stamp Makefile
	+$(KERNEL) bzImage modules
	@[ "$$(cat build/out/include/config/kernel.release)" = "$(RELEASE)" ]
	+@$(KERNEL) INSTALL_MOD_PATH=$(CURDIR)/build/install DEPMOD=true modules_install
	@cp build/out/arch/x86/boot/bzImage $@
	@sha256sum $@

# The test's image is made with the kernel's own tool.
build/test/init.cpio: tests/init.c tests/init.list $(MODULES)/vmlinuz
	@mkdir -p build/test
	@$(CC) -std=c17 -Wall -Wextra -Werror -O2 -ffreestanding -fno-stack-protector -static -no-pie \
	    -nostdlib -nostartfiles -nodefaultlibs -o build/test/init tests/init.c
	@cd build/test && $(OUT)/scripts/gen_init_cpio $(CURDIR)/tests/init.list >init.cpio

# The second machine has the cards and controllers of other programs than QEMU. Hyper-V cannot be imitated.
CARDS := vmxnet3 pcnet rtl8139 ne2k_pci tulip e1000 e1000e
DISKS := -device pvscsi,id=a -device scsi-hd,bus=a.0,drive=a -device mptsas1068,id=b -device scsi-hd,bus=b.0,drive=b,wwn=0x5000c50015ea71ad \
    -drive file=build/test/disk.img,format=raw,if=none,id=a,readonly=on \
    -drive file=build/test/disk.img,format=raw,if=none,id=b,readonly=on
check: build/test/init.cpio
	@truncate -s 1M build/test/disk.img
	@accel=tcg; [ ! -w /dev/kvm ] || accel=kvm; \
	boot() { \
	    timeout $(TIMEOUT) qemu-system-x86_64 -accel $$accel -m 512 -no-reboot -kernel $(MODULES)/vmlinuz \
	        -initrd $< -display none -monitor none -serial stdio "$$@" >build/test/console.log </dev/null \
	        || { cat build/test/console.log; return 1; }; \
	    tr -d '\r' <build/test/console.log; \
	    tr -d '\r' <build/test/console.log | grep -qx 'kernel-test: PASS'; \
	}; \
	boot -append "console=ttyS0 panic=1" -nic user,model=virtio-net-pci \
	    -drive file=build/test/disk.img,format=raw,if=virtio && \
	boot -append "console=ttyS0 panic=1 cards" $(CARDS:%=-nic user,model=%) $(DISKS) \
	    -device qemu-xhci -netdev user,id=usb -device usb-net,netdev=usb
	@echo "check: PASS"

# What the archive has beside the kernel: its licence, the pinned source and the whole
# configuration, from which anybody can build it again.
release: check
	@mkdir -p build/release
	@cp build/out/.config build/install/config
	@cp build/source/COPYING build/source/LICENSES/preferred/GPL-2.0 kernel.lock slopinux.config \
	    build/install/
	@cd build/install && find . -type f ! -name SHA256SUMS -printf '%P\n' | sort | \
	    xargs sha256sum >../SHA256SUMS && mv ../SHA256SUMS SHA256SUMS
	@tar --sort=name --owner=0 --group=0 --numeric-owner --mode='u=rwX,go=rX' \
	    --mtime="$(KBUILD_BUILD_TIMESTAMP)" --exclude=build --transform='s,^\.,$(NAME),' \
	    -C build/install -cf - . | gzip -n >build/release/$(NAME).tar.gz
	@read -r sum url <kernel.lock; cp "build/$${url##*/}" build/release/
	@cd build/release && sha256sum $(NAME).tar.gz | tee $(NAME).tar.gz.sha256
