[← README](../../README.md) | [Settings](settings.md) | [Performance](performance.md) | [Troubleshooting](troubleshooting.md) | [How it works](how-it-works.md) | **Building**

# Building

You need Visual Studio 2022 with C++, CMake 3.25 or newer, and Git. Keep both repositories side by side:

```
some-folder\
  optiscaler\
  mgpu-xefg\
```

**1. This repository**, with the submodules it needs. Don't use `--recursive`: it brings in others that aren't needed, and some of their paths are too long for Windows.

```
git clone https://github.com/Alan-Horta/mGPU-Optiscaler-Plugin mgpu-xefg
cd mgpu-xefg
git submodule update --init
git -C terceros/dlssg-to-xefg submodule update --init
cd ..
```

**2. OptiScaler**, at the commit the patches were made for:

```
git clone https://github.com/optiscaler/OptiScaler optiscaler
cd optiscaler
git checkout 17fca3b9746a606f75f21b4c421c22468a50cd01
git submodule update --init --recursive
git am ../mgpu-xefg/parches/optiscaler/*.patch
```

`git am` needs a shell that expands `*`, such as Git Bash. Then open `OptiScaler.sln` and build Release x64.

**3. The plugin**, from the `mgpu-xefg` folder:

```
cmake -S src -B src/build -A x64
cmake --build src/build --config Release --target plugin
```

`mgpu-xefg.dll` ends up in `src/build/Release`.

The code is split into `domain`, `application`, `ports`, `adapters` and `plugin`. A new generator implements one interface and doesn't touch the copy between cards or the pacing. See [docs/arquitectura.md](../arquitectura.md) (Spanish).
