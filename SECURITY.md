# Security Policy

Pontella handles your screen, keyboard, mouse, camera, microphone and files, so security reports come first.

## Reporting a vulnerability

**Please don't open a public issue.** Use GitHub's private form: [report a vulnerability](https://github.com/paell0/pontella/security/advisories/new). Only you and the maintainer can see it. English or Spanish, whichever you prefer.

It helps to include:

- the Pontella version and the system on each computer;
- what an attacker could do, and from where: the same network, a paired computer, another program on the machine;
- the steps to reproduce it, or a small proof of concept.

Pontella is maintained by one person in their spare time. There are no guaranteed response times and there is no bug bounty. Please allow time for a fix before publishing the details; you will be credited in the release notes if you want.

## Supported versions

Only the [latest release](https://github.com/paell0/pontella/releases/latest) gets security fixes.

## What counts

For example:

- connecting, or controlling anything, without being paired or accepted;
- reading or changing what two computers send each other;
- making the camera or the microphone turn on when nothing uses them, or without the window showing it;
- writing received files outside their folder;
- gaining permissions through the Windows service or the Linux helpers;
- getting Pontella to install an update that its maintainer has not signed.

A computer you have paired and accepted can see and control what the session shares: that is what Pontella is for. Getting past what its owner has turned off does count.

The design is described in the [protocol](docs/protocol.md).
