# Decisión técnica: stack de AudioFlow

**Estado:** Acordada. **Fecha:** 4 de diciembre de 2026.

| Componente | Tecnología y responsabilidad |
| --- | --- |
| Motor de audio | C++20 y WASAPI para detectar dispositivos, capturar el audio del sistema, reproducirlo y gestionar los búferes. |
| Interfaz | C#, WinUI 3 y XAML. Fluent Design para seleccionar salidas, ajustar volumen y consultar el estado. |
| Integración | DLL nativa con API C y P/Invoke. La interfaz envía comandos y consulta el estado. El motor procesa el audio. |
| Compilación | Visual Studio, MSVC y Windows SDK. CMake para el motor y MSBuild para WinUI 3. |

C++ permite seguir los ejemplos nativos de WASAPI. WinUI 3 aporta controles de escritorio y una apariencia coherente con Windows.

El primer entregable previsto es una consola en C++ que capture audio mediante WASAPI Loopback en modo compartido y lo reproduzca en una segunda salida cableada. Se medirán el desfase inicial, la deriva y los cortes antes de integrar la interfaz.

ASIO y el controlador virtual quedan para una etapa posterior. Si hace falta exponer una salida virtual en Windows, se evaluará C++ con el WDK. El rendimiento queda por validar en hardware real.

## Stack previsto para el proyecto completo

| Componente | Tecnología | Estado |
| --- | --- | --- |
| Motor de audio | C++20 | Acordado. |
| APIs de audio | WASAPI y ASIO | WASAPI para el prototipo. ASIO para una etapa posterior. |
| Controlador virtual | C++ con WDK y WaveRT | Propuesto para una etapa posterior. |
| Interfaz gráfica | C# con WinUI 3 y XAML | Acordado. |
| Comunicación interna | Named Pipes y memoria compartida | Propuesta si el motor y la interfaz pasan a procesos separados. El diseño inicial contempla una DLL con API C y P/Invoke. |
| Procesamiento DSP | C++ y SIMD | DSP en C++. SIMD sujeto a mediciones. |
| Remuestreo | SpeexDSP o libsoxr | Selección pendiente. |
| Configuración | JSON | Propuesto. |
| Compilación | CMake y MSBuild | CMake para el motor y MSBuild para WinUI 3. |
| Pruebas y benchmarks | GoogleTest y Python | Propuestos. Python se usaría para pruebas, análisis y benchmarks fuera del motor. |
| CI/CD | GitHub Actions | Propuesto. |
| Licencia | Apache 2.0 o MIT | Selección pendiente. |
