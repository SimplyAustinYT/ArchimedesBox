# Code signing policy

The downloads aren't code-signed yet. This policy describes how signing will
work once a code signing certificate is in place.

## What is signed

Only the Windows **stable releases** of Archimedes' Box (the GitHub "latest"
release, such as `v0.2.0-alpha.1`) will be signed. Inside
`ArchimedesBox-windows-x64.zip`, the files built from this repository are
to be signed: `ArchimedesBox.exe` and the expansion-card (podule) DLLs.

They are built from the source code in this repository by the `Build`
workflow on GitHub Actions (`.github/workflows/build.yml`), never on
anyone's own computer. Each signing request is approved by hand before it is
signed.

Not signed:

- **Nightly builds** (the `nightly` pre-release), which are made every night
  from `main` for testing.
- **Other projects' libraries** that come with the program (SDL, wxWidgets,
  librashader, the MinGW runtime and others, listed in `licenses/`). They are
  shipped as their projects publish them.

## Team roles

| Role | Who |
| --- | --- |
| Authors (trusted committers) | Austin ([SimplyAustinYT](https://github.com/SimplyAustinYT)) |
| Reviewers (review changes from anyone else) | Austin ([SimplyAustinYT](https://github.com/SimplyAustinYT)) |
| Approvers (approve each signing request) | Austin ([SimplyAustinYT](https://github.com/SimplyAustinYT)) |

Everyone in these roles uses multi-factor authentication on GitHub and on
the signing service. Changes from anyone else come in as pull requests and are reviewed
before they are merged.

## Privacy

Archimedes' Box collects nothing about you: no accounts, analytics, tracking
or install number. It goes online only for game database updates and a check
for a newer build (both can be switched off), and to share a game report or
controller layout when you choose to, showing you exactly what is sent first.
The details are in the [privacy notes](docs/PRIVACY.md).

This program will not transfer any information to other networked systems
unless specifically requested by the user or the person installing or
operating it, as described in the privacy notes.

## Installing and removing

There's no installer and nothing is changed outside the program's own
folder: unzip it to use it, and delete the folder to remove it completely.
