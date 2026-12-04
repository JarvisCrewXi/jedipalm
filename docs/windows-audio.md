# Windows standalone audio

From 3.7.0 a new Windows installation opens the interface's own ASIO® driver when one is installed and its interface answers, then Windows Audio (Low Latency Mode), then Windows Audio if opening the preferred mode fails. Generic and routing drivers (ASIO4ALL, FlexASIO, Realtek, Voicemeeter, ReaRoute and similar; `isGenericAsioDriver` in `native/ui/WindowsAudioStartup.h`) are never opened automatically; Audio Setup still lists them. Saved device settings and explicit caller preferences take precedence. macOS and DAW-hosted AU/VST3 audio selection are unchanged.

Select the actual interface for both input and output in Audio Setup (one ASIO driver serves both). Start with 48 kHz and 64 or 128 samples where available; raise the buffer for crackles. The audio driver determines supported buffer sizes: many ASIO drivers offer only the size set in their own control panel, which Audio Setup's Control Panel button opens (Apollo: UAD Console > Settings > Hardware > Buffer Size). Monolith Pitch OFF avoids pitch-processing latency; ASIO lowers only the driver's share of the round trip.

Apollo direct monitoring is separate from app processing: mute the guitar input in the UAD Console monitor mix, including any independent headphone cue carrying DI. Keep the monitor master on. The input must still reach the app. Closing other software-monitoring paths avoids a second processed signal.

## ASIO licence and notices

`JEDIPALM_ENABLE_ASIO` defaults ON and defines `JUCE_ASIO=1` in Windows builds only. The pinned JUCE includes the ASIO interface headers (`third_party/JUCE/modules/juce_audio_devices/native/asio`); its `LICENSE.txt` requires a Steinberg-signed agreement for a proprietary ASIO product. That agreement is in place: Steinberg ASIO SDK Licensing Agreement 2.0.5, CrewXi LLC d/b/a JediPalm, executed by Steinberg in October 2026. The ASIO SDK download (for its logo artwork) is kept outside every repository, in `~/.config/jedipalm/asio-sdk`.

Steinberg's usage guidelines, which are stricter than the agreement, and where we meet them:

- ASIO opens by default, so the ASIO compatible logo is in the About box: the Options menu's About item in each standalone, and the Complete Chain's wordmark (`native/ui/About.h`).
- The logo and attribution sit along the foot of Audio Setup, the window that enables and configures ASIO (`cmake/StandaloneChannels.cmake`).
- The Windows `INSTALL.txt` (`scripts/package_windows.ps1`) writes ASIO® at first mention and carries the attribution: "ASIO is a registered trademark of Steinberg Media Technologies GmbH."
- `THIRD_PARTY_NOTICES.md` records the agreement and the attribution.
- Website: the logo and attribution on every page that mentions or promotes ASIO (not only a footer or imprint), on the legal page, and ASIO® at first mention.
- Never put "ASIO" in a product or company name, and never alter the logo.

Validation: `monolith_standalone_check --startup-only` uses simulated device backends to check the ASIO preference (an interface driver over a generic one, an unplugged interface passed over, generic-only falling to Low Latency Mode), the Windows Audio fallbacks, and that a saved ASIO or Windows Audio choice wins. On Windows it also checks that a real `AudioDeviceManager` lists ASIO in an ASIO build. `chain_check` checks that the wordmark opens About and pictures About and the ASIO Audio Setup. None of this measures round-trip latency or validates a physical driver: verify on a real interface (Apollo) before publishing.
