# VST3 SDK (vendored, git-ignored)

The VST3 SDK (Steinberg v3.8) is vendored for local builds but excluded from git (see .gitignore) to keep the repo small.

To enable VST3 audio hosting:

```sh
git clone https://github.com/steinbergmedia/vst3sdk.git /tmp/vst3sdk
cd /tmp/vst3sdk && git submodule update --init pluginterfaces base public.sdk cmake
cp -r base pluginterfaces public.sdk cmake third_party/vst3_sdk/
cmake -S . -B build -G Ninja -DEOP_ENABLE_VST3=ON
cmake --build build -j
```

Without the SDK the app still builds: plugin discovery, manifests, and the control panel work. VST3 audio processing needs `-DEOP_ENABLE_VST3=ON` and the SDK present at build time.
