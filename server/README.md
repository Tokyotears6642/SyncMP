# CopyAnim en el servidor

[English](README.en.md) · [Volver a SyncMP](../README.md)

El módulo para Pawn permite que un jugador copie un gesto cercano y que los demás lo vean aunque jueguen sin el ASI. El servidor usa las animaciones que trae GTA. No se distribuyen modelos ni archivos IFP.

## Integración

1. Usá un servidor SA-MP compatible con `GetPlayerAnimationIndex`, `GetAnimationName` e `IsPlayerStreamedIn`. El proyecto de referencia usa SA-MP 0.3.DL, Pawn.CMD y YSI con `y_hooks`. El servidor necesita el plugin Pawn.CMD cargado.
2. Copiá [copyanim.inc](copyanim.inc) junto al archivo principal de tu modo de juego. Si lo colocás en una subcarpeta, ajustá la ruta del include.
3. Antes de incluirlo, buscá comandos existentes con los nombres `copyanim`, `animinfo`, `lastanim` y `stopanim`. Conservá un único manejador por nombre. Si ya existe `/stopanim`, aplicá el ajuste que se muestra más abajo.
4. Compilá el modo de juego, guardá una copia del AMX anterior y probá el nuevo AMX en un servidor de desarrollo antes de desplegarlo.

```pawn
#include <a_samp>
#include <Pawn.CMD>
#include "copyanim.inc"

main() {}
```

En un proyecto existente, conservá su `main`. Si tenés restricciones de rol, definí `COPYANIM_RP_ALLOWED(%0)` antes del include para que consulte el estado del jugador. Hacé que devuelva falso durante inmovilizaciones, heridas o actividades incompatibles. Cuando otro sistema aplique una animación, llamá primero a `CopyAnim_Forget(playerid)` para que Espacio deje de controlar la copia anterior.

### Si ya existe /stopanim

Definí `COPYANIM_EXISTING_STOP_CMD` **antes** de incluir el módulo. Dentro del comando existente, después de validar los permisos y estados de rol, agregá esta línea. Si no hay una copia activa, se ejecutará la lógica habitual.

```pawn
if (CopyAnim_Stop(playerid)) return 1;
```

### Elección entre el servidor y el ASI

Agregá la marca exacta `[CopyAnim]` al nombre del servidor para que SyncMP delegue los comandos en Pawn. El Castillo local también se reconoce por su nombre. Otra opción es configurar el cliente antes de abrir GTA.

```ini
[SyncMP]
CopyAnimMode=server
```

`auto` es el valor predeterminado. `server` deja los comandos al servidor. `client` usa la implementación local del ASI y solo debe usarse si el servidor la admite. Reiniciá el juego después de cambiar este ajuste. El cliente nunca registra `/stopanim`.

## Selección y avisos

- `/copyanim ID` solo intenta copiar a ese jugador. `/copyanim` elige al jugador más cercano con un gesto permitido, visible en tu cliente, en el mismo mundo e interior y a 15 metros o menos. Si nadie cumple los requisitos, el chat explica qué impide copiar al jugador visible más cercano.
- `/animinfo` consulta al jugador visible más cercano dentro del radio, aunque su animación esté bloqueada. `/animinfo ID` también acepta tu propio ID.
- El chat distingue un ID inválido, tu propio ID, un jugador desconectado o NPC, otro mundo o interior, una posición que falta, la distancia y la falta de visibilidad por streaming. También distingue una animación sin sincronizar (índice 0), un índice desconocido, un estado bloqueado y un gesto no permitido. Muestra el índice, la biblioteca y el nombre cuando están disponibles.
- Ambos comandos identifican los 1812 índices nativos de SA-MP 0.3.DL. Se pueden copiar 611 gestos. Los otros 1201, incluidas las animaciones de objetos 1607 y 1612, solo se consultan. Pawn no reproduce cinemáticas ni animaciones sin índice nativo. `/playanim` y F9 quedan en el cliente.

### Acciones especiales

El chat muestra el nombre y el código de la [acción especial](https://open.mp/docs/scripting/resources/specialactions) junto con el índice que recibe el servidor. Si hay un equivalente visual permitido, aparece en otra línea. Por ejemplo, con la acción de teléfono (11) y el índice 0, se puede copiar el gesto `PED / PHONE_TALK` (1215).

Los cuatro bailes conservan el paso sincronizado de su propia familia. Si falta, se usa el bucle correspondiente. También hay equivalentes para levantar las manos, sentarse, beber, fumar y orinar. Las esposas, el jetpack, cargar objetos y las acciones desconocidas solo se informan.

El módulo valida el índice y la biblioteca antes de usar `ApplyAnimation`. Solo copia y guarda el movimiento. No transfiere acciones, objetos ni efectos. Ambos jugadores deben superar las comprobaciones de estado y rol. Quien copia debe estar libre de acciones especiales.

## Prueba automática

[test_copyanim.pwn](test_copyanim.pwn) simula tres jugadores y consulta los nombres reales de GTA en el servidor. Compilalo junto a `copyanim.inc` con el compilador Pawn, las cabeceras de SA-MP y YSI. Ejecutá el AMX como único modo de juego en un servidor de pruebas aislado en localhost. Deben aparecer 67 líneas con `PASS` y el mensaje `[MOCK] END failures=0`. La prueba recorre los 1812 índices con ambos comandos y comprueba las acciones especiales, la selección, los avisos, el radio, las restricciones, la solicitud de sincronización y la cancelación. Para verificar el resultado visual usá dos clientes.

## Prueba con dos jugadores

1. Poné a A y B a pie en el mismo interior y mundo virtual, a menos de 15 metros. B hace un saludo en bucle, por ejemplo `ON_LOOKERS / wave_loop`.
2. A escribe `/animinfo ID_DE_B` y después `/copyanim ID_DE_B`, reemplazando el ID por el número correspondiente.
3. B detiene su saludo. A debe seguir saludando. Comprobá desde B que la animación de A se ve. También podés verificarlo desde otro cliente sin el ASI.
4. A pulsa Espacio (sprint a pie por defecto), escribe `/lastanim` y luego `/stopanim`. Comprobá que la copia cesa en las dos pantallas.
5. Repetí fuera del radio, en otro mundo, en un auto y durante una acción bloqueada. Comprobá que no se inicia una copia. Al reconectar se borra la última animación guardada.

Se consulta el índice y el nombre de la animación que recibe el servidor. La copia se reproduce en el lugar, en bucle, con velocidad 4.1 y sincronización forzada al área de streaming. El instante exacto del ciclo, los objetos adjuntos y la velocidad original pueden diferir. La comprobación de streaming no determina si hay una pared entre los jugadores.

Referencias de la API de SA-MP en open.mp · [índices](https://open.mp/docs/scripting/functions/GetPlayerAnimationIndex) · [nombres](https://open.mp/docs/scripting/functions/GetAnimationName) · [sincronización](https://open.mp/docs/scripting/functions/ApplyAnimation) · [teclas](https://open.mp/docs/scripting/resources/keys) · [animaciones](https://open.mp/docs/scripting/resources/animations).
