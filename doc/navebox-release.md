<!-- $Id$ -->
<!-- Copyright (C) 2026 Oracle and/or its affiliates. SPDX-License-Identifier: GPL-3.0-only -->

# Navebox release and validation guide

Navebox changes the VirtualBox desktop frontend while retaining internal
service, API and VM-file identifiers. Build and qualify the complete set of
matching binaries. Do not replace individual GUI DLLs in another installation.
These instructions define required evidence; they do not certify an existing
artifact as production-ready.

## Build provenance and supported scope

Choose the source baseline and record both the mirror commit and the canonical
SVN revision when available. A larger development version number does not imply
a newer qualified release. Odd build numbers in `Version.kmk` are development
builds. About shows that status and provides Copy Build Information, containing
product/upstream versions, source revision, build type, host target and Qt
version. The copied text excludes VM configuration, paths and credentials.

Prepare an external developer environment using `README.md` and the official
host-specific build instructions. Internal developers use the repository's
environment scripts. Keep machine paths and developer workarounds in
`LocalConfig.kmk`; never copy one developer's file into a release configuration.
Use `KBUILD_*` variables. Build release artifacts with `KBUILD_TYPE=release` in a
separate output tree, and retain the exact toolchain/dependency versions,
configuration options, artifact checksums and build/test logs in the release
manifest. Resolve configure/tool detection failures before claiming a clean
build is reproducible.

State which host OS/architecture, execution backend and guest configurations
are supported. Forced driverless execution deliberately follows a different
hardening path from the support-driver configuration; do not change hardening
flags without reviewing the chosen backend's requirements. Test each backend
that the release claims to support. Document unsupported integrations and
provide matching Guest Additions, or a tested compatibility policy.

## Automated checks

The standard-library packaging checks run without SDKs or a VM:

```text
python src/VBox/Frontends/VirtualBox/testcase/tstNaveboxPackaging.py
```

They check that branded MSI shortcuts launch a packaged executable and use the
process AppUserModelID; brand resources exist; PNG/ICO metadata is consistent;
and all translation catalogs expose the current About strings. The
`Navebox integration checks` GitHub workflow runs these checks. It does not
compile the hypervisor or qualify a Windows installer.

In a configured build environment, build the GUI regression executable:

```text
kmk -C src/VBox/Frontends/VirtualBox VBOX_WITH_TESTCASES=1 tstNaveboxGui
```

Run `tstNaveboxGui` from the platform's `bin/testcase` output, with the matching
`bin` directory and Qt dependencies in the platform's library search path.
The test defaults to Qt's offscreen platform and never creates a COM session,
registers a VM or reads a user's VM configuration. It checks mouse-state
distinctions through the installed icon loader at multiple sizes/scales,
custom-icon fallback, live About translations, scroll preservation, palette
changes, build-info copying, repeated destruction/accessibility-cache cleanup
and styled spinbox geometry. It also checks owned/ownerless dialog frame
centering for normal, maximized and oversized owners, and the neutral
startup-error window, including close/lifetime
behavior. Native-platform runs skip the clipboard check.
Offscreen success must be supplemented by native accessibility and DPI tests.

Compile updated translation catalogs with Qt `lrelease`. New messages without
reviewed translations are explicitly unfinished and fall back to English;
do not mark them translated merely to make a completion counter increase.
`VirtualBox_en.ts` intentionally contains plural forms only. Before declaring
a locale fully supported, review the new translations and test long strings,
keyboard mnemonics and right-to-left layouts. The repository's `updatenls`
target remains the full catalog-maintenance entry point.

## Windows distribution checks

### Windows build entry point

`build.cmd` is the Windows x64 entry point, backed by separate configuration,
pipeline and package-verification modules under `tools/navebox/`. It requires
Python 3.9 or newer. The `check` command also works directly through Python on
other hosts without SDKs:

```text
.\build.cmd doctor
.\build.cmd check
.\build.cmd release
```

The root GNU `Makefile` adds `make dev` and `make prod` for building, deploying
Qt and launching debug and release output. `make build-dev` and `make build`
build and deploy without launching; `make run-dev` and `make run-prod` launch
existing complete output without loading SDK configuration. `make check`,
`make doctor`, `make package` and `make release` wrap the corresponding stages.
`make help` lists the commands. Set `VBOX_JOBS`, `VBOX_BUILD_CONFIG` or
`VBOX_PYTHON` on the Make command line to override their defaults.

The optional JSON key `debug_local_config` defaults to `LocalConfig.kmk`;
`local_config` continues to select the release profile. Both are read without
rewriting them. Build types use separate `out/win.amd64/debug` and
`out/win.amd64/release` trees and separate compile/Qt-deployment logs. App-only
builds skip WiX file checks. Packaging remains release-only. Close running
apps and VMs using an output tree before rebuilding it; launch commands
preserve the caller's `VBOX_USER_HOME` and do not register COM or drivers.

The 2026-11-13 development repair was verified with the full `make dev`
build/deploy/launch pipeline, including a repeat run. Typed bounds and alignment
expressions fix MSVC warnings promoted to errors in Runtime, utilities, C API
tests and driver targets. Public Qt headers are classified as external for
modern MSVC while VBox source warnings stay strict. The YASM ring-0 check now
tests the value of its probed capability; an empty DynamicConfig entry does not
indicate support for `-Wno-segreg-in-64bit`. No assembler or fetched SDK is edited.
Unchanged plugins/translations are not rewritten during deployment. Windows
launches explicitly show the app even when the build shell is hidden.

Debug/release GUI, profile/identity and responsive form tests passed at 100%
and 200% scale, as did the packaging/build helper checks and GPT/BSD raw-image
DVM checks. Native inspection confirmed the checked unattended preference,
four-CPU default, grid controls and compact About dialog. Driver loading,
physical USB passthrough and network-driver runtime still require clean-host
qualification. The build repairs make no public API or XIDL change.

On this development machine, `navebox-build.local.json` points to the existing
machine-local release profile and toolchains. For a new checkout:

1. Copy `navebox-build.example.json` to `navebox-build.local.json` and edit all
   tool paths, including MSVC x64/x86, SDK, Qt, WiX 4, NASM, YASM and XML tools.
   Relative paths resolve against the repository, regardless of shell location.
2. Prepare `LocalConfig.release.kmk` from
   `tools/navebox/LocalConfig.release.example.kmk`, together with the external
   developer setup described above. Set the signing inputs there and resolve
   compiler/SDK compatibility issues locally. The example contains no signing
   credentials and intentionally omits Guest Additions and documentation.
3. Set `local_config` to that file in the JSON configuration. Both local files
   are ignored. `svn_revision` must be explicit; 0 identifies an unversioned
   test build and must not be presented as an actual upstream SVN revision.
4. Run `build.cmd doctor` to check tool entry points, then `build.cmd check`
   and `build.cmd release`. Doctor checks file presence; successful compilation
   and release qualification are separate requirements.

`release` runs compilation, Qt deployment, MSI/EXE packaging and read-only MSI
verification, then exports artifacts, `build-manifest.json`, `README-FIRST.txt`
and `SHA256SUMS.txt` under `out/win.amd64/release/delivery/`. Logs and extracted
verification files are under `prebuild/navebox-build/`. The verifier checks the
product/publisher, setup artwork, UI strings, core payload, BIOS bitmap and
unchanged upstream license. It never executes installation actions.

Individual stages and a different local configuration are available:

```text
.\build.cmd compile --jobs 8
.\build.cmd compile --build-type debug --jobs 8
.\build.cmd dev
.\build.cmd prod
.\build.cmd run --build-type debug
.\build.cmd package --jobs 8
.\build.cmd release --config path/to/local-build.json
```

`compile` builds binaries and deploys Qt; `package` uses matching existing release output,
stages Qt and builds/verifies installers. Use `release` for the complete
sequence after source changes. The helper does not download dependencies,
create/install certificates, register COM/services/drivers, install the app,
or alter Windows security settings. The current local certificate is only a
test identity; ordinary Windows driver trust remains unqualified.

The setup title, Installed Apps entry, publisher display, Start menu and fresh
default folder use Navebox. Copyright, component license text, compatibility
registry keys, COM identifiers and the MSI upgrade identity retain their
upstream meanings. An upgrade may reuse an existing installation directory.
The EXE and MSI therefore still require upgrade/coexistence qualification.

Build the normal installer targets in a release environment with the required
WiX tools and signing credentials. The frontend targets produce `Navebox.exe`
and `NaveboxVM.exe`, plus `NaveboxVM.dll` for hardened builds.
`NaveboxManifest` stages the Windows visual manifest and its icons. File
associations, shortcuts and post-install launch all use `Navebox.exe`.
The verifier rejects any installed filename containing `VirtualBox`.

Windows builds use `Navebox.xml` for global settings. Existing profiles can
read `VirtualBox.xml` until Navebox saves the settings under the new name.
New profiles use `.Navebox` under the user's home directory unless
`VBOX_USER_HOME` specifies a different path. Windows SDK consumers must use
`Navebox.h`, `Navebox.idl`, `Navebox_i.c` and `Navebox.tlb` with the existing
COM interfaces and identifiers.

### Moving the application to another computer

`Navebox.exe` is an entry point into a complete Navebox installation. Copying
that executable alone does not produce a portable application. The destination
needs the matching frontend/backend DLLs, COM registration and VBoxSDS service,
plus the Qt libraries/plugins and firmware payloads required by the selected
features. The Windows installer sources already describe these components.
Registering COM to a directory that is later moved leaves stale absolute paths.

Prefer a release installer for end-user distribution. The destination does not
need Visual Studio, the Windows/Qt SDKs, Python build tools or this source tree
to run the normal desktop application. It needs a supported Windows version
and architecture, the runtime dependencies and an available execution backend.
Optional integrations, including Python bindings, have their own prerequisites.
Do not require users to install a separate Oracle VirtualBox build: internal
COM and service identifiers are shared and ownership must be handled by the
installer's upgrade/repair logic.

The current machine-local development configuration is not a release profile:
it forces driverless execution, disables hardening and installer generation,
omits Guest Additions and documentation, and contains local SDK paths. Changing
only `KBUILD_TYPE` does not remove these overrides. Prepare a separate release
configuration and output tree. For a conventional Windows x64 package, remove
the developer overrides for `VBOX_WITH_DRIVERLESS_FORCED`,
`VBOX_WITH_DRIVERLESS_NEM_FALLBACK` and `VBOX_WITHOUT_HARDENING`, retain the normal
Windows hardening defaults, and enable `VBOX_WITH_INSTALLER`. Build and package
the matching support driver and optional network/USB drivers that the product
claims to provide. Merely copying another installation's drivers is not a
replacement for building and qualifying a matching set.

Once configuration, SDKs, signing inputs and payloads are ready, the build
sequence in the prepared developer shell is:

```text
kmk KBUILD_TYPE=release
kmk KBUILD_TYPE=release NaveboxManifest
kmk KBUILD_TYPE=release packing
```

These commands describe the underlying kBuild pipeline. The helper above has
been exercised with a separate machine-local release configuration; a local
test build does not qualify a public release. This tree's
Windows installer uses WiX 4 (the default tool path in `Config.kmk` is v4.0.5),
not older instructions based on `candle.exe`/`light.exe`. A source build with
forced driverless execution is not by itself a driver-free installer: the
current MSI application module still includes the support-driver components.

Deployment dependencies must be shipped or installed explicitly:

- Qt runtime libraries and plugins, including the Windows platform plugin.
  Stage the matching SDK's release DLLs/plugins in the build's `bin` directory
  before packing. `VBOX_WITH_QT_PAYLOAD` includes these staged files in the MSI,
  including the ICO/JPEG/SVG loaders, Windows TLS and network-information
  plugins used with the public Qt SDK. Qt's `windeployqt` is useful
  for dependency inspection/staging, but does not register VirtualBox COM,
  install its services/drivers, or find every dynamically loaded VBox module.
- The official Microsoft Visual C++ v14 Redistributable matching the binary
  architecture and at least the MSVC toolset version used to build it. Include
  the runtime for any shipped 32-bit helper components as well. Users need the
  runtime, not the compiler toolchain.
- Appropriately signed kernel drivers for a driver-backed release. Normal
  Windows driver-signing policy remains part of the deployment requirements.
- Matching Guest Additions/documentation and optional feature payloads, or an
  explicit, tested policy for features that are excluded.

Installing COM/services/drivers normally requires administrator rights. Daily
Manager and VM use should work as an ordinary user after installation. A ZIP
of a developer `bin` directory can be useful for controlled testing after
deployment/registration, but is not a zero-install portable distribution.

### Windows execution backends

The host execution backend is distinct from the VM's **Hyper-V
paravirtualization provider**. The latter is an interface presented to a Windows
guest and can also be used with direct VT-x/AMD-V execution; its selection alone
does not prove that the host is running Microsoft's hypervisor.

| Destination capability | Forced-driverless Windows x64 build | Qualified conventional driver-backed build |
| --- | --- | --- |
| Hyper-V and Windows Hypervisor Platform usable | NEM/WHP execution, subject to supported capabilities | NEM/WHP execution; test this path separately |
| WHP unavailable, VT-x/AMD-V enabled and available | No automatic HM fallback; ordinary VM startup fails | HM can use VT-x/AMD-V via the matching installed VBoxSup driver |
| Virtualization disabled in firmware | No usable standard backend | Enable the required firmware setting before using HM/NEM |
| CPU lacks required virtualization features | No supported HM/NEM path | No supported HM/NEM path |

`VBOX_WITH_DRIVERLESS_FORCED` adds `SUPR3INIT_F_DRIVERLESS` in `SUPLib.cpp`.
On x86/amd64, `HMR3-x86.cpp` defaults `FallbackToIEM` to false. The presence of
the IEM interpreter in the source therefore does not provide an automatic,
qualified software-emulation fallback. Any explicit interpreter/recompiler
profile needs its own feature, performance and guest compatibility validation.

When WHP is absent, distinguish an unavailable/disabled Windows feature from
missing CPU virtualization support. The Hyper-V role, its management tools and
WHP are different components. A Windows edition without the full Hyper-V role
does not, by itself, establish which backend capabilities are available. Query
WHP capabilities and verify firmware/driver status rather than inferring them
from a GUI checkbox. A conventional package should select an available backend
and explain missing prerequisites before attempting to start a VM.

Primary deployment references:
[Qt Windows deployment](https://doc.qt.io/qt-6/windows-deployment.html),
[Microsoft C++ runtime](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist),
[Windows driver signing](https://learn.microsoft.com/en-us/windows-hardware/drivers/install/kernel-mode-code-signing-policy--windows-vista-and-later-),
[Windows Hypervisor Platform API](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-platform/hypervisor-platform),
[VirtualBox with Hyper-V](https://docs.oracle.com/en/virtualization/virtualbox/7.2/user/AdvancedTopics.html).

### Clean-host acceptance

On disposable clean hosts, verify:

1. Fresh install, first launch and VM creation as an ordinary user, without
   personal COM-registry repair scripts or SDK paths.
2. Both executable entry points, matching manifests, icons, taskbar grouping,
   pinned shortcuts and VM-file associations.
3. Upgrade from the previously supported package, repair and uninstall;
   check that old shortcuts and stale launcher copies do not remain.
4. Binary/package signatures and trust chain, file permissions and checksums.
5. Required Qt plugins, translations, runtime DLLs, documentation and Guest
   Additions availability. Exercise features that depend on those payloads.
6. VM/configuration compatibility when Oracle VirtualBox is present. Internal
   service and API names remain shared; do not advertise isolated side-by-side
   installations without testing installation ownership and upgrade behavior.

XML parsing and shortcut assertions do not replace WiX compilation, MSI
validation, Authenticode verification or clean-host installation tests.

For developer builds moved to another directory, Windows COM and VBoxSDS
registrations can still point to the old path. `REGDB_E_CLASSNOTREG` at startup
requires checking the effective 64-bit VirtualBoxClient `InprocServer32`, the
VirtualBox `LocalServer32` and the VBoxSDS service executable. Compare them with
the matching build directory before attempting repair. Close all managers and
VM processes, back up the affected registrations and repair with administrator
rights. A MIDL-proxy build registers its classes via the matching
`VBoxProxyStub.dll`; registering `VBoxC.dll` alone is insufficient. Do not run a
different installation's repair utility or overwrite the 32-bit registration
when repairing only a 64-bit developer build. The application does not change
these system registrations on startup.

## Native GUI and performance acceptance

- Repeatedly open and cancel Settings while navigating Storage, Network,
  System and menu-editor split buttons. Exercise UIAutomation and a real
  screen reader; check child indexing, stale providers and process lifetime.
- Verify all five mouse status states and all host-key capture/pressed states.
  Check light/dark/high-contrast palettes, selected rows and disabled controls.
- Change language and theme with About already open. Verify the unified page
  keeps its scroll position and that Contact, credits, and Copy Build Information
  are reachable by keyboard on a small screen.
- Test 100%, 125%, 150%, 175%, 200% and higher supported scaling, including
  moving windows between monitors. The preview frame no longer requires
  legacy bitmap resolutions.
- Measure cold startup, Settings load, event-loop p95/p99 latency, idle CPU,
  resident memory and repeated open/close behavior. Include realistic VM-list
  sizes and running-VM previews; record hardware, backend and build type.
- Optimize icon rasterization/cache size only after a representative profile.
  A fast cache microbenchmark is not an application performance budget.

## VMM, storage and recovery gates

The exit-history fix in `EMAll.cpp` must be validated independently of frontend
tests. Cover repeated successful probes with zero exit distance, valid
positive distances, success/failure return codes and action/continue-index
transitions. Exercise interpreter/recompiler and ring contexts where supported,
and every claimed NEM/HM backend. Do not publish exploit-like fixtures.

Run the relevant Runtime/Storage testcases and ValidationKit for the supported
scope. VM acceptance includes BIOS/EFI boot, SMP, pause/resume, saved-state
restore, snapshots, sustained disk/network workloads, shutdown and recovery
after process/host interruption. Check disk integrity and host/guest isolation.
Use disposable fixtures and known data; never use customer VMs as crash-test
fixtures. Record the exact coverage and any remaining exclusions.

For the new-VM BIOS boot order, create a VM through the wizard with a new
disk and a Windows installation ISO, with unattended installation disabled.
Check the saved order is Hard Disk, Optical, Floppy, None. On the first start,
the blank disk must fall through to the ISO. Install onto the blank disk and
leave the ISO attached across the first restart and a later cold boot; both
must boot the hard disk and continue Windows setup or start Windows. Also
check unattended installation, EFI, existing-disk and no-disk creation paths.
Use copies when checking an existing installation that returns to the ISO.

Qualify Android Phones separately using the [phone validation matrix](navebox-phones.md#validation-and-release-gate).
Test the installed package with an unmodified supported Android SDK, including
two-device isolation, supported APK installation and snapshots. If fleet usage
is supported, measure creation throughput, concurrent starts and status/action
latency at the advertised capacity. Record the host RAM, disk and GPU budgets
and test recovery when they are exhausted.

## Release decision and operations

The 2026-11-06 Windows development build passed the phone, GUI and package
source regressions. The existing MSI and setup executable are older than this
build and signed with a local test certificate outside the normal trust chain.
Their manifest records revision 0 and `release_qualified: false`. A clean-host
install and upgrade with the current payload remain required. The Android
two-device run also exposed intermittent GPU Auto failures. Software Graphics
passed the two-device check, with larger concurrent and soak workloads still
to qualify. See [Android results](navebox-phones.md#multi-phone-checks-2026-11-06).

Do not promote a development folder or an unsigned local build to a qualified
distribution. Require a clean build, passing regression matrix, validated
signed package, dependency/license inventory, supported-locale review and
documented recovery path. Choose soak duration and performance limits from the
intended workload, then preserve the results in the release manifest.

Assign ownership for security updates, upstream patch intake, incident handling
and rollback. Keep the private disclosure route in `SECURITY.md` for upstream
security issues. Explain which update channel belongs to Navebox; do not
silently replace a fork installation with another product's package. Reuse
the existing log viewer and VBoxBugReport for diagnostics, allowing users to
review/redact exported data. No telemetry or automatic updater is enabled by
these frontend changes.
