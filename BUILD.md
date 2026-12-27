# Building SSHFS-Win

## Development (pixi)

For Linux-based development, this repository includes a [pixi](https://pixi.sh) workspace.

```console
pixi run mingw-check
pixi run build
```

`mingw-check` verifies that the MinGW cross toolchain is installed in pixi, and `build` creates `./.build/pixi/sshfs-win`.

To run an installer build preflight (tool availability check):

```console
pixi run installer-preflight
```

To build the MSI installer from this repository:

```console
pixi run installer
```

> [!IMPORTANT]
> On Linux, this repository's current installer flow cannot produce the MSI.
> The MSI build requires a Windows Cygwin environment plus WiX (`candle`, `heat`, `light`), and the WinFsp Cygwin FUSE layer.

## Building with Cygwin

In order to build SSHFS-Win you will need Cygwin and the following Cygwin packages:

- gcc-core
- git
- libglib2.0-devel
- make
- meson

You will also need:

- FUSE for Cygwin. It is included with WinFsp and can be installed on a Cygwin installation by executing the command:

    ```
    $ sh "$(cat /proc/registry32/HKEY_LOCAL_MACHINE/SOFTWARE/WinFsp/InstallDir | tr -d '\0')"/opt/cygfuse/install.sh
    FUSE for Cygwin installed.
    ```
- [Wix toolset](http://wixtoolset.org). This is a native Windows package that is used to build the SSHFS-Win MSI installer.
- Windows OpenSSH Preview client (`winget install Microsoft.OpenSSH.Preview`) on target systems at runtime.

To build:

- Open a Cygwin prompt.
- Change directory to the sshfs-win repository.
- Issue `make`.
- The `make` flow initializes the `sshfs` submodule automatically.
- The `sshfs` submodule commit is expected to already contain SSHFS-Win-specific fixes from the fork workflow.

If you are using the helper script in this repository:

```console
./tools/build-installer.sh --check
./tools/build-installer.sh
```

`--check` validates required commands before starting the full build.

## Building and publishing with GitHub Actions

This repository includes a workflow that builds MSI on `windows-latest` and publishes it to GitHub Releases.

- Workflow file: `.github/workflows/release-msi.yml`
- Trigger for release publishing: push a tag named `v*` (example: `v2026.1.0`)
- Trigger for manual test build: `workflow_dispatch`

Release flow:

1. Checkout repository (with `sshfs` submodule)
2. Install Cygwin + required build packages
3. Install WinFsp and WiX Toolset
4. Install Cygwin FUSE from WinFsp
5. Run `tools/build-installer.sh`
6. Upload MSI as workflow artifact
7. If the run is for a `v*` tag, create/update GitHub Release and upload MSI asset

To publish a release:

```console
git tag vYYYY.M.P
git push origin vYYYY.M.P
```
