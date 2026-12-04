# Layout del proyecto AudioFlow

Este documento describe la estructura prevista para el prototipo y cómo evolucionará cuando se incorporen la interfaz y las demás capacidades.

## Primer prototipo

```text
pedraza-multi-core-audio/
├── engine/
│   ├── main.cpp                  # Consola del prototipo
│   └── wasapi/                   # Detección, captura y reproducción
├── docs/
│   └── reference/
│       └── PROJECT_LAYOUT.md
├── CMakeLists.txt
├── DECISIONS.md
└── README.md
```

La consola en C++20 capturará el audio de una salida mediante WASAPI Loopback y lo reproducirá en una segunda salida cableada. Servirá para medir el desfase inicial, la deriva y los cortes.

## Layout objetivo

```text
pedraza-multi-core-audio/
├── engine/
│   ├── include/                  # API C pública para P/Invoke
│   ├── core/
│   ├── wasapi/
│   ├── asio/
│   ├── routing/
│   ├── synchronization/
│   ├── buffering/
│   └── dsp/
├── tools/
│   └── audioflow-cli/            # Consola que reutiliza el motor
├── desktop/
│   └── AudioFlow.Desktop.csproj  # C#, WinUI 3 y XAML
├── drivers/
│   └── virtual_audio/            # C++, WDK y WaveRT
├── tests/
├── benchmarks/
├── docs/
│   └── reference/
│       └── PROJECT_LAYOUT.md
├── .github/
│   └── workflows/
├── CMakeLists.txt                # Motor y herramientas nativas
├── DECISIONS.md
├── ROADMAP.md
├── CONTRIBUTING.md
├── LICENSE
└── README.md
```

Cuando la consola y la interfaz compartan el motor, la consola pasará a `tools/audioflow-cli/` y el contrato público de la DLL vivirá en `engine/include/`. CMake compilará el motor y las herramientas nativas. MSBuild compilará el proyecto WinUI 3 desde su propio `.csproj`.

Las carpetas se crearán conforme tengan contenido. `shared/` se reconsiderará si aparece una necesidad concreta. `LICENSE` se añadirá al elegir la licencia. El stack y el estado de sus decisiones se registran en [DECISIONS.md](../../DECISIONS.md).
