# Contributing

Thank you for your interest. This is a small personal learning project, and ideas, bug reports and pull requests are welcome.

## Before you start

- Look through the existing [issues](../../issues) first.
- For a big change, open an issue to talk about it before you write code.
- Please read the [Code of Conduct](CODE_OF_CONDUCT.md).

## Do not add

- Audio files (recitations, lectures, azan). They belong to their owners.
- Wi-Fi names or passwords, or any other secret.

## How to contribute

1. Fork the repository and create a branch with a clear name, such as `fix/prayer-screen-highlight` or `feature/night-sleep`.
2. Make your change. Keep it small and focused.
3. Compile it in Arduino IDE with the settings in the [README](README.md). If you have the board, test it on the device.
4. Run the host tests:

   ```bash
   g++ -std=c++17 -I firmware/QuranPlayer tests/test_parsers.cpp -o test_parsers
   ./test_parsers
   ```

5. Add a line to [CHANGELOG.md](CHANGELOG.md) under "Unreleased".
6. Open a pull request and fill in the template.

## Commit messages

Write a short summary in the present tense, for example `Fix highlight on the prayer screen`. Add detail in the body if needed.

## Code style

- Follow the style of the surrounding code: 4 spaces, no tabs, clear names.
- Keep helper code that does not need the Arduino libraries in its own header, such as `azan_parse.h`, so it can be tested on a computer.
- Add a test in `tests/` when you change a parser.
