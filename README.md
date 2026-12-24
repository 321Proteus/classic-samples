# classic-samples

Windows binaries compiled by MSVC, with their symbols, for testing
[Classic](https://github.com/321Proteus/classic). GitHub Actions builds them; there is
no analysis here.

- `traps`: small cases that are easy to get wrong, from [src/traps.cpp](src/traps.cpp)
- `plugin`: a VST3 plugin made with [JUCE](https://github.com/juce-framework/JUCE)

Each comes as `.dll`, `.pdb` and `.map`, in two builds: a normal release (`msvc-x64`)
and one with link-time optimization (`msvc-x64-ltcg`).

## Get the binaries

*Actions > Build samples > Run workflow*. When it is done, open the run and download the
zip files under *Artifacts*.

With the GitHub CLI:

```sh
gh workflow run build.yml
gh run watch
gh run download --dir out
```

## Build locally

```sh
cmake -S . -B build
cmake --build build --config Release --target traps Plugin_VST3
```

JUCE is downloaded during the build and has
[its own license](https://github.com/juce-framework/JUCE/blob/master/LICENSE.md).
