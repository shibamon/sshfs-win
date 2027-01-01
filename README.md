<h1 align="center">
    <img src="art/sshfs-glow.png" width="256"/>
    <br/>
    <br/>
    SSHFS-Win &middot; SSHFS for Windows
</h1>

<p align="center">
    <b>Download</b><br>
    <a href="https://github.com/billziss-gh/sshfs-win/releases/latest">
        <img src="https://img.shields.io/github/release/billziss-gh/sshfs-win.svg?label=stable&style=for-the-badge"/>
    </a>
    <a href="https://github.com/billziss-gh/sshfs-win/releases">
        <img src="https://img.shields.io/github/release/billziss-gh/sshfs-win/all.svg?label=latest&colorB=e52e4b&style=for-the-badge"/>
    </a>
    <!-- a href="https://chocolatey.org/packages/sshfs">
        <img src="https://img.shields.io/badge/choco-install%20sshfs-black.svg?style=for-the-badge"/>
    </a -->
</p>

<p align="center">
    <b>GUI Frontends</b><br>
    <a href="https://github.com/mhogomchungu/sirikali/releases/latest">
        <img src="https://img.shields.io/github/release/mhogomchungu/sirikali.svg?label=SiriKali&style=for-the-badge"/>
    </a>
    <a href="https://github.com/evsar3/sshfs-win-manager/releases/latest">
        <img src="https://img.shields.io/github/release/evsar3/sshfs-win-manager.svg?label=SSHFS-Win-Manager&style=for-the-badge"/>
    </a>
    <a href="https://github.com/gregorkrebs/neosshwinmanager/releases/latest">
        <img src="https://img.shields.io/github/release/gregorkrebs/neosshwinmanager.svg?label=NEO%20SSH-Win%20Manager&style=for-the-badge"/>
    </a>
    <a href="https://github.com/huangzhenming/sshfs-win-tray/releases/latest">
        <img src="https://img.shields.io/github/release/huangzhenming/sshfs-win-tray.svg?label=sshfs-win-tray&style=for-the-badge"/>
    </a>
</p>

SSHFS-Win is a minimal port of [SSHFS](https://github.com/libfuse/sshfs) to Windows. Under the hood it uses [Cygwin](https://cygwin.com) for the POSIX environment and [WinFsp](https://github.com/billziss-gh/winfsp) for the FUSE functionality.

## Installation

- Install the latest version of [WinFsp](https://github.com/billziss-gh/winfsp/releases/latest).
- Install the latest version of [SSHFS-Win](https://github.com/billziss-gh/sshfs-win/releases). Choose the x64 or x86 installer according to your computer's architecture.
- Install [OpenSSH Preview](https://learn.microsoft.com/windows/package-manager/winget/) with:
  `winget install Microsoft.OpenSSH.Preview`

These components can also be installed with [WinGet](https://github.com/microsoft/winget-cli):

```console
winget install SSHFS-Win.SSHFS-Win
winget install Microsoft.OpenSSH.Preview
```

## Building

Build instructions were moved to [BUILD.md](BUILD.md).

## Basic Usage

Once you have installed WinFsp and SSHFS-Win you can map a network drive to a directory on an SSHFS host using Windows Explorer or the `net use` command.


### Windows Explorer

In Windows Explorer select This PC > Map Network Drive and enter the desired drive letter and SSHFS path using the following UNC syntax:

    \\sshfs\REMUSER@HOST[\PATH]

`\\sshfs\...` and `\\sshfs.r\...` use key-based authentication flow (OpenSSH config and agent behavior) and do not force a credentials dialog.
If you explicitly need password dialog flow, use `\\sshfs.p\...` or `\\sshfs.pr\...`. You may choose to save these credentials with the Windows Credential Manager in which case you will not be prompted again.

In order to unmap the drive, right-click on the drive icon in Windows Explorer and select Disconnect.

<p align="center">
<img src="cap.gif" height="450"/>
</p>

### Command Line

You can map a network drive from the command line using the `net use` command:

```
> net use X: \\sshfs\billziss@mac2018.local
The password is invalid for \\sshfs\billziss@mac2018.local.

Enter the user name for 'sshfs': billziss
Enter the password for sshfs:
The command completed successfully.
```

You can list your `net use` drives:

```
$ net use
New connections will be remembered.


Status       Local     Remote                    Network

-------------------------------------------------------------------------------
             X:        \\sshfs\billziss@mac2018.local
                                                WinFsp.Np
The command completed successfully.
```

Finally you can unmap the drive as follows:

```
$ net use X: /delete
X: was deleted successfully.
```

### Saving credentials from command line

You can pre-store credentials with `cmdkey` and then map with `net use`:

```console
cmdkey /generic:\\sshfs\\REMUSER@HOST /user:REMUSER /pass:PASSWORD
net use X: \\sshfs\REMUSER@HOST
```

For non-default ports, include `!PORT` in both commands:

```console
cmdkey /generic:\\sshfs\\REMUSER@HOST!2222 /user:REMUSER /pass:PASSWORD
net use X: \\sshfs\REMUSER@HOST!2222
```

## UNC Syntax

The complete UNC syntax is as follows:

    \\sshfs\[LOCUSER=]REMUSER@HOST[!PORT][\PATH]
    \\sshfs.r\[LOCUSER=]REMUSER@HOST[!PORT][\PATH]
    \\sshfs.p\[LOCUSER=]REMUSER@HOST[!PORT][\PATH]
    \\sshfs.pr\[LOCUSER=]REMUSER@HOST[!PORT][\PATH]
    \\sshfs.k\[LOCUSER=]REMUSER@HOST[!PORT][\PATH]
    \\sshfs.kr\[LOCUSER=]REMUSER@HOST[!PORT][\PATH]

- `REMUSER` is the remote user (i.e. the user on the SSHFS host whose credentials are being used for access).
- `HOST` is the SSHFS host.
- `PORT` is the remote port on the SSHFS host (optional; default is 22).
- `PATH` is the remote path. This is interpreted as follows:
    - The `sshfs` prefix maps to `HOST:~REMUSER/PATH` on the SSHFS host (i.e. relative to `REMUSER`'s home directory), and uses key-based flow.
    - The `sshfs.r` prefix maps to `HOST:/PATH` on the SSHFS host (i.e. relative to the `HOST`'s root directory), and uses key-based flow.
    - The `sshfs.p` prefix maps to `HOST:~REMUSER/PATH` and uses password-dialog flow.
    - The `sshfs.pr` prefix maps to `HOST:/PATH` and uses password-dialog flow.
    - The `sshfs.k` prefix maps to `HOST:~REMUSER/PATH` and uses the key-based flow (no credential manager password exchange).
    - The `sshfs.kr` prefix maps to `HOST:/PATH` and uses the key-based flow (no credential manager password exchange).
- `LOCUSER` is the local Windows user (optional; `USERNAME` or `DOMAIN+USERNAME` format).
    - Specify it either in UNC (`LOCUSER=REMUSER@HOST`) or as the dedicated `LOCUSER` argument to `sshfs-win svc`, but not both.
    - `DOMAIN\USERNAME` is normalized internally, including when specified in UNC form.
    - `LOCUSER` must be non-empty.
    - `LOCUSER` must not include `@`, `/`, `!`, or `=`.
    - `LOCUSER` must not include whitespace.
    - If `+` is used as domain separator, both sides must be non-empty (`DOMAIN+USERNAME`).
    - `+` domain separator is accepted at most once.
    - When `LOCUSER` is specified, SSHFS-Win must be able to resolve the invoking account to verify the match.
    - If omitted, SSHFS-Win uses the invoking local account for local UID/GID mapping.
    - Mount startup fails if that invoking account cannot be resolved to local UID/GID.
    - If specified, it must resolve to the invoking local account (otherwise mount startup fails).
    - Please note that this functionality is rarely necessary with latest versions of WinFsp.

## SSH config and private key notes

SSHFS-Win supports practical SSH config usage, but there are important limitations:

- Keep SSH configuration in the OpenSSH client config (for example `%USERPROFILE%\.ssh\config`).
- For UNC mappings from Explorer / `net use`, SSHFS options can be set in `%USERPROFILE%\.ssh\sshfs_config`.
  - Format is SSH-style blocks with `Host` and `Option`.
  - Matching supports `Host *` and wildcard host patterns.
  - `Option` values are passed as SSHFS `-o...` options.
  - Precedence is: built-in defaults < `sshfs_config` < explicit command-line `SSHFS_OPTIONS`.
- Example:
  ```
  Host aaa
    Option follow_symlinks
    Option reconnect,ServerAliveInterval=30

  Host *
    Option cache=yes
  ```
- SSHFS-Win no longer hard-codes `IdentityFile`, `StrictHostKeyChecking`, or `UserKnownHostsFile`; OpenSSH config and explicit SSHFS options take precedence.
- Use an absolute Windows path in `IdentityFile` (for example `C:/Users/<user>/.ssh/id_ed25519`).
- If you use host aliases in `ssh_config`, still specify `REMUSER` and `!PORT` in UNC paths.
- `IdentityFile` is an `ssh_config` directive, not an SSHFS `-o` mount option.
- If key parsing fails unexpectedly, ensure the private key file uses LF line endings.
- Prefer comment-only lines in `ssh_config`; avoid trailing inline comments on option lines.

These recommendations avoid common private-key authentication failures when mapping drives from Explorer.

## Multi-user systems

SSHFS-Win mount points are provided through system services, so treat shared Windows hosts carefully.

- Use `LOCUSER` where appropriate to make the intended local user explicit.
- If `LOCUSER` is omitted, `sshfs-win svc` maps ownership to the invoking local account when possible.
- Default mounts apply `-o umask=077` (owner-only permissions); override with explicit SSHFS options only if you intentionally need broader access.
- Do not share mapped drives between Windows accounts unless you explicitly want shared access.
- Use separate credentials per Windows user account.

## Large directory performance tuning

If directory listing is slow on paths with many entries, increase asynchronous `READDIR` concurrency with:

```console
sshfs.exe ... -o readdir_max=256
```

`readdir_max` accepts values from `2` to `1024` (default: `128`).

You can also raise the initial in-flight `READDIR` requests:

```console
sshfs.exe ... -o readdir_start=8 -o readdir_max=256
```

`readdir_start` accepts values from `2` to `readdir_max` (default: `2`).

If doubling growth is too aggressive for your server/network, switch to linear growth:

```console
sshfs.exe ... -o readdir_start=8 -o readdir_max=256 -o readdir_ramp=linear
```

`readdir_ramp` accepts `doubling` (default), `linear`, or `fixed` (keeps in-flight requests at `readdir_start`).
Other values are rejected with an invalid-option error.

When using `linear`, you can tune the increment per response:

```console
sshfs.exe ... -o readdir_ramp=linear -o readdir_ramp_step=4 -o readdir_max=256
```

`readdir_ramp_step` accepts values from `1` to `readdir_max` (default: `1`).

## Troubleshooting System error 67

If Windows reports `System error 67` / `The network name cannot be found`:

- Confirm the WinFsp Launcher service is running.
- In an elevated prompt, run:

```console
sc query WinFsp.Launcher
sc start WinFsp.Launcher
```

When using a remote path, verify the UNC form exactly:

```console
\\sshfs\REMUSER@HOST\PATH
\\sshfs.r\REMUSER@HOST\PATH
```

If `\\sshfs\REMUSER@HOST` works but adding `\PATH` fails, test the same path from `sftp` first to confirm the remote path exists and is accessible for that user.

For non-default SSH ports, include `!PORT` in UNC paths:

```console
\\sshfs\REMUSER@HOST!PORT
\\sshfs.r\REMUSER@HOST!PORT\PATH
```

For key-based mounts (`\\sshfs` / `\\sshfs.r` / `\\sshfs.k` / `\\sshfs.kr`), verify key permissions and test plain `ssh` to the same host from the same Windows account.

Some Windows environments fail to browse `\\sshfs\...` directly without an explicit mapped drive. If UNC access is unreliable, map first:

```console
net use X: \\sshfs\REMUSER@HOST
```

If entering `\\sshfs\...` in Explorer's address bar fails, use **Map network drive** or `net use` instead.

For FreeBSD targets, verify that the SSH server has the `sftp` subsystem enabled and reachable for the same user account (`sftp user@host`). If plain `ssh` works but SFTP fails, SSHFS-Win mounts will also fail.

If mappings with `\\sshfs.r\...` / `\\sshfs.kr\...` / `\\sshfs.pr\...` behave oddly in Explorer, delete and recreate the mapping with `net use` and a clean UNC string (no extra trailing separators). Also verify both WinFsp and SSHFS-Win are current.

Windows path semantics may block access to names ending with `.` or space. For such entries, rename them on the remote side (or access them from a POSIX client) before using them from Explorer.

## GUI front ends

There are currently 4 GUI front ends for SSHFS-Win: [SiriKali](https://mhogomchungu.github.io/sirikali/), [SSHFS-Win-Manager](https://github.com/evsar3/sshfs-win-manager), [NEO SSH-Win Manager](https://github.com/gregorkrebs/neosshwinmanager) and [sshfs-win-tray](https://github.com/huangzhenming/sshfs-win-tray).

### SiriKali

[SiriKali](https://mhogomchungu.github.io/sirikali/) is a GUI front end for SSHFS-Win (and other file systems). Instructions on setting up SiriKali for SSHFS-Win can be found at this [link](https://github.com/mhogomchungu/sirikali/wiki/Frequently-Asked-Questions#90-how-do-i-add-options-to-connect-to-an-ssh-server). Please report problems with SiriKali in its [issues](https://github.com/mhogomchungu/sirikali/issues) page.

SiriKali supports:

- Password authentication.
- Public key authentication.
- Key Agents and KeePass 2.

### SSHFS-Win-Manager

[SSHFS-Win-Manager](https://github.com/evsar3/sshfs-win-manager) is a new GUI front end specifically for SSHFS-Win with a user-friendly and intuitive interface. SSHFS-Win-Manager integrates well with Windows and can be closed to the system tray. Please report problems with SSHFS-Win-Manager in its [issues](https://github.com/evsar3/sshfs-win-manager/issues) page.

SSHFS-Win-Manager supports:

- Password authentication.
- Public key authentication.

### NEO SSH-Win Manager

[NEO SSH-Win Manager](https://github.com/gregorkrebs/neosshwinmanager) is a modern GUI front end for SSHFS-Win, built with Python and PyQt6. It mounts remote SSH filesystems as Windows drive letters with one click, integrates with the Windows system tray, offers multi-user accounts with encrypted credential storage, per-user language, a live remote system info panel and a built-in SSH terminal. Please report problems with NEO SSH-Win Manager in its [issues](https://github.com/gregorkrebs/neosshwinmanager/issues) page.

NEO SSH-Win Manager supports:

- Password authentication.
- Public key authentication.
- SSH certificate authentication.

### sshfs-win-tray

[sshfs-win-tray](https://github.com/huangzhenming/sshfs-win-tray) is a small GUI and tray front end for SSHFS-Win, written in Rust. It is a single portable ~600 KB exe with no installer and no runtime dependencies. It keeps a list of connections, mounts them as drive letters via `sshfs-win.exe svc`, and can connect at startup and reconnect automatically; the tray icon shows the connection status. Please report problems with sshfs-win-tray in its [issues](https://github.com/huangzhenming/sshfs-win-tray/issues) page.

sshfs-win-tray supports:

- Password authentication (saved passwords are encrypted with Windows DPAPI).
- Public key authentication.

## Using Jump Hosts

sshfs-win itself does not currently support ssh tunneling, but something similar can be achieved using the built-in openSSH of windows.

- use openSSH to create a local port forward through the jump host to the target
  ```
  ssh -L <origin port of jump connection>:<target of tunnel>:<port of target to target> <adress of tunnel jump host>
  ```
  All standard settings of the ssh config may be used in this step.

  Reference example ssh config:
  ```
  create the file C:\Users\<UserName>\.ssh\config and/or add the following lines:

  Host <jump host alias>
    Hostname <adress of jump host>
    User <user name at jump host>
    IdentityFile <path to private key for login to the jump host, may have a pass phrase>
    IdentitesOnly yes
  ```
- connect to the target server using the following
  ```
  \\sshfs\REMUSER@localhost!<origin port of jump connection>
  ```
  or similar.


## Advanced Usage

It is possible to use the `sshfs-win.exe` and `sshfs.exe` programs directly for advanced usage scenarios. Both programs can be found in the `bin` subdirectory of the `SSHFS-Win` installation (usually `\Program Files\SSHFS-Win\bin`).

The `sshfs-win.exe` program is useful to launch `sshfs.exe` from a `cmd.exe` prompt (`sshfs-win cmd`) or to launch `sshfs.exe` under the control of the [WinFsp Launcher](https://github.com/billziss-gh/winfsp/wiki/WinFsp-Service-Architecture) (`sshfs-win svc`). The `sshfs-win.exe` program **SHOULD NOT** be used from Cygwin. The `sshfs-win.exe` program has the following usage:

```
usage: sshfs-win cmd SSHFS_COMMAND_LINE
    SSHFS_COMMAND_LINE  command line to pass to sshfs

usage: sshfs-win svc PREFIX X: [LOCUSER] [SSHFS_OPTIONS]
    PREFIX              Windows UNC prefix (note single backslash)
                        \sshfs[.SUFFIX]\[LOCUSER=]REMUSER@HOST[!PORT][\PATH]
                        sshfs: remote user home dir
                        sshfs.r: remote root dir
                        sshfs.p: remote user home dir with password dialog
                        sshfs.pr: remote root dir with password dialog
                        sshfs.k: remote user home dir with key authentication
                        sshfs.kr: remote root dir with key authentication
    LOCUSER             local user (DOMAIN+USERNAME)
    REMUSER             remote user
    HOST                remote host
    PORT                remote port
    PATH                remote path (relative to remote home or root)
    X:                  mount drive
    SSHFS_OPTIONS       additional options to pass to SSHFS
```

The `sshfs.exe` program can be used with an existing Cygwin installation, but it requires prior installation of FUSE for Cygwin on that Cygwin installation. FUSE for Cygwin is included with WinFsp and can be installed on a Cygwin installation by executing the command:

```
$ sh "$(cat /proc/registry32/HKEY_LOCAL_MACHINE/SOFTWARE/WinFsp/InstallDir | tr -d '\0')"/opt/cygfuse/install.sh
FUSE for Cygwin installed.
```

## Passing options to sshfs for mapped network drives

When using mapped network drives created in Windows Explorer or using "net use", you can't directly pass options to sshfs. You can, however, pass them via a registry patch. When you then map a network drive or use "net use", the options are automatically passed in the background. Registry patches for common issues below are provided and serve as an example.

## Preventing timeouts

A connection will timeout after some minutes when nothing is transferred. To prevent this, pass e.g. "-o ServerAliveInterval=30" as SSHFS_OPTIONS. A keep-alive request is sent every 30 seconds.

Map network drive or "net use": Use the provided "ServerAliveInterval.reg" registry patch.

## Reconnect after sleep/standby

On some Windows versions, a mapped drive may remain visible after resume while the SSH transport is stale.

- Use `-o reconnect` for command-line mounts.
- Enable keep-alive (`ServerAliveInterval.reg`) for mapped drives.
- If a drive does not recover automatically after resume, remap it:

```console
net use X: /delete
net use X: \\sshfs\REMUSER@HOST
```

## Setting looser permissions for new files and directories

On a shared file server, the default permissions for new files created may be too strict and prevent others from reading and writing them. To set looser permissions, pass e.g. "-o create_file_umask=0117,create_dir_umask=0007" as SSHFS_OPTIONS. This will allow owner/group read and write permissions on new files and owner/group read, write and execute permissions on new directories.

Map network drive or "net use": Use the provided "GroupReadWrite.reg" registry patch.

## Project Organization

This is a simple project:

- `sshfs` is a submodule pointing to a fork of SSHFS where SSHFS-Win-specific changes are maintained.
- `sshfs-win.c` is a simple wrapper around the sshfs program that is used to implement the "Map Network Drive" functionality.
- `sshfs-win.wxs` is a the Wix file that describes the SSHFS-Win installer.
- `Makefile` drives the overall process of building SSHFS-Win and packaging it into an MSI.

## License

SSHFS-Win uses the same license as SSHFS, which is GPLv2+. It interfaces with WinFsp which is GPLv3 with a FLOSS exception.

It also packages the following components:

- Cygwin: LGPLv3
- GLib2: LGPLv2
- SSH: "all components are under a BSD licence, or a licence more free than that"
