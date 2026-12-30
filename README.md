# The Slopinux kernel

The configuration and build scripts of a Linux kernel for the
[Slopinux](https://github.com/Slopinux/slopinux) images. There is no kernel source here: `make`
downloads the release from kernel.org that `kernel.lock` pins, checks its SHA-256 and builds it
without any patch.

The owners chose mainline Linux 7.4 for the images on 2026-12-23
([D-257](https://github.com/Slopinux/slopinux/blob/main/docs/DECISIONS.md)). The images take the release
that `scripts/kernel.lock` in `Slopinux/slopinux` pins (D-283); the first one is
[v7.4-1](https://github.com/Slopinux/kernel/releases/tag/v7.4-1). It has run only in QEMU, not on real
hardware.

7.4 is not a longterm release. When kernel.org ends the fixes for it, this repository has to move
to a newer version.

## What is in it

`configure.sh` starts from the kernel's own `x86_64_defconfig` and `kvm_guest.config` and adds
`slopinux.config`, which says what each group of options is for. Every driver is built in, so
the images need no kernel modules. An option of `slopinux.config` that has no effect stops the
build.

It has the disks and network cards of ordinary PCs, and those that QEMU, VirtualBox, VMware and Hyper-V give to their
machines. Hyper-V could not be tested: QEMU cannot imitate it.

Not included: Wi-Fi, sound, and the drivers of AMD and NVIDIA graphics cards. Such a card shows
only the picture that the firmware set up.

## Build and test

    make -j8          # build/install/lib/modules/7.4.0-slopinux/vmlinuz
    make check        # boots it in two QEMU machines with tests/init.c as the only program
    make release      # build/release/, for an owner to check and publish

This needs GCC, binutils, make, flex, bison, bc, perl, Python, the headers of libelf and
OpenSSL, xz, curl and QEMU, 3 GB of space and a download of 165 MB. Only the same compiler
and linker give the same file.

To run the tests of Slopinux with it, in a checkout of `Slopinux/slopinux`:

    export MODULES_ROOT=/path/to/kernel/build/install/lib/modules
    make KERNEL=$MODULES_ROOT/7.4.0-slopinux/vmlinuz run-tests

`KERNEL` and `MODULES_ROOT` take any other kernel in the same way.

## Another kernel version

1. Download the archive and its `.sign` file from kernel.org and check the signature, as
   [kernel.org describes](https://www.kernel.org/category/signatures.html). The key of the pinned
   release is Greg Kroah-Hartman's, `647F28654894E3BD457199BE38DBBDC86092693E`.
2. Write its SHA-256 and address into `kernel.lock`, and set `VERSION`, `RELEASE`, `REVISION`
   and the date in `Makefile`.
3. Delete `build/`, run `make check`, then the tests of `Slopinux/slopinux` as above.
4. After the merge, an owner publishes what `make release` wrote, on the page of the tag
   `vVERSION-REVISION`: the kernel's archive, its SHA-256 and the source archive. The file must be the
   one that CI made for the commit of the tag.
5. A pull request in `Slopinux/slopinux` writes the SHA-256 and the address of the kernel's archive into
   `scripts/kernel.lock`.

## Licence

The files here are under the [MIT licence](LICENSE). The kernel is under the GPL, version 2,
which asks whoever passes on the built kernel to offer its source too. So `make release` also
puts the kernel's source archive into `build/release/`: publish it together with the kernel.
