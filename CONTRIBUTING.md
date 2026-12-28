# Contribuir y compilar SyncMP 1.4.5

[English](CONTRIBUTING.en.md) · [Volver al README](README.md)

## Requisitos

- Windows con Visual Studio Build Tools y la carga de trabajo Desarrollo para el escritorio con C++, las herramientas MSVC x86/x64 y Windows SDK. El ASI se compila como DLL x86, aunque Windows sea de 64 bits.
- Git, para obtener las revisiones fijadas de plugin-sdk y SAMP-API.
- Python 3.11 para las pruebas locales y la herramienta de paquetes.

## Compilación

Desde PowerShell, cloná el repositorio y ejecutá los scripts desde su raíz:

```powershell
git clone https://github.com/Tokyotears6642/SyncMP.git
cd SyncMP
.\dependencias.cmd
.\build.cmd
```

`dependencias.cmd` prepara las dependencias en ref. `env.cmd` configura las herramientas de compilación de 32 bits. Usá una terminal normal o una terminal de desarrollo x86. La compilación utiliza C++ con el modo `/std:c++latest` de MSVC y el runtime estático `/MT`.

El resultado distribuible es `build/SyncMP.asi`. El archivo `build/headers.txt` permite comprobar la arquitectura y las dependencias del binario. Si necesitás recompilar desde cero, eliminá únicamente la carpeta generada build y volvé a ejecutar build.cmd. Para probar el ASI en el juego, copiá el nuevo binario junto al ejecutable de tu instalación de pruebas, con el juego cerrado.

La CLI de paquetes también se puede ejecutar directamente desde las fuentes:

```powershell
py -3.11 service/syncmp.py --help
```

Opcionalmente, `build_service.cmd` crea una distribución de la CLI con PyInstaller en `build/dist/SyncMP`.

## Pruebas

```powershell
.\tests\test_local.cmd
```

El script comprueba selección de la biblioteca por personaje y servidor, persistencia de vehículos, migración de configuración y paquetes locales. Requiere C++ x86 y Python 3.11. También podés ejecutar por separado las pruebas de paquetes C++ o las pruebas de la CLI:

```powershell
.\tests\test_packs.cmd
.\tests\test_updates.cmd
.\tests\test_input.cmd
.\tests\test_vehicle_draw.cmd
.\tests\test_showroom_vehicle.cmd
py -3.11 -m unittest discover -s service -p test_syncmp.py
```

### Pruebas de animaciones

La compilación usa la tabla de identificadores de `src/anim_catalog.inc` y funciona sin archivos del juego. Para auditarla, usá la carpeta de GTA SA y un archivo de 1.812 líneas con formato `ID BIBLIOTECA nombre`. Ejecutá `py -3.11 tools/animation_catalog.py "RUTA_GTA" "ids.txt" --check`. Subí solo los identificadores y metadatos. Conservá los archivos de animación y los modelos en tu PC.

Después de las pruebas locales, ejecutá `.\build\local-test\anim_preview_test.exe "RUTA_GTA"` con los archivos de animación originales y SA-MP. Revisá búsqueda, persistencia de favoritas, Espacio y `/stopanim`. Verificá la copia con dos clientes, IDs 0 y 1003, distancia de 15 m, alguien quieto en primer plano, una llamada y un ID de objeto. Mantené las reglas del cliente alineadas con las [pruebas del módulo Pawn](server/README.md).

La prueba de dibujo también ejecuta `vehicle_lighting.cpp`. Comprueba nombres de carrocería, ruedas compartidas, intensidad de reflejos y orden de llamadas simuladas a RenderWare. Probá un par DFF/TXD con Mod Loader y luego por matrícula con la misma cámara, pintura, hora y clima. Incluí dos autos del mismo modelo bajo distinta luz, otra matrícula y un reemplazo de solo TXD. Indicá qué complementos gráficos usaste.

Para cambios en autos, ejecutá las dos pruebas de vehículos. Cubren piezas de tuning nativas, cambios durante el dibujo, escala de ruedas, profundidad del vidrio, restauración del estado gráfico y un modelo sintético de 467.500 triángulos. En partida, compará el mismo auto con y sin reemplazo, antes y después del tuning y al volver a entrar en el área.

La prueba de entrada usa una ventana oculta. Comprueba que SA-MP recibe F7 y F8 una sola vez, incluso con el menú abierto, y que F9 y el registro de chat siguen funcionando.

Para cambios del exportador, comprobá la selección individual de recursos de un personaje, los metadatos, la portada opcional JPG/PNG de hasta 2 MiB y la exportación ZIP Store. Verificá los límites de 80 MiB de archivo, 64 MiB de contenido total y 32 MiB por recurso, y la instalación local mediante Inbox. Los paquetes grandes requieren receptores con SyncMP 1.4.0 o posterior. La [guía de uso](README.md#paquetes-locales) describe el intercambio manual.

`tests\test_updates.cmd` comprueba el manejo de los metadatos de versiones. Si cambiás este flujo, conservá la consulta anónima una vez por sesión tras conectar, el opt-out `CheckUpdates=0` bajo `[SyncMP]`, el mensaje neutral sin conexión y la ausencia de subidas e instalación automática.

Las pruebas locales usan recursos sintéticos. Para cambios que afecten renderización, animaciones, entradas o parches específicos del cliente, probá el ASI en GTA SA 1.0 US y la versión de SA-MP correspondiente. Indicá qué versiones probaste y qué comportamiento observaste.

## Organización del código

| Ruta | Contenido |
| --- | --- |
| src/main.cpp y src/client.cpp | Inicialización, comandos e integración con SA-MP. |
| src/actors.cpp y src/library.hpp | Sustitución y selección de recursos. |
| src/copyanim.cpp, src/copyanim.hpp y src/gesture_ids.inc | Selección de gestos, control de la copia y cancelación en el cliente. |
| src/menu.cpp | Interfaz y catálogo visual. |
| src/roleplay.cpp, src/gameplay.cpp y src/compat.cpp | Funciones de juego y compatibilidad. |
| src/packs.cpp y service/ | Lectura de paquetes, validación y CLI local. |
| config/SyncMP.ini | Configuración predeterminada. |
| tests/ | Pruebas reproducibles de la biblioteca y los paquetes. |
| server/ | Integración de animaciones en Pawn. |

## Enviar una contribución

Al enviar un aporte de código propio, aceptás distribuirlo bajo la [PolyForm Noncommercial License 1.0.0](LICENSE) de SyncMP. Si incluís código de terceros, identificá su origen y licencia y comprobá que tenés permiso para distribuirlo en el proyecto.

Si cambiás las animaciones, ejecutá también la [prueba de Pawn](server/README.md#prueba-automática). La tabla del cliente enumera nombres e índices de la [referencia de animaciones de open.mp](https://open.mp/docs/scripting/resources/animations). Usá los identificadores de SA-MP y comprobá su correspondencia con la biblioteca. Los datos de las animaciones siguen en el juego.

1. Abrí un issue o describí con claridad el comportamiento que querés cambiar.
2. Trabajá en una rama y limitá los cambios al tema de la contribución. Conservá los controles de versión del juego y el manejo de fallos.
3. Compilá el ASI x86 y ejecutá las pruebas relevantes. Actualizá la documentación en español e inglés si cambia el uso.
4. Abrí un pull request con los pasos para reproducir, las versiones de cliente comprobadas y los resultados de las pruebas.

Para reportar un error, indicá la versión de SyncMP, GTA SA y SA-MP, los comandos utilizados, los pasos para reproducir y los otros complementos instalados que puedan influir. Adjuntá fragmentos relevantes de los registros con datos personales y del servidor privados eliminados.

Usá recursos de prueba sintéticos o propios que tengas autorización para compartir. Excluí binarios del juego, archivos DFF/TXD privados, capturas con información privada, registros completos, configuraciones personales y credenciales. Conservá los avisos de terceros de [vendor/NOTICES.txt](vendor/NOTICES.txt).
