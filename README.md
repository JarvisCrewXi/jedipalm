# JediPalm

Guitar amp and effects plugins for Mac and Windows: **Monolith** (amp), **Lifeblood**, **Revenant**, **Spectre** and **Aftermath** (pedals and finishing), and the **Complete Chain**, which runs all five in one window and adds GUITAR, a MIDI guitar instrument.

JediPalm is free. There is no account, no activation code and no licence server: install it and play.

- **Download the apps and plugins:** https://jedipalm.com
- **Formats:** AU, VST3 and standalone on Mac (Apple silicon, macOS 12 or later); VST3 and standalone on Windows 10/11 x64.

## License

The source is here to read, and to build and change for your own use. It is **not** open source in the usual sense: you may not redistribute the software, the source, or its artwork, presets and amp models. See [LICENSE](LICENSE). Third-party parts keep their own licenses, listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Building it yourself

You need CMake 3.22 or later, a C++20 compiler (Xcode on Mac, Visual Studio 2022 on Windows) and the JUCE framework at the pinned revision. JUCE is not in this repository, and you need your own right to use it (see JUCE's `LICENSE.md`).

```sh
git clone https://github.com/juce-framework/JUCE.git third_party/JUCE
git -C third_party/JUCE checkout e18f7f506c0b96f2c738a0bcd7fe6467a5005ad8
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target CompleteChain_Standalone
ctest --test-dir build -j1
```

On Windows add `-A x64`. ASIO support in the Windows standalone apps is on by default and uses the ASIO headers that come with JUCE; build with `-DJEDIPALM_ENABLE_ASIO=OFF` to leave it out. See [docs/windows-audio.md](docs/windows-audio.md).

Pinned dependencies:

| Part | Revision |
|---|---|
| JUCE | `e18f7f506c0b96f2c738a0bcd7fe6467a5005ad8` |
| NeuralAmpModelerCore | `2563c0fd4cb1f9ce457d89a761738ea15097e1f3` |
| Eigen | `bc3b39870ecb690a623a3f49149a358b95c5781d` |

## Where things are

| Folder | What it is |
|---|---|
| `native/` | Monolith, and the code the plugins share |
| `native/lifeblood`, `revenant`, `spectre`, `aftermath` | The four pedal and rack plugins |
| `native/chain` | The Complete Chain |
| `native/guitar` | GUITAR, the MIDI guitar |
| `native/models` | Monolith's amp captures (NAM) |
| `scripts/` | Packaging, signing and artwork scripts |

ASIO is a registered trademark of Steinberg Media Technologies GmbH.
