# Daño de armas y bots (UT 436)

## Impactos que no hacían daño

Síntoma: en partidas offline con bots, algunos disparos se ven impactar pero no hacen daño. Pasaba con
varias armas, sobre todo a quemarropa.

### Cómo se midió

- **Prueba en partida** (`engine/SurrealEngine/Android/DamageTest.cpp`). Se activa solo si existe
  `System/SE-DamageTest.txt`. Deja quieto un bot delante del jugador y dispara cada arma con sus
  modos primario y alterno. Prueba varias distancias y apunta al centro, al pecho, a las piernas y a un
  costado. Por cada disparo registra en logcat (etiqueta `DamageTest`) el daño, los `TakeDamage`, los
  `Touch` y `HitWall` de los proyectiles, y cuánto se acercó cada proyectil al bot. Con `strafe=N`
  el bot corre de lado a lado.
- **Comparación con el UT original** (`tools/dtest`). Un mutador propio corre exactamente los mismos
  405 casos en el UT 436 del PC (servidor dedicado local) y en SurrealEngine. Los casos se forman con
  8 proyectiles más una traza de línea, 5 distancias, 3 desvíos laterales y 3 alturas.

### Causas encontradas (y corregidas)

1. **Una traza de línea que empieza dentro de un actor no lo golpeaba.** En el original, la traza
   golpea al actor en el punto de partida (distancia 0). En SurrealEngine, la intersección
   rayo-cilindro ignora el borde por el que el rayo *sale*, así que pasaba de largo. Esto afecta a
   todas las armas de impacto instantáneo (Enforcer, Minigun, Sniper, Shock primario, Pulse beam,
   Impact Hammer) cuando el punto de disparo queda dentro del enemigo: a quemarropa o con el bot
   encima. Corregido en `TraceTester::TraceActor`.
2. **Un proyectil que nace dentro de un actor nunca lo tocaba.** Al crear un actor no se revisaba
   con qué otros actores ya estaba superpuesto. Su primer movimiento empieza dentro del cilindro y no
   detecta nada. Afectaba a todos los proyectiles disparados a quemarropa: fragmentos del Flak, la
   bala del Flak, Shock alterno, Ripper, Pulse y Bio. Afectaba también a los fragmentos que suelta la
   bala del Flak al explotar pegada a un bot. Ahora `UActor::Spawn` hace `Touch` con los actores
   superpuestos que no bloquean, con la misma regla de bloqueo que `TryMove`.
3. **El daño de área (explosiones) usaba una cápsula torcida y atravesaba paredes.**
   `SphereCapsuleOverlap` restaba la altura en X, Y y Z: la cápsula quedaba en diagonal, así que a
   algunos lados el daño llegaba de más (y hasta curaba) y a otros de menos. Además
   `VisibleCollidingActors` no comprobaba que el actor fuera visible desde la explosión, como dice
   la documentación pública de UnrealScript. Las dos cosas están corregidas.

### Resultado

| | Casos distintos del original (daño sí/no) |
|---|---|
| Antes | 62 de 405: todos los que nacen dentro del objetivo (D=0) y todas las trazas desde dentro |
| Después | 13 de 405: cohetes que pasan al lado y explotan en la pared lejana (SurrealEngine hace 2 de daño, el original 0) |

Con el objetivo a distancia (25 a 400 unidades) los proyectiles y las trazas ya coincidían con el
original antes de la corrección. Los fallos al apuntar a un costado con Ripper, Pulse y Flak son
geometría del juego original: esas armas disparan desde el costado de la pantalla.

Para repetir la comparación, sigue `tools/dtest/README.md`.

## Bots atascados o con malas rutas

### Cómo se midió

`tools/dtest/Classes/DTBots.uc` es un mutador propio. Agrega 4 bots, saca de juego al jugador local y,
durante 4 minutos, mira a cada bot una vez por segundo. Cuenta un segundo «atascado» cuando el bot
se movió menos de 64 unidades en los últimos 4 segundos. Separa los segundos sin enemigo a la vista
(navegación pura) de los de combate. También cuenta los ítems recogidos y las muertes. Se corrió
igual en el UT 436 del PC (servidor dedicado local) y en SurrealEngine (AVD, con `?SpectatorOnly=1`).

### Causas encontradas (y corregidas)

1. **El temporizador de movimiento nunca vencía.** `UPawn::Tick` hacía
   `MoveTimer -= max(MoveTimer - elapsed, 0)`, que deja `MoveTimer` igual al tiempo de un cuadro
   para siempre. Un movimiento que no podía terminar (bloqueado, o dando vueltas alrededor del
   destino) no se cortaba nunca y el bot quedaba parado. Ahora `MoveTimer -= elapsed`.
2. **La búsqueda de rutas elegía ítems a los que no hay camino.** `FindBestInventoryPath` daba a un
   ítem sin ruta una distancia de 1 (el máximo peso posible), así que el bot lo elegía, no recibía
   ruta y se quedaba esperando. La búsqueda tenía además otros problemas:
   - ignoraba el tramo del bot al primer punto de navegación;
   - ignoraba el costo de cada punto (`ExtraCost`/`SpecialCost`) y los tipos de reachspec
     (volar, nadar, saltar, puertas);
   - tomaba como inicio los primeros 8 puntos alcanzables en el orden de la lista del mapa, no los
     más cercanos;
   - se cortaba a los 1000 pasos.

   Ahora la búsqueda es un Dijkstra desde los puntos alcanzables más cercanos, sumando el tramo
   inicial y esos costos, y respetando lo que el pawn puede hacer. Hace una sola búsqueda para todos
   los ítems y usa el `MinWeight` de entrada como umbral.
3. **Chocar con un borde o una pendiente empinada no avisaba al bot.** Al caminar, solo las
   superficies casi verticales (|normal z| < 0,2) disparaban `HitWall` y el deslizamiento. Un borde de
   escalón o un talud empinado frenaba al bot sin `HitWall`, así que nunca llamaba a `PickWallAdjust`
   (saltar o rodear). Ahora cuenta como pared toda superficie en la que no se puede caminar
   (normal z < 0,7071).

### Resultado

| Mapa | Medida | UT original (PC) | SurrealEngine antes | SurrealEngine después |
|---|---|---|---|---|
| DM-Deck16][ | segundos atascado sin enemigo | 3 % | 77 % | 36 % (con la corrección 1 y 2; la 3 se midió solo en Turbine) |
| DM-Deck16][ | distancia recorrida (u/s por bot) | 239 | 43 | 91 (con la corrección 1 y 2) |
| DM-Turbine | segundos atascado sin enemigo | 1,5 % | 53 % (solo con la corrección 1 y 2) | 25 % |
| DM-Turbine | ítems recogidos en 4 min | 230 | 132 (solo con la corrección 1 y 2) | 238 |

4. **El tiempo que falta para que reaparezca un ítem siempre valía 0.** `Sleep()` llevaba la cuenta
   en una variable interna del motor y nunca escribía `LatentFloat`, que es lo que lee UnrealScript.
   Un ítem recogido «duerme» hasta reaparecer, y los bots de UT esperan junto a él solo si faltan
   menos de 5 segundos (`markedItem.LatentFloat < 5`). Como valía 0, esperaban junto a todo ítem que
   no hubiera vuelto, hasta un minuto. Ahora `LatentFloat` lleva el tiempo que le queda al `Sleep`.

### Medición después del arreglo 4

La versión anterior de la prueba dejaba al jugador del emulador oculto pero visible para los bots
(SurrealEngine ignora `?SpectatorOnly=1`), y los bots se quedaban disparándole. Ahora `DTBots` lo saca
de juego (salud 0, `bIsPlayer` falso). Estas cifras son con la prueba corregida:

| Mapa | Medida | UT original (PC) | Arreglos 1 a 3 | Arreglos 1 a 4 |
|---|---|---|---|---|
| DM-Deck16][ | segundos atascado (todo) | 6 % | 25 % | 19 % |
| DM-Deck16][ | segundos atascado sin enemigo | 3 % | 23 % | 13 % |
| DM-Deck16][ | distancia recorrida (u/s por bot) | 239 | 169 | 176 |
| DM-Turbine | segundos atascado (todo) | 3 % | 28 % (prueba anterior) | 11 % |
| DM-Turbine | segundos atascado sin enemigo | 1,5 % | 25 % (prueba anterior) | 13 % |
| DM-Turbine | distancia recorrida (u/s por bot) | 200 | 119 (prueba anterior) | 160 |

Probé también reescribir `PickWallAdjust` (saltar o rodear al chocar con una pared), pero empeoró la
medición: un bot quedaba trabado contra la geometría. Lo descarté.

### Pendiente

Mejoró mucho, pero todavía no está a la par del original. Lo que queda está sobre todo en el combate
y en la física de movimiento, no en las rutas:

- **Bots colgados «cayendo».** Quedan en `PHYS_Falling` con velocidad casi cero, apoyados en un borde
  sin aterrizar. Se vio en los estados `Retreating` y `FallingState`.
- **Bots que retroceden contra una pared.** Siguen con aceleración, pero su velocidad es cero.
- **Menos muertes que en el original.** En 4 minutos hubo 6 a 12 muertes, contra 24 en el PC. Los bots
  pelean menos, así que falta revisar cómo se ven y cómo apuntan.
- **Bots trabados contra la geometría.** En algunos puntos un bot acelera y no se mueve, y
  `PickWallAdjust` no lo saca de ahí.
