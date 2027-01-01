# Contributing to Pontella

Thanks for helping. You can write in English or Spanish.

## Reporting a problem

Open an [issue](https://github.com/paell0/pontella/issues/new/choose) and fill in the form. For anything that affects security, follow the [security policy](SECURITY.md) instead.

## Proposing a change

For a fix or a translation, go straight to a pull request. For a new feature or a change to the protocol, open an issue first, so nobody works on something that won't fit.

1. Create a branch from `main`: `feature/…`, `fix/…` or `docs/…`.
2. Make the change. [Building Pontella](docs/building.md) explains how to compile it and where everything is.
3. Run the tests: `app/tests/run_all.sh <build folder>/tests`. GitHub runs them too on every pull request. Add one for what you fix or add.
4. If people will notice the change, add a line under *Unreleased* in the [changelog](CHANGELOG.md).
5. Open the pull request and say which systems you tried it on, and which you couldn't.

Some tests take over the screens, the clipboard or the camera. They never run by default; read [their notes](docs/building.md#tests) before turning them on, and use a virtual machine.

## Style

- Code, comments, commit messages and interface source strings are in English.
- Follow what is around: short code, and comments only for what the code can't say.
- Some names stay in Spanish on purpose: protocol keys and values, saved files, installed programs and their arguments, shared memory, D-Bus and PipeWire names. Computers already running Pontella depend on them, so don't rename them.
- After changing any text in the interface, update the [translations](docs/building.md#translations).
- A change that older versions can't understand must raise `Link::Version` and be described in the [protocol](docs/protocol.md).
- The camera and the microphone only turn on while something uses them. Changes must keep it that way.

## Contributor agreement

Before submitting work, read the [Pontella CLA v1.0](CLA.md). You keep your
copyright and grant paell0 permission to license your work commercially,
including in closed-source editions, without royalties. The public code
continues under GPL-3.0-or-later. Report third-party sources and licenses.
Only sign if you have the right to grant these permissions.

Every contributor except paell0 must sign in a separate public comment on
the PR. Open the **Contributor agreement** run summary for the exact text
and paste it as your entire comment. Sign again after the head commit
changes. Each author signs for their own work. If GitHub cannot identify
your commit, link it to your account or contact the maintainer. Never post
your personal contact information. No signature is needed to report bugs.

## License

By contributing, you agree that your work is distributed under the project's [license](LICENSE), `GPL-3.0-or-later`. Only send code you have the right to share.
