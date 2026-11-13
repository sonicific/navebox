<!-- $Id$ -->
<!-- Copyright (C) 2026 Oracle and/or its affiliates. SPDX-License-Identifier: GPL-3.0-only -->

# New Machine customization audit

Reviewed on 2026-11-13. Scope: the current New Machine wizard, Windows
provisioning, BIOS/EFI configuration, virtual storage devices, public Main
interfaces and the boundary with browser configuration inside the guest.
The baseline review below records the state before the implementation follow-up.
See [Machine customization](navebox-machine-customization.md) for the changes
implemented afterwards, validation results and the remaining limits.

## Baseline implementation and concrete gaps

The relevant implementation is:

- [UIWindowsGuestOptions.cpp](../src/VBox/Frontends/VirtualBox/src/wizards/editors/UIWindowsGuestOptions.cpp):
  controls, presets and input validation.
- [UIWizardNewVM.cpp](../src/VBox/Frontends/VirtualBox/src/wizards/newvm/UIWizardNewVM.cpp):
  `createVM`, `configureWindowsInstall` and `isWindowsGuestOptionsAvailable`.
- [UIWizardNewVMExpertPage.cpp](../src/VBox/Frontends/VirtualBox/src/wizards/newvm/UIWizardNewVMExpertPage.cpp):
  `disableEnableUnattendedRelatedWidgets` gates the advanced pages.
- [UIWindowsGuestProvisioning.cpp](../src/VBox/Frontends/VirtualBox/src/wizards/newvm/UIWindowsGuestProvisioning.cpp):
  guest PowerShell generation.

| Area | Implemented now | Gap or limitation |
| --- | --- | --- |
| Hardware | RAM, vCPU count, disk size, EFI selection | No direct creation controls for VRAM, display resolution/DPI, TPM or Secure Boot |
| Firmware identity | Ten SMBIOS strings/UUID fields; generate system UUID and two serials | Missing additional BIOS, system, board and chassis metadata |
| Network hardware | NAT or bridged, three explicit NIC models, primary MAC, optional second NAT NIC/MAC | No general per-adapter editor, disconnected/internal/host-only/NAT-network choices or port-forward editor |
| Guest networking | Up to two DNS literals, suffix, system HTTP proxy host/port, IPv6/QUIC/NetBIOS options | No static addressing, routes, proxy PAC/bypass/authentication or browser DNS/WebRTC policy |
| Graphics/audio | VBoxSVGA or legacy VBoxVGA, 3D preference, monitor count, HDA or AC97 | Monitor count does not set Windows resolution, DPI, browser viewport or device pixel ratio |
| Windows setup | Generated local credentials, computer name, time zone, regional format and optional system locale | Keyboard/display language are not a complete configurable language bundle |
| Presets | Four fixed presets | No user-defined profile import/export, versioning or clone identity policy |
| Browser identity | No browser engine or browser-policy configuration in this creation path | Canvas, WebGL, WebGPU, WebRTC and browser storage are separate work |

### Hardware controls are coupled to unattended installation

`isWindowsGuestOptionsAvailable` first requires `isUnattendedEnabled`, then
accepts detected Windows 10/11 media. The expert page uses that same predicate
for Network, Presets, AntiOS, Fingerprints, Windows and Graphics.
`createVM` also uses it before applying graphics, audio and SMBIOS changes.
The network configuration helper is only called for unattended installation.

Consequently, disabling unattended installation removes access to hardware
customization even though the backend can configure those devices separately
from Windows setup. Split VM hardware settings from guest provisioning before
expanding this UI. Retain OS/device compatibility checks for each control.

### Configured values and applied values are different states

MACs, virtual devices and firmware strings are configured before the VM starts.
The proxy, DNS, firewall and regional PowerShell runs through the unattended
post-install hook. The template's `FirstLogonCommands` invokes `VBOXPOST.CMD`;
these settings therefore do not establish a network policy before the first
Windows sign-in. Time zone uses the unattended installer separately.

The current generator logs individual operations to the guest post-install log.
The creation path does not read those settings back from Windows or a browser.
A successful `SetPostInstallCommand` only stores a command; it does not prove
that the requested guest configuration succeeded. This matters for modified
Windows media that might omit required PowerShell cmdlets or components.

The template also fixes the initial input locale to `en-US`, while installation
UI language comes from the detected media. `Set-Culture` later sets regional
formatting; it does not by itself install a display-language pack or set every
keyboard and browser-language preference.

## Controls supported by existing backend mechanisms

These are candidates for additional wizard controls, rather than new hypervisor
features. Availability still depends on host, build, firmware and guest drivers.

| Candidate | Existing mechanism | Implementation requirements |
| --- | --- | --- |
| BIOS date/version metadata | `DmiBIOSReleaseDate`, release/firmware major/minor fields | Validate dates and numeric ranges; distinguish strings from integer CFGM values |
| System and board metadata | `DmiSystemSKU`, `DmiSystemFamily`, `DmiBoardVersion`, `DmiBoardAssetTag`, board type/location | Use typed, allowlisted keys and validate both BIOS and EFI paths |
| Chassis metadata | Vendor, version, serial, asset tag and chassis type | Chassis type is numeric, not an arbitrary string |
| Disk identity | ATA/AHCI and NVMe `SerialNumber`, `ModelNumber`, `FirmwareRevision` | Bind to the actual controller/port; enforce 20/40/8-byte limits for these devices |
| Network topology | `INetworkAdapter` attachment type, cable state, NIC model, MAC | Query platform/host capabilities; validate named existing networks and bridge availability |
| NAT forwarding and DNS | `INATEngine::addRedirect`, DNS proxy/host-resolver properties | Detect conflicting host ports and distinguish host NAT resolver behavior from guest DNS |
| Network tuning | NAT `setNetworkSettings`, NIC bandwidth groups | Label NAT MTU versus guest-interface MTU separately; avoid applying arbitrary latency claims |
| CPU compatibility | CPU execution cap, portability level and available CPU profiles | CPU profiles are explicitly experimental in the API; query the supported list and retain safe defaults |
| Display | `IGraphicsAdapter::VRAMSize`, monitors, controller and acceleration | Bound VRAM using platform limits; configure Windows resolution/DPI separately with guest support |
| Firmware/platform | TPM type, UEFI variable store and Secure Boot support | Check firmware, NVRAM/keys, host/build capabilities and guest requirements as a unit |
| Host integration | Clipboard, file transfers, drag and drop, shared folders, USB choices | Keep disabled defaults where appropriate; make host exposure explicit and scoped to this VM |

Backend evidence:

- [DevPcBios.cpp](../src/VBox/Devices/PC/DevPcBios.cpp) and
  [DevEFI.cpp](../src/VBox/Devices/EFI/DevEFI.cpp) validate firmware keys;
  [DevFwCommon.cpp](../src/VBox/Devices/PC/DevFwCommon.cpp) reads the shared DMI fields.
- [ConsoleImplConfigCommon.cpp](../src/VBox/Main/src-client/ConsoleImplConfigCommon.cpp)
  handles typed ExtraData values. The current wizard prefixes every non-UUID
  identity value with `string:`. Reusing that writer unchanged for numeric DMI
  fields would be incorrect; numeric fields need explicit typed serialization.
- [DevAHCI.cpp](../src/VBox/Devices/Storage/DevAHCI.cpp) and
  [DevNVMe.cpp](../src/VBox/Devices/Storage/DevNVMe.cpp) read the disk identity strings.
- [VirtualBox.xidl](../src/VBox/Main/idl/VirtualBox.xidl) defines the public
  network, CPU, display, TPM, UEFI, integration and bandwidth interfaces.

SMBIOS processor text is not a substitute for actual CPUID features. Likewise,
changing a disk serial is distinct from changing the medium UUID, filesystem
volume serial or Windows installation identity. For reusable Windows images,
use Microsoft's supported image-generalization process rather than assuming
that a new VM UUID regenerates Windows identifiers.
[Microsoft Sysprep guidance](https://learn.microsoft.com/windows-hardware/manufacture/desktop/sysprep--generalize--a-windows-installation?view=windows-11).

## Canvas, WebGL and browser identity

SMBIOS fields describe firmware identity. WebGL driver strings are exposed by
the browser's WebGL implementation and may be restricted by browser privacy
settings. A firmware manufacturer or model edit does not create a new browser
graphics driver or select an arbitrary renderer.
[MDN: WEBGL_debug_renderer_info](https://developer.mozilla.org/en-US/docs/Web/API/WEBGL_debug_renderer_info).

Treat `glcanvas` here as an OpenGL/WebGL-backed canvas, unless a particular
application API is intended. It is not a separate machine configuration key
found in this wizard. A Canvas/WebGL result depends on the guest's graphics
stack and application rendering; fonts and browser protections also matter.
Firefox, for example, documents browser-level canvas readback protection and
font restrictions. These are capabilities of that browser, not SMBIOS fields.
[Mozilla fingerprinting protection](https://support.mozilla.org/en-US/kb/firefox-protection-against-fingerprinting).

Changing vCPU count or RAM is not an exact setter for browser-reported values.
Browsers can report fewer logical CPUs, and reported device memory is an
approximation with implementation-defined bounds.
[MDN: hardwareConcurrency](https://developer.mozilla.org/en-US/docs/Web/API/Navigator/hardwareConcurrency),
[MDN: deviceMemory](https://developer.mozilla.org/en-US/docs/Web/API/Navigator/deviceMemory).

A useful optional Browser section would select the browser family/version,
create a dedicated guest browser profile, apply supported privacy/network
policies and record the effective results. It should not claim that entering
a GPU name or Canvas hash configures all applications or guarantees a unique,
stable or untrackable browser identity. Browser fingerprinting spans multiple
observable layers, including network characteristics.
[W3C fingerprinting guidance](https://w3c.github.io/fingerprinting-guidance/).

Useful browser-specific additions include:

- Separate system-proxy, explicit browser proxy, PAC and bypass-list modes.
  Edge has a `ProxySettings` policy whose mode changes which other fields apply.
  [Microsoft Edge proxy policy](https://learn.microsoft.com/en-us/deployedge/microsoft-edge-policies/proxysettings).
- Explicit browser DNS-over-HTTPS policy, with supported modes and resolver
  validation, instead of assuming Windows DNS settings control every query.
  [Microsoft Edge DoH policy](https://learn.microsoft.com/en-us/DeployEdge/microsoft-edge-browser-policies/dnsoverhttpsmode).
- WebRTC interface/IP handling, with a compatibility explanation for calls
  and media. Chromium provides a dedicated policy for this independently of
  the Windows proxy setting. Browser families have different policy names and
  scopes, so they need separate adapters.
  [Chromium WebRTC policy](https://chromium.googlesource.com/chromium/src/%2B/main/components/policy/resources/templates/policy_definitions/WebRtc/WebRtcIPHandling.yaml).
- Consistent language, time zone, installed font inventory and guest display
  configuration for reproducible testing; browser-level measurement remains
  necessary after applying them.

Changing a guest MAC does not allocate a different public Internet address.
In ordinary NAT, traffic is sent through the host's networking. NAT Network
also permits communication between machines in that shared network.
See the existing [NAT manual](manual/en_US/dita/topics/network_nat.dita) and
[NAT Network manual](manual/en_US/dita/topics/network_nat_service.dita).
Do not describe host-only or shared internal networks as automatic isolation
between all guests. An additional connected NIC also adds a possible route;
verify both adapters when applying guest or browser egress policies.

## Recommended implementation sequence

1. **Separate configuration layers and expose application status.** Move VM
   identity/network/display values out of the unattended-only predicate. Keep
   Windows-only provisioning conditional on supported Windows setup. Show
   whether a value is stored, applied, failed or not yet verified, and its
   application stage: before boot, Windows setup, first sign-in or browser launch.
2. **Extend machine identity, network and display using existing mechanisms.**
   Start with additional string DMI fields, disk identity, per-NIC topology,
   forwarding and explicit VRAM/display choices. Keep experimental CPU changes
   in an advanced compatibility section. Treat TPM/Secure Boot as a validated
   platform configuration rather than unrelated checkboxes.
3. **Add reusable profiles and optional browser provisioning.** Version profile
   files, validate types, preview changes, exclude credentials and do not run
   imported scripts automatically. Keep hardware models separate from unique
   serials/MACs. Preserve identities across normal boots; offer an explicit
   regeneration policy for cloning or creating an independent machine.
4. **Verify effective settings in the guest.** Add a local diagnostic report
   before describing the browser profile as applied. Tests should record the
   OS, browser, Guest Additions, host GPU/driver and execution backend versions.

Keep value objects, validators, COM application and guest/browser provisioning
in separate modules. Avoid growing the existing widget class into a combined
profile serializer, VM controller, Windows script generator and browser manager.

The current clone implementation copies the source machine configuration
before updating selected identifiers and MACs. Audit manually supplied DMI and
device ExtraData during clone/profile work; do not assume changing the machine
UUID regenerates every custom identity field.
[MachineImplCloneVM.cpp](../src/VBox/Main/src-server/MachineImplCloneVM.cpp).

## Validation performed and required coverage

This review cross-checked all ten Windows option keys against the provisioning
generator and all ten existing DMI keys against both firmware validators. No
unwired checkbox or unsupported current DMI key was found by that static check.
It also checked the first-sign-in hook and searched the creation path for the
browser policies described above; no browser-policy implementation was found.

The current GUI regression executable does not cover
`UIWindowsGuestOptions` or its provisioning generator. Before implementing the
expanded controls, add focused tests for:

- Input validation, Unicode/escaping, supported devices and firmware value types.
- Manual installation, unattended Windows 10/11, missing/unsupported ISO and
  hardware-only customization with other guest OSs.
- BIOS and EFI identity readback; disk/controller identity, including cold boot,
  saved state and snapshot restoration. Apply device identity before installation.
- Primary generated MAC versus explicit secondary MAC, duplicate identities,
  named-network availability, port conflicts and host driver availability.
- Guest DNS/proxy/firewall application before and after sign-in, both NICs,
  browser DoH/WebRTC and proxy-failure/fallback behavior using controlled endpoints.
- Local browser measurements: Canvas readback, WebGL availability/renderer/limits,
  optional WebGPU, screen/DPR, locale/time zone, reported CPU/RAM and media APIs.
  A blocked/unsupported API is a reportable result, not a fabricated value.
- Stable normal reboots, explicit clone regeneration and profile import/export
  with secret redaction and no automatic execution of imported content.

No VM configuration, host policy, installed browser or disk image was changed
by this audit. No API or `.xidl` change was made. Most proposed machine controls
can use existing interfaces; any later public API extension needs its own
compatibility review. Graphics/browser settings can affect application behavior
and performance, so qualify representative workloads rather than promising a
particular rendering hash or performance result from the stored configuration.
