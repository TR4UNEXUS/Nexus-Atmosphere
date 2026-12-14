# Nexus Atmosphere

The complete firmware source for **Nexus Atmosphere 1.12.3 NX5**, including USB storage, game-content routing, the content database and the independent Nexus Loader. This is the source for the NX5 HATS packs, with Switch system version **23.6.0** support.

## What's changed

NX5 incorporates the 23.6.0 changes from [Atmosphere-CNX](https://github.com/CostelaCNX/Atmosphere-CNX/commit/f66daf3e51e7cb4587e54b8bd0c28a9b1d08f9ce). The separate [USB firmware repository](https://github.com/TR4UNEXUS/Nexus-USB-Firmware/tree/main/optional) includes the SaltyNX Games Only filter and the optional Xenosphere changes.

NX5 supports Direct Play over SMB and NFS. The game stays on the server. Its HOME link can live on microSD or USB. Use a stable server IP address and start either CFW entry from Hekate Launch. The network reader retries temporary connection failures during launch.

See [Network reader](companions/network-direct-play-reader) for its build instructions.

NX5 reads UTF-8 game paths, including accents and trademark symbols, and supports Direct Play USB game folders. The USB service is included in package3. The five packs ship the same USB Content overlay and CyberFoil Nexus.

- Safe eject releases the temporary USB game archive after closing a title. USB Content 1.3.3 displays distinct notifications for connection, safe eject and unexpected removal. Wait for **Safe to unplug** before disconnecting the drive.

- All five HATS editions identify as NX5. Manager reads the edition and sequence from the pack identity. Firmware crash reports display Nexus-NX5.

- Preserve the successful same-drive sleep/resume path. After a failed wake, restart discovery only after FullAwake acknowledgement and quiescence, revoke old handles, and never replay uncertain writes.
- Rebuild invalid console routing archives from validated current maps in one checked save transaction. Retain rejected bytes and propagate actual I/O errors.
- Add optional backup diagnostics, including pending-repair, mount and semantic-map preflight failures; keep the original status/archive ABI.
- Provide a read-only live USB report snapshot with command submission, completion-wait and report timings. Retain fast failed commands in the bounded recorder too.
- Retain RF2 Album/hold-R overrides, final USB completion-report recovery, Nextendo-related DNS/mod paths, independent HOC and compressed game-data support.
- Include Manager 0.2.89 in the five HATS editions. Source is maintained separately.

Host regression checks and cross-builds passed. Physical console and Nextendo online testing remain necessary.

## Where to start

- [Build instructions](BUILDING.md)
- [Contributing](CONTRIBUTING.md)
- [USB integration source](https://github.com/TR4UNEXUS/Nexus-USB-Firmware)
- [Nexus Manager source](https://github.com/TR4UNEXUS/Nexus-Manager-Source) — Manager 0.2.89 is included in the packs; its source is maintained separately.
- [Ready-to-use packs](https://github.com/TR4UNEXUS/Nexus-USB-HATS/releases)

| Folder | Purpose |
| --- | --- |
| `libraries/libstratosphere/source/usb` | USB transport, storage and filesystem support |
| `stratosphere/ams_mitm/source/usb_mitm` | Shared USB service and content routing |
| `libraries/libstratosphere/source/ncm` | Registration, routing indexes and database storage |
| `stratosphere/nexus_loader` | Independent USB-aware Loader and filesystem proxy |
| `stratosphere/loader` | Original Loader, replaceable by compatible upstream HOC |
| `stratosphere/sm` | Service routing between the two Loaders |
| `companions/usb-content-overlay` | Nexus USB Content 1.3.3 source and tests |
| `tests/nexus-integration` | Host regression tests |
| `optional` | Historical combined HOC and HS2 sources |
| `extras/nexus-sd` | Nintendo DNS blocking configuration |

USB support still spans several Atmosphere modules. Build the core and Nexus Loader from the same checkout. Boot through **Hekate → Launch** with the separate `nexus-loader.kip` entry; launching `fusee.bin` directly does not load that external KIP.

The firmware cross-build, source/binary checks and host regression tests passed. Safe eject after closing a USB game was also confirmed on a Switch. These checks do not guarantee compatibility with every game, drive or system module. No generated firmware, private keys or console data are included here.

**Help building and improving Nexus is welcome.** USB compatibility, game management, performance, build tooling, documentation and testing are all useful areas to contribute. Open an issue with clear reproduction steps or a pull request describing the change and how it was tested.

## Support Nexus

If Nexus has been useful to you, consider [buying me a coffee](https://www.buymeacoffee.com/TechRepairs4u). Your support gives me more time to build new features and test fixes. Thanks for supporting my work!

<a href="https://www.buymeacoffee.com/TechRepairs4u"><img src="https://cdn.buymeacoffee.com/buttons/v2/default-yellow.png" alt="Buy Me a Coffee" width="217" height="60"></a>

## Credits and licence

Built on [AtmosphÃ¨re](https://github.com/Atmosphere-NX/Atmosphere) and the projects credited in its source. See [the upstream README](UPSTREAM-README.md), [LICENSE](LICENSE) and the notices beside third-party components. The overlay's UI libraries retain their own licences. Historical HOC source retains its notices; current HOC is distributed by [Horizon-OC](https://github.com/Horizon-OC/Horizon-OC). Nexus changes and build notes are maintained by TR4UNEXUS.
