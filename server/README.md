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

## Prueba automática

[test_copyanim.pwn](test_copyanim.pwn) simula tres jugadores y reemplaza las funciones de consulta y reproducción por dobles de prueba. Compilalo junto a `copyanim.inc` con el compilador Pawn, las cabeceras de SA-MP y YSI. Ejecutá el AMX como único modo de juego en un servidor de pruebas aislado en localhost. Deben aparecer 15 líneas con `PASS` y el mensaje `[MOCK] END failures=0`. Esta prueba valida los comandos, el radio, las restricciones, la solicitud de sincronización y la cancelación. Para verificar el resultado visual usá dos clientes.

## Prueba con dos jugadores

1. Poné a A y B a pie en el mismo interior y mundo virtual, a menos de 15 metros. B hace un saludo en bucle, por ejemplo `ON_LOOKERS / wave_loop`.
2. A escribe `/animinfo ID_DE_B` y después `/copyanim ID_DE_B`, reemplazando el ID por el número correspondiente. Sin argumento se busca al jugador más cercano. Para consultar tu propio estado usá tu ID con `/animinfo`.
3. B detiene su saludo. A debe seguir saludando. Comprobá desde B que la animación de A se ve. También podés verificarlo desde otro cliente sin el ASI.
4. A pulsa Espacio (sprint a pie por defecto), escribe `/lastanim` y luego `/stopanim`. Comprobá que la copia cesa en las dos pantallas.
5. Repetí fuera del radio, en otro mundo, en un auto y durante una acción bloqueada. Comprobá que no se inicia una copia. Al reconectar se borra la última animación guardada.

Se consulta el índice y el nombre de la animación que recibe el servidor. La copia se reproduce en el lugar, en bucle, con velocidad 4.1 y sincronización forzada al área de streaming. El instante exacto del ciclo, los objetos adjuntos y la velocidad original pueden diferir. La comprobación de streaming no determina si hay una pared entre los jugadores.

Referencias de la API de SA-MP en open.mp · [índices](https://open.mp/docs/scripting/functions/GetPlayerAnimationIndex) · [nombres](https://open.mp/docs/scripting/functions/GetAnimationName) · [sincronización](https://open.mp/docs/scripting/functions/ApplyAnimation) · [teclas](https://open.mp/docs/scripting/resources/keys) · [animaciones](https://open.mp/docs/scripting/resources/animations).
