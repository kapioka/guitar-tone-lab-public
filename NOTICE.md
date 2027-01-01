# Third-party notices / 出典と変更点

Guitar Tone Lab is an unofficial modified version of **BYOD (Build Your Own Distortion)** by Chowdhury DSP and its contributors. The applicable BYOD copyright notices, AUTHORS, LICENSE and individual processor credits are retained. See https://github.com/Chowdhury-DSP/BYOD and UPSTREAM-README.md. This independent derivative uses GNU GPL version 3. No affiliation or endorsement is asserted.

Modifications, 2026-12-31 to 2027-01-01: independent product identity and data directory; Japanese UI and controls; graph connections and optional parallel dry/wet send/return; seven live scenes, key/MIDI mapping, preset organization, natural noise gate, analyzer, metronome, recording and take selection; monitoring protection, oversampling controls, fixes and tests. Original DSP and contributors' credits are retained; the full modified corresponding source is published with the binary.

- BYOD: pinned commit `1cf22b6ac802b9dc33cfc9f8dd6af5b3c3e40bc9`, GNU GPLv3; see LICENSE, AUTHORS, docs/Licensing.md and upstream-lock.json.
- JUCE and linked open-source dependencies: pinned in upstream-lock.json; their license texts and applicable notices are included under modules/. GPLv3 option selected for JUCE.
- GuitarML ToneLibrary: https://github.com/GuitarML/ToneLibrary ; pinned source `d32a73f59501713923a6e28cca3343db3470a9b8`, GPL-3.0. The official Proteus model packages supplied source JSON data; exact origin, names, hashes and filtering are documented in guitarml-bank-lock.json and the model archive. Original models remain unmodified. The bank includes LICENSE.txt and SOURCE.txt; no music recordings are bundled as training or test material. The additional models are non-official captures, not exact guarantees of the gear.
- Steinberg ASIO SDK: used under the available GPLv3 alternative; included common source/headers and license in third_party/asio-sdk/. Source: https://github.com/steinbergmedia/asiosdk
- Third-party library and module notices remain in their own directories; original BYOD assets and individual processor credits remain in the corresponding source. JUCE demonstration apps and unrelated sample media not required to build this release have been omitted.

The Windows distribution is a standalone app; it does not include a DAW VST3 binary or third-party VST3 plug-ins. External VST3 hosting is disabled for this release. No warranty is provided under GPLv3; back up important recordings and start with low audio output volume.

Source and binary are available at https://github.com/kapioka/guitar-tone-lab-public/releases/tag/v0.1.0.


Release build diagnostics: the private build-machine hostname is replaced with the generic label 'release' in modules/chowdsp_utils/cmake/AddDiagnosticInfo.cmake. No DSP or UI behavior is changed by this release sanitation.

