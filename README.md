# GMBox

Virtual machines for Apple silicon Macs, with a native desktop interface.
Windows 11 ARM64 uses GMBox's own engine; Linux uses Apple's Virtualization framework.

[Leggi in italiano](README.it.md)

![Windows 11 ARM64 desktop running in GMBox](docs/windows11-desktop.png)

*Windows 11 Pro ARM64 running with GMBox's native engine.*

## Open GMBox

Download the macOS Apple silicon app from [Releases](https://github.com/c-vision/GMBox/releases/latest).
Unzip it, move **GMBox.app** to Applications and open it.
Requires macOS 15 or later. This experimental build is not notarized by Apple.

GMBox opens the **Virtual Machine Library**. No VM starts automatically.
This is an early version: keep backups and save your Mac's work before starting a VM.

## Load and start a VM

1. Keep your VMs inside **Documents → Virtual Machines**.
2. Click **Load VM…** and select an existing GMBox VM folder.
3. Select the VM in the list and click **Start**.

Choose a compatible `.vmfc` folder, or a native Windows folder containing
`disk.raw` and `vars.fd`. A VMware bundle needs conversion before it can be used.
This release does not install Windows for you.

## Change settings

Shut down the VM and close its console, then select it in the library:

- **Overview:** see the VM's location, disk and supported features.
- **Resources:** change its display name, memory and screen refresh interval.
  Linux also supports changing the CPU count.
- **Devices:** attach a USB disk image to Windows, or configure Linux's ISO
  images, NAT network and shared folder.
- **Firmware:** see the boot and NVRAM options.

Click **Save Settings**, then start the VM. The editor preserves the original VMX file.
Use **Language → English / Italiano** to choose the interface language.

## While the VM is running

The library shows its state. **Show Console** brings its window forward.
Inside Windows, the Mac pointer is hidden; it reappears when you leave the VM area.
To shut down Windows safely, use **Start → Shut down** inside Windows.
Closing the library leaves running VMs open; closing a VM console stops that VM.

## Current limits

Windows supports one running VM at a time and one virtual CPU. The 8 GB
configuration is verified; other memory sizes still need guest testing.
Windows networking, shared folders, audio, 3D acceleration and snapshots are not available yet.
Linux has configurable CPU, memory, NAT networking, ISO images and a shared folder.

## Build from source

Install Xcode Command Line Tools and prepare the [firmware](tools/firmware/README.md),
then run `make` and `open build/GMBox.app`. For terminal commands: `build/vmfc help`.


## License

[Apache-2.0](LICENSE). See [NOTICE](NOTICE) for third-party notices.
