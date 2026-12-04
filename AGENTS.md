# JediPalm native source (free edition)

This branch is the free edition: no licensing, no activation, no network calls. Do not add any of them back.

Preserve the full-width Complete Chain editor, the native aspect ratio per selected plugin, the physical tab controls, the shared preset libraries and the current JediPalm square app icon.

Keep every plugin's identity (bundle ID, plugin code, installer ID) as it is, so this edition installs over earlier versions and existing DAW sessions and presets still load.

Before packaging: commit the source, configure from that commit, build, run `ctest -j1`, and look at the Chain renders. The package scripts check the configured source commit, refuse a binary that still carries activation code, and include RELEASE.json.

The source is published under the JediPalm Free License (see LICENSE): free to use, read and build, not to redistribute.
