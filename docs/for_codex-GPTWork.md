# Guía de trabajo para AudioFlow

## Antes de proponer cambios

1. Lee el [README](../README.md) para conocer el objetivo, el estado y el alcance del MVP.
2. Lee las [decisiones técnicas](../DECISIONS.md) para distinguir lo acordado de las propuestas y decisiones pendientes.
3. Consulta el [layout del proyecto](reference/PROJECT_LAYOUT.md) para ubicar los cambios y respetar la estructura prevista.

Cuando exista `docs/reference/ARCHITECTURE.md`, úsalo como fuente de verdad para la arquitectura. Si una propuesta difiere de una decisión vigente, preséntala explícitamente a Misael antes de implementarla.

## Revisión y permisos

- La revisión del repositorio es de solo lectura por defecto. Antes de editarlo, debe existir una solicitud o aprobación explícita de Misael para el cambio correspondiente.
- Para cambios de código, indica qué archivos se tocarán, qué comportamiento se espera y cómo se verificará. Misael debe revisar y aprobar el cambio antes de implementarlo.
- Una solicitud explícita de actualizar documentación autoriza la edición documental descrita. Conserva las reglas de revisión para cualquier cambio de código.
- Respeta el layout y el alcance aprobado. Consulta a Misael antes de introducir cambios de arquitectura.
- La documentación debe distinguir el estado actual, las decisiones acordadas, las propuestas y los resultados medidos. Marca una función como completada cuando se haya implementado y verificado.
