# Shared Raz Burg AudioCrafts code

Code used by more than one plugin in this repo (Lumen, Chroma, Prism).

## Update notice (`UpdateChecker`, `UpdateBanner`)

When the editor opens, a background thread reads
`https://audiocrafts.razburg.com/versions.json` once per host session and compares
`products.<slug>.latest` with the running version. If it is newer, a small pill shows
"<Name> <version> is available" with a Download button (opens `download_url` in the
browser) and a × that hides it until the next release (remembered in
`~/Library/Application Support/Raz Burg AudioCrafts/Updates.settings`, or
`%APPDATA%\Raz Burg AudioCrafts\Updates.settings`). Offline or any error: nothing shows.
The audio thread is never involved.

Add to a plugin:

```cmake
target_sources(MyPlugin PRIVATE ../shared/rba/UpdateChecker.cpp ../shared/rba/UpdateBanner.cpp)
target_include_directories(MyPlugin PRIVATE ../shared)
```

```cpp
#include <rba/UpdateBanner.h>
rba::UpdateBanner update { "Prism", "prism", JucePlugin_VersionString, { /* colours */ } };
addChildComponent (update);
update.onVisibilityChanged = [this] { resized(); };
// in resized(): update.setBounds (area.withSizeKeepingCentre (update.getIdealWidth(), 24));
```

Releasing: bump `products.<slug>.latest` in the site's `versions.json` when the new
installers are live, otherwise users are sent to a page that still has the old build.

## Saved sessions stay compatible (`StateIO.h`)

Rule: a session saved with any older version must open exactly the same in every newer
version, for every plugin. Processors save and load through `rba::state::save/load`:

```cpp
void getStateInformation (juce::MemoryBlock& d) override { rba::state::save (apvts, stateVersion, d); }
void setStateInformation (const void* data, int size) override
{ rba::state::load (apvts, data, size, stateVersion, stateMigrations()); }
```

- Parameter IDs are permanent. Never rename, reuse or change the meaning/range of one in place.
- When a release must change a parameter (ID, range, meaning) or retire one: bump
  `stateVersion` in PluginProcessor.h and add a step to `stateMigrations()`, e.g.
  `{ 2, [] (juce::ValueTree& s) { using namespace rba::state;
         setParam (s, "newAmount", juce::jlimit (0.0f, 100.0f, getParam (s, "oldAmount", 30.0f) * 1.3f + 10.0f));
         removeParam (s, "oldAmount"); } }`
  Steps see the old state with all its old params (values in real units), before anything is dropped.
- Params missing from an old state get their defaults; unknown params are ignored.
- Every release adds a golden state: build with `-D<PLUGIN>_STATE_TEST=ON`, run
  `<Plugin>StateTest write test/state-fixtures/<plugin>-<version>.xml`, commit it. If a
  migration changes values, add `<plugin>-<version>.expect.xml` (`<EXPECT><PARAM id=".." value=".."/></EXPECT>`)
  with the translated values. `<Plugin>StateTest` must pass before a release (CI runs it).

## Activation (`Activation`, `ActivationPanel`)

Free activation through the user's audiocrafts.razburg.com account (no licence keys,
no iLok). Max 2 computers per user per plugin. Flow: the plugin opens
`/account/#activate=<slug>&m=<machine hash>&n=<computer name>&r=<nonce>`, the user
approves it while signed in, the plugin polls `activation_poll` for a token, then asks
`https://audiocrafts.razburg.com/api/licence` (site repo `functions/api/licence.js`) for a
**signed licence** and stores both (encrypted, machine-bound) under
`Raz Burg AudioCrafts/<Plugin>/activation.bin`. Only a licence that verifies against the
Ed25519 public key in `Licence.cpp`, names this product and this computer, and has not
expired counts (free plugins: 60 days offline, renewed weekly; Pro: 30 days, renewed daily).
Records from before signed licences (Lumen, Chroma, Prism) still work until
`RBA_LEGACY_ACTIVATION_UNTIL` and are swapped for a licence on the first online check. Until activated,
`grant()` differs from `grantFor (thisMachine())` and the processor drops the effect out
briefly every 40 s. The database side lives in the site repo, `supabase/schema.sql`.

Add to a plugin:

```cmake
target_sources(MyPlugin PRIVATE ../shared/rba/Activation.cpp ../shared/rba/ActivationPanel.cpp
                                ../shared/rba/Licence.cpp ../shared/rba/Guard.cpp)
target_compile_definitions(MyPlugin PUBLIC RBA_PRODUCT_SLUG=\"prism\")   # also add the product
# row on the site with needs_activation = true
```

```cpp
juce::SharedResourcePointer<rba::Activation> licence;            // in the processor
rba::ActivationBadge badge { *p.licence, style };                // header badge, onClick opens:
std::make_unique<rba::ActivationPanel> (*p.licence, style);      // full-window overlay
```

## Protection (`Licence`, `Guard`, `Hardening.cmake`)

- `Licence.h/.cpp`: Ed25519 verification (Monocypher 4.0.2 + SHA-512, no JUCE). The private
  key exists only as the Cloudflare Pages secret `LICENCE_SIGNING_KEY` (backup: Raz's
  `~/Documents/Claude/apple-signing`). Never commit it. To rotate, add the new public key to
  `maskedKeys` in a release, then switch the secret.
- `Guard.h/.cpp`: independent tamper checks (Activation says licensed without a valid licence;
  gaps enabled but never inserted; macOS release bundle not signed by team 35DNCUKC24).
  When tampering is seen, after 12 minutes of audio the plugin develops short dropouts and
  a slow level drift. It acts only on evidence a registered user cannot produce. Every
  processor calls, at the end of `processBlock`:
  ```cpp
  guard->noteBlock (numSamples, getSampleRate(), unlicensed, /* gaps enabled */ true);
  guard->process (buffer, guardVoice);
  ```
- `Hardening.cmake`: `rba_harden(Target)`. **Website builds must use `-DRBA_RELEASE_BUILD=ON`**
  (signature self-check + stripped symbols), and only on bundles that are then signed.
  Pro Partner Pack release builds also need `-DPRO_PACK_EVALUATION=ON`, otherwise the pack
  runs unlicensed without any limit.
- Test: `cmake -S test/licence -B build-licence && cmake --build build-licence && build-licence/LicenceTest` (CI runs it).

## Host gain-reduction meter (`GainReductionMeter.h`)

Every dynamics plugin (compressor, limiter, clipper) drives the DAW's own GR meter, e.g. the
gain-reduction bar in the Pro Tools mixer. It is a non-automatable parameter in JUCE's
`compressorLimiterGainReductionMeter` category, kept out of the APVTS so saved sessions and
automation are untouched.

```cpp
rba::GainReductionMeter* grMeter = nullptr;                       // processor member
addParameter (grMeter = new rba::GainReductionMeter());           // constructor, after the APVTS
grMeter->setGainReductionDb (maxGrOfThisBlockDb);                  // end of processBlock
```

Anything that loops over `getParameters()` (undo history, Reset) must skip it with
`rba::isMeterParameter (*p)`; code that only handles `RangedAudioParameter` skips it already.
