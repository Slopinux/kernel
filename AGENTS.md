# Rules for AI agents

This repository builds the Linux kernel of the Slopinux images. Read the
[rules of the main repository](https://github.com/Slopinux/slopinux/blob/main/AGENTS.md)
first. They apply here too: honest results, commit credits, host safety and review. What is
different here:

- Never add kernel source or a patch to this repository. `kernel.lock` pins an official release
  whose signature somebody checked.
- Every driver is built in. Say in `slopinux.config` what a new option is for.
- Before you finish, run `make check` and `make release`. After a change of the configuration
  or the version, also run `make run-tests` and `make run-tests-media` of the main repository
  with this kernel (README.md).
- Decisions about the kernel are recorded in the main repository's `docs/DECISIONS.md`.
- Never install the kernel on the host. Never sign or publish a release: an owner does that.
