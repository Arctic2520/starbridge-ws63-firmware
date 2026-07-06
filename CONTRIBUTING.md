# Contributing

## Development Workflow

1. Create a branch from `main`.
2. Keep UART and SLE packet formats backward compatible.
3. Keep master and remote command structures synchronized.
4. Preserve source-file copyright and license headers.
5. Verify start, stop, acknowledgement and status-report flows on hardware.
6. Update documentation when protocol fields or GPIO assignments change.
7. Submit a pull request with a concise description of the change.

## Commit Style

Recommended commit prefixes:

- `feat:` new capability
- `fix:` behavior correction
- `docs:` documentation
- `refactor:` internal structure
- `build:` build configuration

## Coding Notes

- C code uses four-space indentation.
- UART messages contain one JSON object followed by a newline.
- SLE frames use explicit-width integer types.
- Shared command structures must remain identical on both devices.
- Hardware output must return to a safe state during initialization and sequence stop.

