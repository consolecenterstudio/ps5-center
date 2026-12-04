# Security policy

PS5 Center runs on your consoles with access to your games, players, disks and parental settings, and it serves a web UI on your local network. We take reports seriously.

## Supported versions

Only the latest release receives fixes. The app updates itself from **Settings › Updates**.

| Version | Supported |
|---|---|
| 1.0.x | ✅ |
| older | ❌ — please update first |

## Reporting a vulnerability

**Please do not open a public issue.**

- Use this repository’s **Security › Report a vulnerability** feature.

Include the version, what an attacker can do, and the steps to reproduce. We will credit you in the release notes unless you prefer otherwise.

## In scope

- The engine's web server and API (port 52372): authentication, pairing code, token handling, path traversal.
- Anything that could install, move, delete or overwrite games or data on a console without the user's confirmation.
- Parental controls: any way to change a rule or get around a limit without the parent code.
- Invitations to play: any way to join without being accepted, or to learn another person's address.
- The update mechanism (manifest, file verification, rollback).

## Out of scope

- Ways to run homebrew on a PS5 in the first place, and the security of the console's firmware.
- Third-party tools we credit or detect (Orbit, BlackBox, payload loaders…) — please report those upstream; tell us too if it affects us.

## Design notes

- The web UI is meant for your **local network only**. Do not expose port 52372 to the internet.
- A device must be paired with a 6-digit code shown on the TV before it can use the API.
- Invitations never show anyone's address; each guest must be accepted.
