# Contributing

Thank you for wanting to help. Ideas, presets, bug reports, and word of how it runs on a Mac or on Linux are as welcome as code.

## Before you start

- **A small fix** can go straight to a pull request.
- **Anything bigger**, such as a new setting, a change to the sound or a new module, starts as an
  [issue](https://github.com/LeeAllenAF/symbiant-vcv/issues/new/choose), so that we agree on it before you build it.

How to build and test is in [DEVELOPING.md](DEVELOPING.md).

## Rules that always hold

- **Saved patches keep working.** Never change a slug, the order of the knobs and sockets, or the range of a knob. Add at the end, and let
  anything new start as "it was before".
- **The sound stays as it is**, unless the pull request is about changing it and says so.
- **`process()` never allocates, locks, or touches a file or the network.**
- **The plugin never goes online**, and keeps to itself: no telemetry, and nothing read or written outside Rack's own storage. EL13,
  which is not in the published plugin yet, answers programs on the same computer and nothing else, and never connects to anything
  itself: [docs/el13.md](docs/el13.md#safety).
- **No new dependencies and no finished binaries** in the repository without agreeing on them first.

## A pull request

- One change, with a title that says what it does.
- It builds, and the tests pass. Builds of a pull request from outside start once the maintainer has read it.
- Say how you checked it, on which system, and what you could not try.
- Changes to `.github/`, `scripts/` or the `Makefile` are read with extra care, as they run on other people's computers. Keep them apart
  from other changes, and say why they are needed.
- If an AI wrote much of it, say so. You are still the author: read it all, try it, and be ready to explain it.

## Licence

The code is under the [AGPL-3.0](LICENSE). By contributing, you agree that your contribution is under it too, and that it is yours to
give. The Symbiant name and logo are not under that licence.

Everyone here follows the [Code of Conduct](CODE_OF_CONDUCT.md). Report a security problem privately, as [SECURITY.md](SECURITY.md)
says.
