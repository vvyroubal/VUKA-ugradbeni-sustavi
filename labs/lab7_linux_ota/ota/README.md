# Lab 7 — signed A/B OTA (host tools)

The host side of the Lab 7 over-the-air update. The device side, `ota-apply`
and the public key it trusts (`/etc/lab7/ota_pub.pem`), is built into the root
filesystem from `../buildroot/board/lab7/rootfs_overlay/`. Every step is a few
lines of shell that you can read.

| File | Runs on | What it does |
|------|---------|--------------|
| `ota-boot-select.sh` | host | `init`: both slots become copies of `artifacts/rootfs.ext4`, slot a active; `get`: print the active slot; `set a\|b` |
| `make_bundle.sh` | host | build a signed update bundle from a rootfs image |
| `keys/` | host | the **demo** signing key pair (see the warning below) |
| `ota-apply` (overlay, `/usr/bin`) | device | check the bundle's signature, write it to the inactive slot, mark that slot active |
| `lab7-selftest` (overlay, `/usr/bin`) | device | print `LAB7 OK version=N slot=x` |

## Disks and slots

After `ota-boot-select.sh init`, `../run_virt.sh` gives the device up to four disks:

| Device | File | Meaning |
|--------|------|---------|
| `/dev/vda` | active slot (`rootfs_a.ext4` or `rootfs_b.ext4`) | the running root filesystem |
| `/dev/vdb` | inactive slot | where `ota-apply` writes |
| `/dev/vdc` | `bootenv` (first byte `a` or `b`) | which slot boots next |
| `/dev/vdd` | an update bundle | only with `LAB7_VDD=<bundle>` |

The host decides which file is `vda` when QEMU starts, so `ota-apply` always
writes `/dev/vdb` and flips `/dev/vdc`. A `reboot` inside the device restarts
the same QEMU with the same disks: power off and run `../run_virt.sh` again.

## Bundle

A plain tar (`tar tvf` lists it): `rootfs.ext4` (the new image),
`rootfs.ext4.sig` (its RSA-SHA256 signature) and `version`.

## The update cycle (manual, T2 and T3)

```sh
# in labs/lab7_linux_ota/, with the images unpacked in artifacts/
ota/ota-boot-select.sh init
ota/make_bundle.sh --in artifacts/rootfs.ext4 --version 2.0.0 --slot b \
                   --out artifacts/ota_v2.tar
LAB7_VDD=artifacts/ota_v2.tar ./run_virt.sh   # device: ota-apply /dev/vdd; poweroff
./run_virt.sh                                 # device: lab7-selftest -> LAB7 OK version=2 slot=b
```

Tamper test: change one byte inside the image part of a bundle (1 MiB in) and
apply it. The signature no longer matches, so `ota-apply` prints
`LAB7 OK tamper=rejected`, exits with 1 and writes nothing: it checks the
signature before it touches a slot.

## What this scheme leaves out

- **Slot choice is a host file.** A real bootloader (ESP-IDF's second stage,
  U-Boot) reads the slot from its own environment and falls back to the old
  slot when the new one fails to boot. Here there is no rollback.
- **The trust anchor can be changed.** The public key lives in the rootfs, so
  whoever can change the image can change the key. A real product anchors a
  hash of the key in storage that cannot be rewritten (eFuses on the ESP32-C3).
- **Only `rootfs.ext4` is signed.** The `version` file is only printed, and
  `LAB7_SLOT` in the image is a label, not where the image goes. A real system
  signs a manifest with the version and refuses older versions.
- **Only the rootfs is A/B.** Both slots boot the same `artifacts/Image`, so an
  update never changes the kernel.

## The signing key here is a throwaway demo key

`keys/demo_signing_key.INSECURE.pem` is committed **on purpose** so the lab
works out of the box. It is therefore public and gives **no security**: anyone
can sign a "valid" bundle with it. A real product keeps the private key
offline (an HSM or an air-gapped signer) and puts only the public key on the
device. To try that with your own key you need your own Buildroot build (the
manual's extra task), because the public key is inside the rootfs:

```sh
openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:2048 -out my_key.pem
openssl rsa -in my_key.pem -pubout \
  -out ../buildroot/board/lab7/rootfs_overlay/etc/lab7/ota_pub.pem
make -C .. -f Makefile.buildroot rootfs      # put the new public key in the image
./make_bundle.sh --key my_key.pem ...
```
