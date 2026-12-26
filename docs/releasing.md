# Making a release

1. Set the number in `VERSION`, and the same number in `ui/package.json`.
2. Run the script for your system. Installers end up in `dist`.

| System | Command | Makes |
| --- | --- | --- |
| macOS | `packaging/macos.sh` | a `.pkg` for Apple Silicon and Intel |
| Windows | `packaging\windows.ps1`, needs [Inno Setup 6](https://jrsoftware.org/isinfo.php) | a setup `.exe` |
| Linux | `packaging/linux.sh` | a `.tar.gz` with an install script |

Pushing a tag such as `v2.0.0` makes all three on GitHub, unsigned, as downloads on the
workflow run.

## Signing

Unsigned builds work, but systems warn about them, and macOS blocks them until the user
allows each one in System Settings. To sell or share the synth, sign it.

**macOS** needs an Apple Developer membership ($99 a year). Create a *Developer ID
Application* and a *Developer ID Installer* certificate, store a login for notarising, and
then run the script with their names:

```sh
xcrun notarytool store-credentials gesture-synth   # asks for your Apple ID, once

APP_IDENTITY="Developer ID Application: Your Name (TEAMID)" \
INSTALLER_IDENTITY="Developer ID Installer: Your Name (TEAMID)" \
NOTARY_PROFILE=gesture-synth \
packaging/macos.sh
```

**Windows** needs a code signing certificate or an Azure Trusted Signing account. Sign the
finished setup file with `signtool`.

## Before the first public release

- **Get the right JUCE licence.** The synth is built on JUCE, which is free under the AGPL
  or under JUCE's own licence. A closed-source product needs the latter. When this was
  written its Starter tier was free while your yearly revenue is under $20,000, and Indie
  was $40 a month or $800 once. Read the
  [current terms](https://juce.com/get-juce/) first.
- **Settle the identity** at the top of `CMakeLists.txt`: the maker's name, the bundle id
  and the two four-letter codes. DAWs save these in projects, so they can never change
  after a release.
- **Include `THIRD-PARTY.md`** with anything you hand out. The scripts already do.
- **Listen, and try it in real DAWs.** [pluginval](https://github.com/Tracktion/pluginval)
  and [clap-validator](https://github.com/free-audio/clap-validator) catch crashes and
  broken state, not bad sound.
