<!-- $Id$ -->
<!-- Copyright (C) 2026 Oracle and/or its affiliates. SPDX-License-Identifier: GPL-3.0-only -->

# New machine customization

The creation wizard now separates virtual hardware from Windows first-sign-in
provisioning. Network attachment, NIC model, MAC, firmware identity, graphics
and sound controls work with manual installation, another OS, or no ISO.
DNS, proxy, locale, Windows policies and PowerShell remain available only for
supported unattended Windows 10/11 installation. Disabled guest options cannot
produce a post-install command.

The unattended preference starts checked and is retained while choosing media;
execution still requires a supported ISO. New machines default to four CPUs,
clamped to the host editor's range, and keep an explicitly edited count when the
OS selection changes. Customization forms use equal-width columns, stack on
narrow windows, and preserve RTL order. Time zone now lives with regional
settings in the Windows panel. Creation actions include icons. About uses a
smaller hero/version badge and one contact/attribution surface, with name and
email on the same row.

## Stable, distinct identities

Opening a new wizard generates a system UUID, system/motherboard/chassis
serials, and two locally administered unicast MACs. Values remain fixed while
editing and across normal boots. Built-in presets preserve them. The explicit
regeneration button replaces these values together, preserving hardware models.
Required values cannot be empty, zero UUIDs or the zero firmware placeholder.
Models, memory, CPU counts and other non-unique capabilities may be identical.

Before creating files and again before/after registration, the wizard checks
configured identity values against registered machines in the current profile.
The UUID check includes hardware and machine UUIDs and both BIOS/EFI overrides.
The MAC check scans every supported adapter slot of each registered machine,
including disabled adapters. Comparison ignores serial case, UUID braces and
MAC separators/case. A conflict blocks creation with the conflicting field and
machine name. Inaccessible machines block verification rather than being skipped.
After-registration conflicts are unregistered before any disks are attached.

This is a creation-wizard guarantee within the checked registry, not a global
identity service. Unregistered machines, other user profiles, later manual/API
changes, imported VMs and clones are outside this check. Clone options can
preserve identifiers, and explicit DMI overrides may be copied. Use a fresh
creation wizard and profile for an independent machine. VM identity does not
regenerate a reused Windows disk's SID, MachineGuid, accounts, browser data or
application identities. Existing disks are not rewritten or generalized.

## Controls and reusable profiles

Additional supported firmware strings cover system SKU/family, motherboard
version/asset tag, and chassis manufacturer/version/serial/asset tag. Every
non-UUID DMI value uses an explicit `string:` configuration type. The hardware
UUID follows the selected system UUID. Values are applied before first boot.

Primary networking offers NAT, bridged, internal, host-only, NAT Network and
disconnected modes, a cable state and optional second NAT adapter. Host-only
interfaces and NAT Networks must already exist. Shared names may connect guests
to each other. NAT and a new MAC do not provide a distinct public IP. VMSVGA is
available alongside the existing graphics models; driver/OS support still matters.

Customization profiles are version 1 JSON with an allowlist and a 64 KiB limit.
They exclude UUIDs, serials, MACs, credentials and scripts. Import validates a
temporary editor, including host network availability, enum values, ranges and
guest settings. Failed import leaves the live editor and identity unchanged.
Successful import clears any selected script and generates new unique values.
CPU/RAM, disks, installation media and account settings are configured separately.
Network names/endpoints may still be sensitive; profile files are local user data.

Rollback deletes only newly created disks owned by this wizard. It never passes
an existing disk or installation ISO to `DeleteConfig`. Failed unregister leaves
registered resources intact rather than recursively cleaning their folder.

## Browser verification

Use **Fingerprints → Export offline browser diagnostics**, copy the HTML into
the guest and open it in the target browser. It reports observed 2D Canvas
SHA-256 and text width, WebGL1/2 renderer information, extensions and limits,
screen/viewport/DPR, language/time zone, and reported CPU/memory capabilities.
Unavailable APIs are reported explicitly. The file has no external dependencies,
uses a restrictive CSP with `connect-src 'none'`, performs no network requests,
and saves JSON only on request. Report files contain local device/browser data.

There is no arbitrary Canvas/WebGL/vendor override or promise of unique browser
fingerprints. WebGL exposes the browser/driver's capabilities and its debug
extension may be blocked by privacy settings. SHA-256 requires the browser's
SubtleCrypto API. See [MDN WebGL renderer information](https://developer.mozilla.org/en-US/docs/Web/API/WEBGL_debug_renderer_info)
and [MDN digest](https://developer.mozilla.org/en-US/docs/Web/API/SubtleCrypto/digest).
The offline report cannot verify public IP, DNS routing, proxy enforcement or
WebRTC exposure. Browser policies, per-browser profiles, disk model overrides,
NAT forwarding, TPM/Secure Boot and static guest networking remain separate work.

## Validation and remaining coverage

Validated on the Windows x64 development host on 2026-11-13:

| Check | Result |
| --- | --- |
| Debug/release `Navebox`, `UICommon`, `tstNaveboxNewVM` builds | Passed |
| New VM editor/profile tests at 100% and 200% scale, both builds | Passed |
| BIOS/EFI identity/network helper and registry integration, both builds | Passed |
| Existing `tstNaveboxGui`, both builds | Passed |
| Existing build-command Python tests | 17 passed |
| 18 DMI keys versus both firmware allowlists; changed XML parsing | Passed |
| Offline HTML in isolated headless Edge, Canvas/WebGL report generation | Passed |
| `git diff --check` | Passed |
| `scm --check-run` | New code clean; existing Makefile findings match baseline |

The COM server registered on this development host is the debug VBoxSVC; both
frontend integration runs use that server. Build output retains the existing
Qt entry-point `LNK4291` warning and kBuild notices. SVN is not installed on this
host; SCM was run on review copies with only SVN metadata checks disabled. Its
remaining Makefile formatting suggestions were compared against `HEAD` and are
unchanged. New files need the usual `svn-ps.cmd -a` properties when submitted to SVN.

Local build/test logs and panel renders are under
`prebuild/navebox-build/newvm-*`; the host browser smoke report is
`prebuild/navebox-build/browser-qa-report.json`. They are ignored QA artifacts.

Build the narrow frontend and `tstNaveboxNewVM` with `VBOX_WITH_TESTCASES=1`.
The test uses the installed UICommon and Qt resources. Offscreen tests cover
stable/generated identities, canonical collisions, required fields, duplicate
adapter MACs, six attachment modes, unavailable named networks, atomic profile
rejection, enum/range/type checks, script/identity exclusion, and provisioning
gating. `VBOX_NEWVM_TEST_SNAPSHOTS` optionally exports real panel renders.

The opt-in registry integration test requires `VBOX_NEWVM_TEST_REGISTRY=1`, an
empty `VBOX_USER_HOME`, and a marker file named `navebox-newvm-test-profile` in
that directory. It verifies the connected service uses exactly that profile
before any mutation. It creates BIOS and EFI machine configurations without
disks, applies the actual identity/network helper, checks persistence and each
unique field collision, catches a disabled adapter 8 MAC, then unregisters and
deletes only those QA configurations. Run it only in a disposable profile.

The Windows host validation also exercises the diagnostic HTML using an isolated
headless Edge profile, producing a real Canvas hash and WebGL reports. That is a
host browser smoke test; it does not qualify the target Windows Tiny guest.
Offscreen panel renders support layout inspection while the desktop is locked.

Manual qualification still required:

1. Complete the native wizard with no ISO, a manual ISO and unattended Windows
   10/11; check actual first-sign-in DNS/proxy/locale/policy results.
2. Cold boot BIOS/EFI guests and compare SMBIOS UUID/serials against the saved
   configuration; repeat normal reboot, saved state and snapshot restore.
3. Exercise bridged/host-only/NAT Network connectivity using real host drivers;
   check internal-network sharing and disconnected/cable behavior.
4. Run the offline diagnostic in each target guest browser with the intended
   Guest Additions/graphics driver. Compare several boots and API-blocked cases.
5. Exercise concurrent creation and inaccessible registered machines; force
   attachment/register/unregister failures and verify existing disk/ISO hashes.

Post-install provisioning supports both host files/folders and direct HTTPS links.
New Windows wizards select Chrome and the embedded `post-install/tune2socks`
folder by default. The folder is copied first to Desktop; scripts and drivers
in that folder are not run. Chrome uses a separate PowerShell helper from
`post-install/install_chrome.ps1`, downloads the official architecture-specific
MSI inside the guest, validates its Google LLC Authenticode signature, and runs
MSI silently. Both actions can be removed or restored in the editor. The original
VBS file is not executed by unattended setup. See `post-install/README.md`.
The editor lives in `UIWindowsPostInstallEditor`; validation and immutable ISO
snapshotting live in `UIWindowsPostInstall`, and the PowerShell 5.1 runner is a
separate resource. The wizard passes the ISO through the existing unattended
`UserPayloadIsoPath` API. Files run only for selected installation actions;
custom downloaded installers require SHA-256, while the fixed Chrome preset
requires its valid Google publisher signature. Host selections are copied before media
creation, with reparse points rejected, bounded size/depth/count, cancellable
progress and atomic ISO output. Generated ASCII media paths and JSON metadata
preserve original Unicode names without relying on optical-media name conversion.
The payload ISO remains beside the VM because the auxiliary VISO references it.
Profile files omit payloads; importing a profile clears executable selections.

`tstNaveboxNewVM` mounts and reads a real generated ISO, checks immutable snapshots,
Unicode/nested/empty/long-name entries, invalid URLs/paths/hashes and conflicting
destinations. Run the separate Windows PowerShell 5.1 runner regression with:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File src/VBox/Frontends/VirtualBox/testcase/tstNaveboxPostInstall.ps1 -ScratchRoot prebuild/postinstall-qa
```

This harness redirects known folders into its scratch directory and mocks all
installer launches and HTTP responses. The execution-policy flag applies only
to that test process. The ISO regression optionally accepts
`VBOX_POSTINSTALL_TEST_ISO` to exercise remastering with real Windows media,
without registering or booting a VM. Completing first-sign-in on Windows 10/11, real
HTTPS downloads and vendor silent installers still requires guest qualification.

No public API or XIDL change is required. New random identifiers can change
software licensing/device recognition for newly created machines. Existing VMs
are not migrated. COM scanning adds work proportional to the registered machine
and adapter count when creating a VM, not during boot. No host network, firewall,
browser security policy or existing guest disk is changed by these tests.
