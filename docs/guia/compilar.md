[← README](../../README.es.md) | [Ajustes](ajustes.md) | [Rendimiento](rendimiento.md) | [Problemas](problemas.md) | [Cómo funciona](como-funciona.md) | **Compilar**

# Compilar

Necesitas Visual Studio 2022 con C++, CMake 3.25 o más nuevo, y Git. Los dos repositorios van uno junto al otro:

```
alguna-carpeta\
  optiscaler\
  mgpu-xefg\
```

**1. Este repositorio**, con los submódulos que necesita. No uses `--recursive`: baja otros que no hacen falta, y algunos tienen rutas demasiado largas para Windows.

```
git clone https://github.com/Alan-Horta/mGPU-Optiscaler-Plugin mgpu-xefg
cd mgpu-xefg
git submodule update --init
git -C terceros/dlssg-to-xefg submodule update --init
cd ..
```

**2. OptiScaler**, en el commit para el que se hicieron los parches:

```
git clone https://github.com/optiscaler/OptiScaler optiscaler
cd optiscaler
git checkout 17fca3b9746a606f75f21b4c421c22468a50cd01
git submodule update --init --recursive
git am ../mgpu-xefg/parches/optiscaler/*.patch
```

`git am` necesita una consola que entienda el `*`, como Git Bash. Después abre `OptiScaler.sln` y compila Release x64.

**3. El plugin**, desde la carpeta `mgpu-xefg`:

```
cmake -S src -B src/build -A x64
cmake --build src/build --config Release --target plugin
```

`mgpu-xefg.dll` queda en `src/build/Release`.

El código está separado en `domain`, `application`, `ports`, `adapters` y `plugin`. Un generador nuevo cumple una sola interfaz y no toca la copia entre tarjetas ni el ritmo. Más en [docs/arquitectura.md](../arquitectura.md).
