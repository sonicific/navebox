# Interrupted Windows Setup in a development build

The `test-4` incident on 2026-11-14 showed a VM process failure during Windows
specialization, followed by the guest's "computer restarted unexpectedly" loop.
The first-sign-in provisioning command had not run: the guest had no
`C:\vboxpostinstall.log`.

The VM's previous log ended in `TMNotifyEndOfExecution`, with the assertion
`NEMR3NeedSpecialWaitMethod(pVM) || (cTicks <= uCpuHz << 2)` and an unhandled
breakpoint exception. The VM used the Windows native hypervisor backend in
driverless mode. `NEMR3NeedSpecialWaitMethod` describes the EMT halt policy, not
a bound on native execution-call duration. In particular, `WHvRunVirtualProcessor`
can block synchronously until a native exit is requested even with native APIC
emulation. Ring-3 NEM execution now uses the existing long-interval exception
independently of that halt policy. The four-second assertion remains for other
execution paths. No guest timer or virtual TSC configuration is changed.

A consistent diagnostic disk copy contained these Windows Setup traces:

- Specialization and servicing work immediately before the VM process failure.
- Subsequent `windeploy.exe` failures with `0x8007001F` / exit code `0x1f`.
- `SYSTEM\Setup\Status\ChildCompletion\setup.exe` still set to `1`.
- A 9,987-byte `C:\Windows\Panther\unattend.xml` containing only zero bytes,
  while the original 11,099-byte host answer file was well-formed XML.

Changing only the child-completion flag on the diagnostic clone changed the
failure to "Windows could not complete the installation". Its OOBE log then
reported `0x800705B9` while deserializing the zero-filled cached answer file.
That repair is insufficient on its own; the intact original answer file is also
needed to test completing this installation. Preserve credentials in that file
locally and do not include its contents in diagnostic reports.

After restoring the original answer file on the clone, Windows completed OOBE:
`IMAGE_STATE_COMPLETE`, `oobeldr.exe` and `windeploy.exe` exit code `0x0`.
The first-sign-in provisioning command then started. These setup results alone
do not establish that Chrome finished installing or that the desktop is ready.

Final recovery on the original `test-4` was verified at its Windows desktop.
The desktop contained `tune2socks`, the Google Chrome shortcut and the setup
report. Opening that report showed `Completed: tune2socks` and
`Completed: Google Chrome`. The Chrome helper writes success only after an
accepted MSI exit code and validation of the installed Google-signed executable.
The original VM was left running with that report open. The QA VM was powered
off, retaining its disk, snapshots and diagnostic logs.

The timer fix prevents the observed VM process failure. It does not automatically
complete an already interrupted guest installation. Test recovery against a disk
copy first; do not treat a successful registry edit alone as proof of a complete
Windows installation. Check the final setup logs, desktop and provisioning report.

During diagnosis, a second issue affected saved-state restoration: local builds
write revision `0`, which the reader previously rejected unconditionally. A
revision-zero reader now accepts revision-zero states only when major, minor and
build numbers match exactly. Normal version bounds, header CRC, stream CRC and
per-unit validation remain in place. This changes neither the saved-state format
nor public API/XIDL definitions.

A live-snapshot backup also exposed an existing state-machine error when an
external pause completed during the live pass. The suspend rendezvous accepted
`SUSPENDED_EXT_LS` and `SUSPENDED_LS`, then incorrectly asserted that the VM was
still `SUSPENDING_LS`. It now leaves already suspended devices alone and lets
step 2 process the existing suspended state. A real four-CPU Windows clone
completed both a normal live snapshot and a live snapshot with an external
pause after this fix. The original VM has a separate powered-off rollback
snapshot; the failed live snapshot is not a usable backup.

Avoid concurrent `debugvm osdetect` and pause operations on a running SMP VM
during recovery. A separate inspection attempt deadlocked with EMT(0) waiting
for a priority register query on EMT(3), while the other EMTs waited for the
pause rendezvous to include EMT(0). The host stacks were retained locally.
That attempt was abandoned and the original powered-off rollback point was
restored before repeating the Windows PE repair. This debugger limitation is
not addressed by the timing or saved-state patches.

Validation targets are `tstTMAccounting` and `tstSSMRevision` in
`src/VBox/VMM/testcase`. The timing test uses private VM/CPU fixtures and the
production NEM-enabled TM source, since `VMMStatic` normally excludes NEM.
It checks short intervals, the four-second boundary and five/twelve-second
native intervals with the Windows special-wait policy disabled. The saved-state
test writes and reads a real data unit, rejects a revision-zero state from a
different build, and checks that a valid header CRC does not bypass the stream
CRC. An optional saved-state filename is validated read-only.

On the affected Windows host, both dedicated regressions passed in debug and
release, and the real saved state was checksum-validated and restored. The
release `SSMStandalone`, `VBoxSVC` and VMM targets also built. The existing
`tstVMMUnitTests-1` could not create its driverless test VM on this host
(`VERR_LDRVI_UNSUPPORTED_ARCH`); the dedicated accounting fixture avoids that
unrelated initialization path. Runtime recovery qualification uses the separate
disk clone rather than claiming that synthetic tests complete Windows Setup.

Execution-time accounting diagnostics, local saved-state admission and the
live-save suspend rendezvous are affected. No host driver, host security setting,
guest disk layout or setup completion flag is changed by the product patch. Non-Windows hosts and ring-0
execution still need their normal platform qualification.

Native-call behavior: [Microsoft WHvRunVirtualProcessor documentation](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-platform/funcs/whvrunvirtualprocessor).
