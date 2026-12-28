# SyncMP 1.4.5

**Por [Tokyotears6642](https://github.com/Tokyotears6642)** · GTA San Andreas + SA-MP

**Código disponible para uso no comercial** · [Licencia y distribución](#licencia-y-distribución)

[English](README.en.md) · [Contribuir y compilar](CONTRIBUTING.md) · [Descargas](https://github.com/Tokyotears6642/SyncMP/releases) · [Discord: novedades](https://discord.gg/UA5NXUMsGR)

SyncMP es un complemento ASI para gestionar modelos personalizados por personaje en SA-MP, organizar paquetes locales y disponer de herramientas de animación y ajustes de interfaz. Permite ver skins, vehículos, armas y accesorios personalizados sin sustituir los archivos originales del juego.

## Instalación

1. Usá GTA San Andreas 1.0 US de 32 bits, un cargador ASI compatible y SA-MP. Las versiones de cliente reconocidas son 0.3.DL-1, 0.3.7-R1, 0.3.7-R3-1 y 0.3.7-R5-1.
2. Con el juego cerrado, descargá [SyncMP.asi](https://github.com/Tokyotears6642/SyncMP/releases/latest/download/SyncMP.asi) y [SHA256SUMS.txt](https://github.com/Tokyotears6642/SyncMP/releases/latest/download/SHA256SUMS.txt). Podés comprobar el hash en PowerShell con `Get-FileHash .\SyncMP.asi -Algorithm SHA256` y compararlo con el de la publicación.
3. Copiá SyncMP.asi junto a gta_sa.exe. Desactivá CodsMP y CodsMP_Autos si los tenés instalados para evitar conflictos.
4. Entrá a un servidor y pulsá **F9** o escribí **/syncmp**. SyncMP crea su configuración y carpetas la primera vez que reconoce SA-MP.

Para actualizar, cerrá el juego y sustituí únicamente el ASI. Conservá SyncMP.ini y la carpeta SyncMP para mantener tus ajustes y biblioteca. Si querés desinstalarlo, quitá SyncMP.asi con el juego cerrado.

## Biblioteca de modelos

Creá pares DFF y TXD con el mismo nombre base. Los nombres de personaje y la dirección del servidor de este ejemplo son ilustrativos. Las rutas parten de la carpeta del juego.

```text
SyncMP/
  Characters/
    Alex_Example/
      Skins/
        default.dff
        default.txd
        46.dff
        46.txd
        formal.dff
        formal.txd
      Vehicles/
        sultan.dff
        sultan.txd
      Weapons/
        deagle.dff
        deagle.txd
      Accessories/
        watch.dff
        watch.txd
        watch.ini
  Global/Vehicles/infernus.dff
  Global/Vehicles/infernus.txd
  Plates/DEMO-123_sultan.dff
  Plates/DEMO-123_sultan.txd
  Servers/localhost_7777/Characters/Alex_Example/Skins/46.dff
  Servers/localhost_7777/Characters/Alex_Example/Skins/46.txd
  Covers/
  Exports/
  Inbox/
  Packs/
```

- La selección de skin usa el ID actual (por ejemplo, `46`) y recurre a `default` si falta el par. Un alias como `formal` se elige con `/syncoutfit formal`.
- Para la misma clave de un recurso, la prioridad es Servers, Characters, Players, Packs y carpetas heredadas. Global actúa como respaldo. Las búsquedas ignoran mayúsculas y equiparan espacios y guiones bajos.
- Los vehículos pueden seleccionarse por el conductor y modelo interno o mediante matrícula. Con la coincidencia por matrícula activada, la matrícula específica prevalece sobre el conductor. Con Persistencia activada, cada cliente recuerda al último conductor visto mientras el vehículo esté cargado. También se admite un TXD solo para sustituir texturas homónimas.
- Las armas admiten nombres internos o IDs (por ejemplo, `deagle` o `24`).
- Los accesorios admiten hasta 16 objetos simultáneos por personaje. En el menú podés ajustar hueso HAnim, posición, rotación y escala. Los ajustes locales se guardan en Settings/Accessories.
- La biblioteca reindexa los archivos cada 4 segundos de forma predeterminada. Usá `/rld` para una recarga manual. El presupuesto de caché y la caducidad se configuran desde el menú.

Los reemplazos son visuales. Cada PC necesita sus propios archivos y reglas para mostrar los mismos aspectos. Las elecciones manuales de outfit afectan a tu pantalla. Los vehículos conservan la física, colisiones e ID del juego; para las partes móviles, daños y tuning se necesitan modelos con jerarquías y materiales compatibles.

El visor permite inspeccionar el modelo, rotarlo, acercarlo con la rueda y comparar entradas. Es compatible con texturas TXD DXT1, DXT3 y DXT5.

### Una patrulla por matrícula con Mod Loader

Dejá tu `copcarla` habitual en Mod Loader. Para cambiar la patrulla de Los Santos (596) con matrícula `LSPD-123`, colocá el reemplazo en estos dos archivos y usá `/rld` tras modificar la biblioteca.

```text
SyncMP/
  Plates/
    LSPD-123_copcarla.dff
    LSPD-123_copcarla.txd
```

Activá `Vehicles=1` y `MatchPlate=1` en `[SyncMP]`. La selección usa el modelo y la matrícula que envía SA-MP. Un texto 3D por sí solo no aporta esa matrícula. Las demás patentes siguen las reglas del conductor y de Global. Si no hay coincidencia, GTA dibuja la patrulla de Mod Loader. Si ya tenés la carrocería correcta y solo cambia la gráfica, podés usar únicamente el TXD para reemplazar texturas del mismo nombre.

La 1.4.3 reconoce las mallas `body` y `buda` que cuelgan directamente de `chassis_dummy`. Los reemplazos completos de autos usan la preparación de materiales de GTA y ajustan los reflejos según la iluminación del lugar. Si la rueda coincide con la que ya tiene el auto, conserva su escala. F9 respeta los colores de las calcomanías y muestra una pintura neutra para los cuatro canales variables. Para comparar en partida, mantené los mismos colores, clima, hora y ajustes gráficos. Si todavía ves el auto base, revisá el estado de carga en `SyncMP/SyncMP.log`.

### Si un auto se ve mal

Con el juego cerrado, reemplazá `SyncMP.asi` y volvé a abrir GTA. El comando `/rld` recarga la biblioteca. Para actualizar el complemento hace falta reiniciar el juego. Abrí **F9**, girá el auto y revisá la cabina y las cuatro ruedas. El visor dibuja los vidrios por separado y sube el límite del visor a 600.000 triángulos. En partida, SyncMP usa las medidas de cada eje de `data/vehicles.ide` para corregir la escala de las ruedas en autos compatibles. GTA sigue controlando el tuning, los asientos y las animaciones del personaje.

Si seguís viendo la cabina vacía o un aviso como `0x6E7`, desactivá ese reemplazo en F9 y compará el mismo auto. Probalo de fábrica y con la misma pieza de tuning. Al reportarlo, indicá el modelo base, la pieza, la versión de SA-MP y en qué combinación falla. El interior tiene que estar modelado en el DFF. El peso del archivo por sí solo no alcanza para saberlo.

## Paquetes locales

Podés armar un paquete completo desde el juego, sin instalar Python. Cada paquete corresponde a un personaje. Si solo querés compartir un auto, alcanza con marcarlo en **Autos**.

1. Abrí **F9 → Paquetes → Crear paquete** y elegí un personaje de tu biblioteca.
2. Seleccioná individualmente las skins, vehículos, armas y accesorios que querés incluir.
3. Completá nombre, autor y versión. Opcionalmente, elegí una portada JPG o PNG de hasta **2 MiB**, guardada en `SyncMP\Covers`.
4. Revisá el tamaño y pulsá **Exportar .syncpack**. Con **Abrir Exports** encontrás el archivo en `SyncMP\Exports`. Compartí solo ese archivo con tu amigo. Si el nombre ya existe, se guarda otra copia numerada.

![Creación de un paquete de vehículo en F9](docs/crear-paquete.png)

**Para recibirlo**, copiá el `.syncpack` a `SyncMP\Inbox`, escribí `/rld` y abrí **F9 → Paquetes → Instalar paquetes**. Elegí **Instalar** junto al archivo y confirmá si confiás en su origen. Revisá el nick antes de reemplazar un paquete. Si ya tenías archivos del mismo modelo en **Characters** o **Servers**, esos archivos siguen teniendo prioridad.

El exportador nativo crea un ZIP sin compresión (método Store). Los límites son **80 MiB por archivo .syncpack**, **64 MiB de contenido total** y **32 MiB por recurso**. Para instalar paquetes grandes, el destinatario necesita **SyncMP 1.4.0 o posterior**. SyncMP no envía los paquetes a otros jugadores.

También podés crear, verificar o administrar paquetes con la CLI de Python 3.11. Desde la raíz del repositorio:

```powershell
$R = "C:\Games\GTA San Andreas\SyncMP"
py -3.11 service/syncmp.py --root $R pack-skin "modelo.dff" "textura.txd" "Alex.syncpack" --nick Alex_Example --name Skin --author Example --version 1.0
py -3.11 service/syncmp.py --root $R inspect "Alex.syncpack"
py -3.11 service/syncmp.py --root $R install "Alex.syncpack" --consent
py -3.11 service/syncmp.py --root $R list
```

Ajustá las rutas y los nombres a tus archivos. Para actualizar un paquete, usá `install` con `--consent --update`. Para retirarlo, usá `remove Alex_Example`. Los paquetes con un origen externo heredado permanecen inactivos y protegidos contra sustituciones; retiralos explícitamente si querés reemplazarlos por paquetes locales.

## Animaciones

Abrí **F9 → Animaciones** o escribí `/animsync`. Buscá por nombre, biblioteca o ID. Usá la estrella para guardar un gesto en **Favoritas**. Arrastrá el maniquí para girarlo, pausá la vista o mové la barra de tiempo. Marcá **Repetir** para reproducir el gesto en bucle. **Probar en mi personaje** cierra el menú e intenta aplicarlo a tu personaje. Cancelá con Espacio.

![Catálogo de animaciones y visor de poses en F9](docs/animaciones.png)

| Origen | Qué podés hacer |
| --- | --- |
| SA-MP, IDs 1–1812 | Identificar las 1.812 entradas. Hay 611 gestos habilitados a pie por defecto. Los objetos, las tareas de vehículos y otros estados reservados siguen identificados. |
| 19 acciones especiales | Consultar su nombre y código. Doce tienen equivalente visual, como bailar, fumar o hablar por teléfono. La copia conserva el estado de juego y no transfiere objetos, esposas ni efectos. |
| Adultos, IDs locales 2001–2040 | Las 40 animaciones adicionales de `BLOWJOBZ` y `SNM` dependen de las bibliotecas instaladas en tu GTA. Carecen de ID nativo de SA-MP. |
| Cinemáticas, IDs locales 3001–3974 | Consultar las 974 entradas. En la instalación probada, el visor reproduce 548 clips humanos. Las tareas de cinemática se mantienen fuera del personaje. |

La vista previa lee los archivos de tu GTA y usa un maniquí 3D de proporciones genéricas. También pudimos previsualizar 1.715 animaciones nativas y las 40 adicionales. Hay entradas que solo mueven la cara, las manos u objetos. En partida se utilizan los reemplazos de Mod Loader que conservan la biblioteca y el nombre. Los archivos de otra PC no se transfieren.

| Comando | Función |
| --- | --- |
| `/animsync` | Abrir el catálogo de animaciones. |
| `/playanim ID` | Reproducir un gesto por ID del catálogo. Probá `/playanim 945` para saludar. |
| `/copyanim` | Copiar el gesto compatible más cercano en un radio de 15 m. |
| `/copyanim ID` | Copiar la animación del jugador indicado, a una distancia de hasta 15 m y estando a pie. |
| `/animinfo [ID]` | Ver la animación del jugador indicado o del más cercano. Usá tu propio ID para consultar la tuya. |
| `/lastanim` | Volver a reproducir la última animación copiada. |

**Probalo con un amigo.** Si su ID es 24 y está saludando, escribí `/animinfo 24`, luego `/copyanim 24`. Tu amigo puede dejar de saludar. Pulsá Espacio para cancelar y usá `/lastanim` para repetir el gesto.

**Cuando hay mucha gente.** Con un ID, SyncMP consulta solo a ese jugador. Sin ID, omite a quienes están quietos o haciendo algo que no se puede copiar. `/animinfo` sin ID sigue mostrando al jugador visible más cercano.

**Si falla la copia.** Usá `/animinfo 24` para consultar al jugador 24. Si SA-MP informa reposo o falta el ID, el cliente también revisa los gestos visibles. El chat distingue entre personaje sin cargar, otro interior, distancia, biblioteca ausente y animación incompatible. En `/copyanim` poné el ID del jugador. En `/playanim` poné el número del catálogo.

**Preferencias locales.** Las estrellas se guardan en `SyncMP/Settings/AnimationFavorites.txt`. En el archivo opcional `SyncMP/Settings/Animations.txt` escribí una regla por línea. Usá `-945` para desactivar el saludo o `+926` para habilitar el gesto de esconderse. Recargá con `/rld`. Los grupos opcionales son 383–384, 606–608, 841–842, 851–852 y 925–931. Se siguen respetando las restricciones del servidor.

**Servidores con el módulo Pawn.** El servidor aplica la copia para que la vean los jugadores cercanos, incluso sin el ASI. Podés cancelarla con Espacio (sprint a pie) o `/stopanim`. Consultá la [guía para administradores](server/README.md) para activar este modo.

**Otros servidores.** SyncMP reconoce una selección de gestos de rol. El ASI reproduce la animación localmente y respeta el comando `/stopanim` del servidor. La visibilidad para terceros depende del servidor y de la sincronización del cliente. Usalo donde esté permitido. La copia excluye estados como caídas, muerte y conducción.

## Datos locales

El registro del chat en `logs` está activo por defecto. Para desactivarlo, en la sección `[ChatLogging]` de `SyncMP.ini` poné `Enabled=false`. Evitá subir registros sin revisar a un informe de errores. El complemento no incluye un servicio externo de intercambio de modelos.

Una vez por sesión de juego, después de conectar a un servidor, SyncMP consulta anónimamente la última versión pública mediante GitHub REST: `GET /repos/Tokyotears6642/SyncMP/releases/latest`. Solo consulta metadatos de la publicación; no sube archivos ni instala actualizaciones automáticamente. Sin conexión muestra un mensaje neutral. Para desactivar la consulta, poné `CheckUpdates=0` en la sección `[SyncMP]` de `SyncMP.ini`. Las novedades también se publican en [Discord](https://discord.gg/UA5NXUMsGR).

La distribución omite imágenes y recursos del juego. Para usar un fondo propio en el visor, guardá `SyncMP/Settings/castillo.bgr` en formato BGR de 24 bits, 612 × 432, sin cabecera, con las filas de arriba hacia abajo.

## Comandos del cliente

| Comando | Función |
| --- | --- |
| F9 / `/syncmp` | Abrir o cerrar el menú. |
| `/syncoutfit formal`, `/syncoutfit auto` | Seleccionar un outfit o volver a la skin automática. |
| `/syncskin [nick o ID]` | Consultar la skin de un personaje en alcance. |
| `/syncmodel Alex_Example formal`, `/syncmodel Alex_Example off` | Aplicar o retirar una apariencia local. |
| `/model nombre`, `/model off` | Seleccionar un modelo propio o volver al automático. |
| `/fmodel jugador modelo`, `/fmodel jugador off` | Seleccionar o restaurar un modelo local para otro jugador. |
| `/pedmodels`, `/cmodels`, `/carpreview sultan` | Abrir el visor de personajes, biblioteca o vehículos. |
| `/rld`, `/reloadmodels`, `/syncreload` | Recargar configuración y catálogo. |
| `/syncoff`, `/syncdebug` | Alternar sustituciones y mostrar diagnóstico. |
| `/skinid jugador`, `/modelinfo ID` | Consultar datos de skins y modelos. |
| `/optim 0-3`, `/cachereloading` | Ajustar descarga de modelos o vigilancia de cambios. |
| `/phoneanim on`, `/phoneanim off` | Activar o quitar la animación visual de teléfono en vehículos. |
| `/debuglog`, `/fastquit`, `/sq` | Alternar registro detallado, salida rápida o cierre normal. |

Si el chat o un diálogo están abiertos, cerralos antes de usar F9. El menú permite modificar la configuración y guardarla. Algunas funciones dependen de la versión del cliente. Los comandos registrados por otros complementos pueden conservar su comportamiento propio.

## Ajustes, privacidad y diagnóstico

- F7 y F8 quedan a cargo de SA-MP incluso con el menú abierto. Usá F8 para las capturas nativas. SyncMP ignora la sección antigua [BetterScreenshots]. F10 oculta temporalmente elementos de interfaz. El límite inicial es 60 FPS.
- Editá `SyncMP.ini` con el juego cerrado o usá **Configuración → Guardar configuración**. `SafeMode=1` suspende reemplazos y vista previa. `LegacyFolder=0` evita que SyncMP lea la carpeta custom_models.
- Si el menú no funciona, revisá `SyncMP-inicio.log` junto a gta_sa.exe y `SyncMP/SyncMP.log`. Buscá Runtime activo, Interfaz lista y OK /syncmp.
- Usá recursos de confianza y respetá las reglas del servidor.

## Licencia y distribución

Podés usar, modificar y compartir el código propio de SyncMP y sus compilaciones, incluido `SyncMP.asi`, con fines no comerciales según la [PolyForm Noncommercial License 1.0.0](LICENSE). Para vender SyncMP o una versión modificada, incluirlo en un modpack de pago o explotarlo como parte de un servicio comercial, necesitás una autorización aparte de los titulares de los derechos.

Si compartís una copia, entregá también la [licencia](LICENSE) o su [enlace oficial](https://polyformproject.org/licenses/noncommercial/1.0.0) y el aviso de autoría de [NOTICE](NOTICE). Conservá los [avisos de terceros](vendor/NOTICES.txt) que correspondan a los componentes que distribuís.

Las dependencias conservan sus propias licencias. La licencia de SyncMP tampoco otorga derechos sobre GTA, SA-MP ni los modelos y texturas que alguien incluya en un `.syncpack`.

## Desarrollo

Las [instrucciones de compilación y contribución](CONTRIBUTING.md) explican cómo construir el ASI x86 y ejecutar las pruebas locales. Los avisos de las dependencias incluidas están en [vendor/NOTICES.txt](vendor/NOTICES.txt).
