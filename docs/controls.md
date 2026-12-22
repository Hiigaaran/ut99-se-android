# Controles

## Controles táctiles

- **Stick izquierdo (analógico).** Se mueve con la intensidad del desplazamiento y va a velocidad
  completa desde el 80 % del radio. Usa los ejes de joystick del juego (`JoyX`/`JoyY`), así que
  funciona aunque tu `User.ini` no asigne W/A/S/D (el `User.ini` de UT de Steam deja W, A y D sin
  asignar).
- **Arrastre en la mitad derecha** para mirar.
- **Botones:** FIRE, ALT, JUMP, DUCK, NEXT (siguiente arma), CHAT, CON (consola) y MENU.
- En los menús, el toque funciona como mouse.
- Los controles se ocultan cuando hay un gamepad o un mouse **externo** conectado. Los dispositivos
  internos del teléfono (por ejemplo, el `sec_touchpad` de los Samsung Galaxy) no cuentan.
- La opacidad y el tamaño de los controles se ajustan en el launcher («Controles»).

## Gamepad

El mismo esquema en UT y en Unreal Gold:

| Control | En partida | En menús |
|---|---|---|
| Stick izquierdo | Moverse y desplazarse de lado (analógico) | Mover el cursor |
| Stick derecho | Mirar | Mover el cursor |
| RT | Disparo | Clic |
| LT | Disparo alterno | — |
| A | Saltar | Clic |
| B | Agacharse | Atrás (Escape) |
| RB | Arma siguiente | Tab |
| LB | Arma anterior | Tab |
| X | Usar objeto del inventario | Borrar |
| Y | Chat (`say`) | Enter |
| Cruceta ← / → | Objeto anterior / siguiente del inventario | Flechas |
| Cruceta ↑ | Usar objeto del inventario | Flechas |
| Cruceta ↓ | Libre (`Joy14`) | Flechas |
| Select / Back | Marcador | Atrás |
| Start | Menú | Menú |
| L3 / R3 | Libres (`Joy15` / `Joy16`) | — |

### Cómo funciona

Los botones llegan al juego como las teclas `Joy1`…`Joy16`, y los sticks como los ejes `JoyX`,
`JoyY` (movimiento) y como mouse (vista). Así, cada botón se puede reasignar desde el menú de
controles del juego o en `System/User.ini`, sección `[Engine.Input]`.

| Tecla | Botón | Acción por defecto |
|---|---|---|
| Joy1 | RT | `Fire` |
| Joy2 | A | `Jump` |
| Joy3 | LT | `AltFire` |
| Joy4 | B | `Duck` |
| Joy5 | RB | `NextWeapon` |
| Joy6 | LB | `PrevWeapon` |
| Joy7 | X | `InventoryActivate` |
| Joy8 | Y | `Talk` |
| Joy9 | Select | `ShowScores` |
| Joy11 | Cruceta ← | `InventoryPrevious` |
| Joy12 | Cruceta ↑ | `InventoryActivate` |
| Joy13 | Cruceta → | `InventoryNext` |
| Joy14 | Cruceta ↓ | — |
| JoyX | Stick izq. horizontal | `Axis aStrafe Speed=2` |
| JoyY | Stick izq. vertical | `Axis aBaseY Speed=2` |

La primera vez que abres cada juego con esta versión, el launcher escribe esas acciones en
`System/SE-User.ini` (el archivo que usa SurrealEngine cuando existe) y en `System/User.ini`.
**Solo toca las teclas vacías o con el valor de fábrica del juego**; si ya cambiaste un botón, se
respeta. Antes de escribir guarda una copia del archivo original como
`User.ini.antes-del-gamepad` (o `SE-User.ini.antes-del-gamepad`). Para volver atrás, renombra esa
copia a su nombre original.

### Ajustes

En el launcher, el botón «Gamepad» ajusta:

- **Velocidad de la vista** (0.5x a 3.0x) del stick derecho.
- **Zona muerta** (5 % a 45 %) de los dos sticks. Súbela si el personaje se mueve o la vista gira sin
  tocar los sticks.

Probado con un Razer Kishi V2 Pro en un Samsung Galaxy S26.
