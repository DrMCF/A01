# Starsky Octet 0.3.0 — Starsky metal interface

The A-01 Generator uses the YG-8 production brushed-metal faceplate texture,
black scalloped knob artwork with silver centres, Barlow Condensed Medium and
SemiBold fonts, cream buttons and green/gold indicators. Legends print directly
on the faceplate. The waveform and sequencer sit inside recessed dark strips.

The full instrument is visible in a scalable 1280 × 850 panel. Hide sequencer
compacts it to 1280 × 566 while retaining all synth controls. Playback continues,
and the view selection is recalled with the session. Drag the bottom
right corner to resize. Double-click a knob to reset it. Values appear as printed
labels below the knobs; sequencer values remain directly editable. The MIDI
hardware controls are grouped along the bottom.

The engine, presets, parameter IDs, processor logic and hardware link have not changed.
The product/display name is now Starsky Octet; OCTET prints on the faceplate.
Step fills use the shared drum sequencer green #91ad58 and yellow #d0ae55,
with the same 64% fill and 85% rim opacity as the drum pads.
The AU and VST3 identifiers are retained, for existing session compatibility.
This is a separate working copy of the supplied A01.zip; that archive is intact.

## Artwork

The KnobBody.png, MetalFace.png and KeyCaps.png assets and Barlow font files are
copied from the existing Starsky YG-8 0.6.2 project. StarskySurface.h is its shared
production drawing code. OFL-BarlowCondensed.txt contains the font licence.
No generated mock-up is used in place of the live controls.

## Build

Use CMake as described in README.md. A01_JUCE_DIR can point at an existing
JUCE 8.0.4 checkout. Set A01_BUILD_QA=ON to build A01HostTest on macOS.
UIQA=1 SNAP=/absolute/path/panel.png A01HostTest also verifies slider bindings,
resize bounds and patch preservation, then saves a capture of the actual editor.

With A01_BUILD_QA=ON, the A01_Delivery target builds the verifier and all
platform formats together. Use --parallel 2 to limit simultaneous link jobs.

## App icon

Octet-AppIcon.png is the final Octet rounded-square brushed-metal app icon,
generated using the existing YG-8 icon as its visual reference. CMake embeds
it in Mac bundles as a full-resolution ICNS, with Finder/Dock plist metadata.
