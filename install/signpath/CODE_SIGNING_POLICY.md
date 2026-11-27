# Code signing policy

Free code signing provided by [SignPath.io](https://about.signpath.io), certificate by [SignPath Foundation](https://signpath.org)

*(Draft for the separate installer repository "Driver-1-pro-installer". Not active: SignPath Foundation has not accepted
the project yet. Until then every Driver 1 Pro download is unsigned.)*

## What is signed

Only **`Driver 1 Pro Setup.exe`**, built by GitHub Actions (`.github/workflows/build-installer.yml`) from the source in
this repository: the Inno Setup script `Driver1ProSetup.iss` and its pinned build inputs. This repository is licensed
under the GNU GPL v3 and contains no other component.

Not signed, and not part of this repository:
- the Driver 1 Pro launcher and source package the setup downloads at install time from
  [github.com/Metalproz/Driver-1-pro](https://github.com/Metalproz/Driver-1-pro) (pinned by SHA-256). That project
  includes the psxrecomp framework, which is licensed under the PolyForm Noncommercial License 1.0.0 (not an OSI
  licence);
- the tools that setup downloads from their official sites (Python from python.org, Python packages from pypi.org,
  Driver Recompiled from its GitHub releases, the cmake-clang build tools from their GitHub releases), each pinned by
  SHA-256;
- anything built on the player's PC (the game is built from the player's own disc and is never distributed).

## Team roles

| Role | Members |
|---|---|
| Committers and reviewers | [Metalproz](https://github.com/Metalproz) |
| Approvers (approve each signing request) | [Metalproz](https://github.com/Metalproz) |

Changes by anyone outside the committers are reviewed by a reviewer before they are merged. Every release is built from a
tagged commit by CI and each signing request is approved by hand in SignPath.

## Security

Multi-factor authentication is required for every team member, both for GitHub (source repository) and for SignPath.

## Privacy policy

This program will not transfer any information to other networked systems unless specifically requested by the user or
the person installing or operating it.

During setup (and when the player presses *Install required tools* in the launcher) it downloads the Driver 1 Pro files
and the tools listed above from GitHub, python.org and pypi.org. These are plain file downloads; no personal data, usage
data or disc data is sent. The game itself works offline.

## Uninstall

Setup registers a normal Windows uninstaller (Settings > Apps > Driver 1 Pro). It removes the install folder after
offering to copy the player's memory cards to *Documents\Driver 1 Pro saves*.
