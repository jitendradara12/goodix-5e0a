# Goodix 27c6:5e0a Linux Driver

Linux fingerprint driver for the Goodix 27c6:5e0a sensor in the Realme Book Prime.

Runs as a libfprint module and loads Goodix's Windows engine (`GoodixEngineAdapter.dll`) via a PE loader.

## Install

```bash
git clone https://github.com/jitendradara12/goodix-5e0a.git
cd goodix-5e0a
./install.sh
./install.sh --integrate
sudo systemctl restart fprintd
fprintd-enroll
```

See `./install.sh --help` for custom DLL paths or uninstalling.

### Upgrading from the previous matching pipeline

Enroll your fingers again after upgrading to the band-pass/native-raster driver.
Old saved prints use incompatible image processing and are rejected. Remove
them through your desktop's fingerprint settings, then enroll again. With the
command-line tools, `fprintd-delete "$USER"` removes your existing fingerprints;
follow it with `fprintd-enroll` to create a new enrollment.

The corrected processing is enabled by default; no experiment flag or Windows
calibration export is needed. OTP calibration selects the capture settings for
the maintainer's and Jet-Soup's tested units automatically, in both normal
installs and hardware tests. This does not establish support for other laptops.

### NixOS

```nix
inputs.goodix.url = "github:jitendradara12/goodix-5e0a";

# configuration.nix
imports = [ inputs.goodix.nixosModules.default ];
services.fprintd.goodix.pamServices = true;
```

## Login Setup (PAM)

- **Fedora / RHEL:** Handled automatically by `./install.sh --integrate`.
- **Ubuntu / Debian:** Install `libpam-fprintd` and run `sudo pam-auth-update`.
- **Arch:** Add `pam_fprintd.so` to `/etc/pam.d/system-local-login` and `/etc/pam.d/sudo`.

## Enroll Fails?

On NixOS, check `journalctl -b -u fprintd` before deleting saved prints.
If it reports `open failed` for `GoodixEngineAdapter.dll` with `errno=2`,
the matching engine is missing. Older modules could lose it during Nix
garbage collection. Update the Goodix input to a revision with the DLL
dependency fix, rebuild and switch, then try `fprintd-verify` with an
existing finger. This failure alone does not require re-enrollment.

If the journal instead shows a TLS handshake failure such as `bad record MAC`,
Windows setup may have configured a device-specific key. See the
[PSK recovery guide](docs/psk-extraction.md) for Linux and Windows options.

## License and Credits

- Thanks to @ptrip7 for their help on the native raster experiments.
- Thanks to @Jet-Soup for discovering and contributing Linux-only PSK recovery, documenting the record layout, and supplying their Windows-derived capture settings.
- Driver code: LGPL-2.1-or-later ([LICENSE](LICENSE)).
- `GoodixEngineAdapter.dll`: Proprietary Goodix binary included for research.
