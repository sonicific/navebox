# Default Windows setup

New unattended Windows 10/11 VMs start with these Post-install items selected:

- Copy the complete `tune2socks` folder to the first user's Desktop.
- Download and silently install the current stable Google Chrome MSI for the
  guest's x86/x64 architecture. The installer must have a valid Authenticode
  signature with the Google LLC publisher and organization before it can run.

Both items are visible and removable in Create New Machine → Post-install.
The **Add Chrome + tune2socks** button restores missing items after removal or
profile import. Other selections are retained.

The folder is embedded in the app and snapshotted into the VM's payload ISO.
The installer helper is `install_chrome.ps1`, invoked by the existing guest
first-sign-in runner. The original `install_chrome.vbs` remains available for
manual use; automatic setup uses the PowerShell helper to avoid interactive
elevation and an open CMD window.

Chrome requires guest internet access. Setup preserves an existing, signed
system Chrome installation. A Desktop report records each result; the Chrome
MSI log is under `%LOCALAPPDATA%\Navebox\Setup\<media-id>\chrome-install.log`.
Installers are removed from that working directory when the attempt finishes.

`tune2socks/start.bat`, `tun2socks.exe`, DLLs and driver files are copied as data.
The copy operation does not launch the proxy client or install its driver.
Update the source folder and rebuild the app to ship changed bundle contents;
new files also need entries in `VirtualBoxDiagnostics.qrc`.

This feature uses the existing unattended payload API. Existing VM disks and
host Chrome, proxy settings and drivers are not modified.

Chrome MSI deployment reference: [Google's deployment guide](https://support.google.com/chrome/a/answer/7650247?hl=en).
