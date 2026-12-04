# AudioFlow

Proyecto de código abierto para reproducir el audio del sistema en varias salidas de Windows con una configuración sencilla. La experiencia se inspira en Core Audio y Multi-Output Device de macOS. VB-Audio Matrix servirá como referencia funcional y de rendimiento.

El proyecto está en etapa inicial. La hipótesis es que se pueden combinar salidas con poca latencia añadida, preservar la calidad de la señal y mantenerlas sincronizadas con ajustes automáticos. Estas metas se validarán con mediciones en hardware real.

## Primer MVP

El primer entregable será una consola para Windows con dos salidas cableadas:

- [ ] Enumerar los dispositivos de salida de audio de Windows.
- [ ] Capturar el audio del sistema mediante WASAPI Loopback en modo compartido.
- [ ] Reproducir la captura en una segunda salida cableada.
- [ ] Medir latencia y desfase entre dispositivos, registrando deriva y cortes.
- [ ] Implementar una primera corrección automática de la deriva de reloj y comparar las mediciones con la línea base.

## Stack acordado

El motor usará **C++20 y WASAPI**. La aplicación de escritorio usará **C#, WinUI 3 y XAML**, con Fluent Design como base visual. La integración inicial prevista es una DLL nativa con una API C que la interfaz llamará mediante P/Invoke. El motor se compilará con CMake y MSVC, con el Windows SDK. WinUI 3 se compilará con MSBuild.

La interfaz gráfica, ASIO y el controlador virtual corresponden a etapas posteriores. La biblioteca de remuestreo y la licencia siguen pendientes de elección.

- [Decisiones técnicas](DECISIONS.md)
- [Estructura del proyecto](docs/reference/PROJECT_LAYOUT.md)
- [Guía de trabajo](docs/for_codex-GPTWork.md)
