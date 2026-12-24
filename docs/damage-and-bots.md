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

### Más arreglos: movimiento, caídas y ácido (arreglos 5 a 10)

Con la prueba ya midiendo bien, aparecieron estos fallos del motor:

5. **`PostBeginPlay` dos veces.** Un actor creado mientras arranca el mapa (los mutadores, que crea
   `InitGame`) recibía `PreBeginPlay`, `BeginPlay`, `PostBeginPlay` y `SetInitialState` al nacer y otra
   vez en el recorrido de arranque. UT los manda una sola vez. Deus Ex los sigue recibiendo dos veces,
   porque el código de SurrealEngine dice que lo necesita.
6. **La aceleración del movimiento anterior.** Al empezar un `MoveTo`, `MoveToward`, `StrafeTo` o
   `StrafeFacing`, la aceleración seguía apuntando adonde iba el movimiento anterior hasta el siguiente
   tick. Un bot que empujaba una pared chocaba otra vez, `HitWall` ponía `MoveTimer` en −1 y el
   movimiento nuevo terminaba antes de cambiar la aceleración. El bot quedaba contra la pared para
   siempre. Ahora la aceleración apunta al destino desde el inicio del movimiento (y es cero si el bot
   ya está encima del destino).
7. **Bots encajados al caer.** Al caer contra una esquina interior, el bot chocaba con una pared, se
   deslizaba hacia la otra y se detenía; la velocidad se recalculaba a partir de un desplazamiento de 0
   y la gravedad nunca acumulaba. Ahora se desliza por la arista donde se juntan las dos paredes. Además,
   el control en el aire ya no empuja hacia arriba: un bot que iba hacia un punto más alto subía contra
   la gravedad hasta un techo y quedaba ahí.
8. **`SetLocation` no cambiaba la zona.** Solo un movimiento normal actualizaba `Region`. Un actor
   puesto en otro lugar con `SetLocation` (un teletransporte, un respawn) seguía en la zona anterior y
   sin `ZoneChange` hasta moverse de nuevo.
9. **Nado en el ácido.** Tres fallos juntos hacían que los bots no salieran del ácido de DM-Deck16][:
   al chocar una pared nadando, el motor subía al bot un escalón aunque el borde fuera más alto (salía
   medio cuerpo del agua, a una altura donde `CheckWaterJump` de UT ya no ve la pared, y volvía a caer);
   un bot que nadaba hacia arriba salía del agua lejos de la orilla y caía otra vez, una y otra vez; y la
   prueba de alcance al nadar creía alcanzables nodos 250 unidades por encima del agua. Ahora el bot nada
   por la superficie, sale contra la pared (donde UT lo hace saltar fuera) y la prueba de alcance se
   detiene en la superficie.
10. **(Reemplazado por el arreglo 12.)** Creí que los bots «perdían el piso» en la rampa junto al pozo
    pequeño de DM-Deck16][. Las pruebas de piso dieron lo mismo en los dos motores: ahí de verdad no hay
    piso, y los bots del original también caen. La diferencia real está en el arreglo 12.

La prueba ahora también cuenta el daño entre bots. Con 4 bots, 4 minutos por corrida:

| Mapa | Medida | UT original (PC) | Arreglos 1 a 4 | Arreglos 1 a 10 |
|---|---|---|---|---|
| DM-Deck16][ | segundos atascado (todo) | 2 a 6 % | 16 a 25 % | 5 a 7 % |
| DM-Deck16][ | distancia recorrida (u/s por bot) | 216 a 250 | 163 a 188 | 215 a 219 |
| DM-Deck16][ | muertes entre bots | 18 a 27 | 7 a 12 | 10 a 15 |
| DM-Deck16][ | impactos entre bots | 67 a 125 | 30 a 50 | 52 a 66 |
| DM-Deck16][ | muertes en el ácido | 1 a 3 | 8 a 15 | 11 a 18 |
| DM-Turbine | segundos atascado (todo) | 3 % | 11 % | 9 a 16 % |
| DM-Turbine | muertes entre bots | 24 a 33 | 6 | 8 a 18 |

Las cifras varían mucho de una corrida a otra, por eso van en rangos. Los bots ya se mueven como en el
original en DM-Deck16][. Las muertes entre bots siguen más bajas por el ácido: los bots que caen ahí
ya salen, pero todavía caen más que en el original.

### Arreglos 11 a 15: el ácido y los ítems

11. **Rutas a pie que pasan por el ácido.** La prueba de «¿puedo llegar caminando?» solo miraba si el
    destino estaba en una zona que hace daño, no el camino. Un recorrido que bajaba al ácido y salía
    del otro lado contaba como válido, y los bots iban por ahí a buscar ítems junto al pozo.
12. **El evento `Falling`.** Cuando un pawn pisa un borde y empieza a caer, UT le avisa con `Falling`.
    Los bots pasan entonces a `FallingState` y saltan hacia su destino. SurrealEngine no lo enviaba:
    en la rampa junto al pozo pequeño los bots caían al ácido en vez de saltar al otro lado.
13. **`EAdjustJump`.** Debe dar la velocidad horizontal para caer justo en `Destination`, con la velocidad
    vertical que ya tiene el pawn. SurrealEngine ignoraba esa velocidad vertical y el destino, y siempre
    daba la velocidad máxima hacia donde miraba el bot.
14. **`PickWallAdjust` al saltar.** Ponía el destino del salto a 1 unidad del bot. Con el arreglo 13 el
    bot saltaba en el lugar una y otra vez. Ahora apunta a donde cae un salto a toda velocidad.
15. **`SetCollision` no soltaba los contactos.** Cuando un ítem pasa a manos de un pawn apaga su
    colisión, pero seguía en la lista de contactos del pawn (y de los otros ítems). Esa lista tiene 4
    lugares; llena con las armas que el bot ya llevaba, el bot no podía tocar nada más y se quedaba
    parado encima de armas y munición sin recogerlas.

Con los arreglos 1 a 15 (4 bots, 4 minutos por corrida):

| Mapa | Medida | UT original (PC) | Arreglos 1 a 10 | Arreglos 1 a 15 |
|---|---|---|---|---|
| DM-Deck16][ | segundos atascado sin enemigo | 1,6 a 3,7 % | 2 a 8 % | 1,5 a 3,5 % |
| DM-Deck16][ | segundos atascado (todo) | 3 a 4 % | 5 a 7 % | 7 a 10 % |
| DM-Deck16][ | ítems recogidos | 195 a 239 | 184 a 227 | 268 a 279 |
| DM-Deck16][ | muertes en el ácido | 0 a 4 | 11 a 18 | 2 a 4 |
| DM-Deck16][ | muertes entre bots | 20 a 28 | 10 a 15 | 9 a 17 |
| DM-Turbine | segundos atascado (todo) | 3 % | 9 a 16 % | 9 % |
| DM-Turbine | distancia recorrida (u/s por bot) | 200 a 208 | 141 a 160 | 169 |
| DM-Turbine | impactos entre bots | 128 | 79 a 102 | 131 |

### Combate: lo que se midió

> Nota: estas cifras comparaban bots de distinta dificultad (ver la sección siguiente). Las conclusiones sobre puntería y distancia de esta sección quedaron corregidas allí.

Mediciones en DM-Deck16][, con 4 bots, 4 minutos por corrida, con los arreglos 1 a 15. Los números de
PC son del UT original 436.

| Medida | UT original (PC) | SurrealEngine |
|---|---|---|
| Muertes entre bots | 18 a 28 | 9 a 21 |
| Daño por segundo disparando: minigun | 20,1 | 5,4 |
| Daño por segundo disparando: Shock Rifle | 13,4 | 4,7 |
| Daño por segundo disparando: Enforcer | 11,1 | 6,6 |
| Daño por segundo disparando: Flak Cannon | 24 | 43 |
| Disparos sin línea de vista | 10 % | 23 % |
| Desvío de la mirada al disparar (p90, 65536 = vuelta) | 1411 | 6965 |
| Distancia al ver por primera vez a un enemigo (mediana) | 827 | 991 |
| Disparos quieto (`RangedAttack`) a más de 1500 u | 4 a 7 % | 34 a 39 % |
| Muertes en el ácido por corrida | 0 a 3 | 1 a 5 |

Conclusiones:

- Las armas de proyectil y el Flak hacen el daño que deben. Lo que falla son las armas de impacto
  instantáneo (minigun, Shock, Enforcer), y por dos razones.
- La primera: los bots disparan sin mirar al enemigo, casi siempre mientras caen o saltan
  (`FallingState`) o lo persiguen (`Hunting`). Quietos (`RangedAttack`) apuntan bien.
- La segunda: se quedan quietos disparando desde lejos (más de 1500 unidades) mucho más que en el
  original. A esa distancia las armas instantáneas fallan más.
- Las trazas con caja que usa `TacticalMove` para elegir hacia dónde moverse dan casi lo mismo en los
  dos motores. Se probaron desde los 232 nodos de ruta del mapa, con `DTTrace`. Eso no es la causa.
- Muertes en el ácido al empezar: en el S26 tres bots murieron en el ácido en el primer medio minuto.
  Se repitió en el emulador con el inicio normal (espera de "listo", `DTStart`). Los bots aparecen
  bien y en el primer medio minuto ninguno cayó al empezar. En las corridas largas el ácido mata 1 a 5
  bots por corrida, contra 0 a 3 en el original. Lo del S26 parece mala suerte, pero hay que seguir
  mirándolo.

Prueba en el Galaxy S26 con DM-Deck16][ y 4 bots: unos 72 FPS (frame típico de 12,5 ms, peor de 21 ms),
más de 3 minutos sin cierres ni errores en el log.

### Puntería con armas instantáneas (arreglo 16)

Al repetir las mediciones apareció una diferencia en las pruebas mismas. El `User.ini` de
SurrealEngine en el emulador tenía la dificultad de los bots en 0 (Novato) y el ajuste automático
activado, valores elegidos alguna vez en el menú de práctica. El del PC tenía 1 (Promedio). Las cifras
de la sección anterior comparaban bots Novato de habilidad 0 contra bots de habilidad 1. Un Novato
gira más lento, apunta peor y, como ataca de más lejos, se queda quieto disparando a más distancia.
Ahora `DTBots` fija la dificultad en 1, sin ajuste automático y en el orden de la lista, en los dos
motores.

Con los mismos bots, la mayor parte de la diferencia desaparece. Por estado, la puntería es igual:
quietos (`RangedAttack`) el desvío mediano es 0 a 1 en los dos motores, cayendo (`FallingState`) es
pequeño en los dos, y persiguiendo (`Hunting`) es malo también en el original (9 de 13 disparos con
más de 3000 de desvío), porque el bot dispara mientras mira hacia donde camina. Tampoco quedan bots
destruidos en la lista de pawns (se revisó en cada segundo de cada corrida).

Sí quedaba un error en el motor, en cómo inclina la vista un pawn (`UPawn::TickRotating`). Se midió
con `DTPitch`, un pawn sin IA al que se le pide una inclinación:

| Inclinación pedida | UT original | SurrealEngine antes | SurrealEngine ahora |
|---|---|---|---|
| 0 (después de 12000) | 0 | 3072 | 0 |
| 500 | 500 | 3072 | 500 |
| 2000 | 2000 | 3072 | 2000 |
| 5000 | 3072 | 5000 | 3072 |
| 12000 | 3072 | 12000 | 3072 |
| -2000 | -2000 | -2000 | -2000 |
| -5000 | -3072 | -3072 | -3072 |

(con `RotationRate.Pitch` = 3072, la de los bots). El original pone la inclinación pedida al instante,
limitada a `RotationRate.Pitch` hacia arriba y hacia abajo. SurrealEngine hacía bien el límite hacia
abajo, pero hacia arriba usaba el máximo en vez del mínimo: un bot que debía mirar al frente miraba 17
grados hacia arriba, y uno que miraba muy arriba no tenía límite. El giro horizontal ya era igual (unas
30000 unidades por segundo en los dos).

Resultado, 2 corridas por motor con los mismos 4 bots (habilidad 1), 4 minutos cada una:

| Medida | UT original (PC) | SurrealEngine |
|---|---|---|
| Inclinación al disparar igual a 0 | 136 de 142 | 146 de 153 y 83 de 86 |
| Daño por disparo, armas instantáneas | 10,7 y 16,9 | 8,5 y 15,7 |
| Daño por disparo: minigun | 13,0 y 29,5 | 7,3 y 15,7 |
| Daño por disparo: Shock Rifle | 7,8 y 14,1 | 12,0 |
| Daño por disparo: Enforcer | 10,0 y 13,8 | 13,3 |
| Desvío de la mirada al disparar (p90) | 196 a 2694 | 855 a 2762 |
| Disparos sin línea de vista | 9 a 18 % | 12 a 21 % |
| Disparos quieto a más de 1500 u | 2 de 113 y 2 de 53 | 13 de 115 y 6 de 61 |
| Muertes entre bots | 19 y 21 | 15 y 21 |
| Muertes en el ácido | 0 | 7 y 6 |

Las armas instantáneas hacen ahora un daño parecido al del original; la variación entre corridas es
grande (la minigun va de 13 a 29 en el PC). Lo que más separa a los dos motores ya no es la puntería,
sino el ácido: con los mismos bots, en SurrealEngine mueren 6 o 7 por corrida en las piletas de ácido
(casi siempre huyendo, `Retreating`, o paseando), y en el original ninguno. Eso también baja las
muertes entre bots.

Para quien juegue: si los bots parecen torpes, revisar la dificultad en el menú de práctica. El juego
la guarda en `SE-User.ini` (sección `[Botpack.ChallengeBotInfo]`, `Difficulty` y `bAdjustSkill`).

### El ácido otra vez (arreglos 17 y 18)

Con los mismos bots en los dos motores (habilidad 1), en SurrealEngine morían 4 a 9 bots por corrida en
el ácido de DM-Deck16][, y en el original 0 a 2.

Primero se descartó la salida del ácido. `DTSlime` pone a un bot en 7 puntos fijos del ácido. El ácido
mata en unos 3 segundos en los dos motores, y los bots salen más o menos igual (9 de 14 en el original,
6 de 14 en SurrealEngine; la muestra es chica). Desde esos puntos los dos motores ven alcanzables los
mismos nodos de ruta (106 de 112 iguales) y eligen rutas parecidas. Lo que cambia es cuántas veces caen:
en el original 2 a 6 caídas al ácido por corrida, en SurrealEngine 11 a 13.

Registrando cada caída se vio dónde. En tres bordes sobre el ácido, el bot del original salta y el de
SurrealEngine se deja caer (velocidad vertical 0):

| Borde | Original: salta / se cae | SurrealEngine: salta / se cae |
|---|---|---|
| (800, -300, -1050), hacia el escudo | 10 / 2 | 3 / 37 |
| (700, 900, -800) | 11 / 1 | 5 / 27 |
| (1100, 900, -750) | 18 / 1 | 0 / 11 |

17. **El salto contra un borde se perdía.** Cuando un bot que camina choca con el borde de una
    plataforma más alta, `HitWall` llama a `PickWallAdjust`, que lo hace saltar (`Velocity.Z = JumpZ`,
    `PHYS_Falling`). Pero el movimiento a pie seguía: se deslizaba por la pared, volvía a buscar el piso
    y al final recalculaba la velocidad a partir del desplazamiento, con Z en 0. El salto desaparecía y
    el bot caía al hueco. Ahora, si el script cambia la física durante el movimiento, el movimiento a pie
    termina ahí y conserva la velocidad que le dio el script.
18. **El destino del salto de `PickWallAdjust`.** El arreglo 14 lo ponía donde cae un salto a toda
    velocidad (unas 300 unidades adelante). En el original el destino no cambia: en los 10 saltos medidos
    sobre el borde del escudo, el bot seguía apuntando al escudo, 100 unidades adelante y 28 más arriba.
    Con 300 unidades el bot saltaba más allá de la plataforma y caía al ácido. Ahora `PickWallAdjust` no
    toca el destino.

Resultado, 2 corridas por motor con los mismos 4 bots, 4 minutos cada una:

| Medida | UT original (PC) | Antes | Arreglos 17 y 18 |
|---|---|---|---|
| Caídas al ácido | 2 a 6 | 11 a 13 | 4 y 4 |
| Muertes en el ácido | 0 a 2 | 4 a 9 | 3 y 2 |
| Caídas con salto | 90 a 124 | 69 a 87 | 166 a 200 |
| Muertes entre bots | 14 a 21 | 14 a 21 | 13 y 15 |
| Segundos atascado | 2,6 a 4,3 % | 5,1 a 6,8 % | 4,5 a 5,0 % |

Quedan algunas caídas más que en el original. Varias empiezan con el destino en el mismo lugar del
bot: vienen del otro caso de `PickWallAdjust`, que mueve al bot 1 unidad hacia un costado. No se midió
cuánto se aparta el original en ese caso. Los bots de SurrealEngine también saltan más veces que los del
original.

### DM-Turbine: el fin de un movimiento (arreglo 19)

Con la misma dificultad en los dos motores (habilidad 1), en DM-Turbine los bots de SurrealEngine
recorrían 165 u/s contra 194 del original y pasaban el 20 % del tiempo atascados (el original, 4 %).
Casi todo era un solo bot: 150 segundos yendo y viniendo entre `PlayerStart6` y `PathNode81`, un
nodo 42 unidades más alto, en un escalón.

Para ver cómo termina un movimiento se usó `DTWalk`, un pawn sin IA que camina de un punto al otro
con `MoveTo` y con `MoveToward`, en los dos motores:

| | UT original | SurrealEngine antes | SurrealEngine ahora |
|---|---|---|---|
| Distancia horizontal al terminar el movimiento | unas 6 u (a 10 u todavía no termina) | 89 u (a 400 u/s) | menos de 8 u |
| Aceleración al terminar | 0: el pawn frena | la misma: sigue caminando | 0 |

SurrealEngine daba por llegado un destino cuando faltaba menos de un quinto de segundo (89 unidades a
toda velocidad) y dejaba la aceleración puesta. El bot «llegaba» a `PathNode81` desde abajo del
escalón, la ruta desde donde estaba lo mandaba de vuelta a `PlayerStart6`, y así una y otra vez.
Ahora el movimiento termina a menos de 8 unidades (si el destino es un pawn, cuando se tocan, porque
no se puede acercar más) y la aceleración vuelve a 0.

El original además frena a la mitad en los dos últimos pasos antes del destino. Se probó copiarlo,
pero en DM-Deck16][ los bots caían más al ácido (11 y 10 por corrida, contra 4 a 11 antes): un bot que
frenaba junto a un borde saltaba con menos velocidad. Se dejó afuera.

4 bots, 4 minutos por corrida:

| Mapa | Medida | UT original (PC) | SurrealEngine antes | SurrealEngine ahora |
|---|---|---|---|---|
| DM-Turbine | distancia recorrida (u/s por bot) | 193 a 211 | 165 | 192 y 196 |
| DM-Turbine | segundos atascado (todo) | 2,9 a 4,6 % | 20 % | 3,5 % (7 % con el frenado) |
| DM-Deck16][ | distancia recorrida (u/s por bot) | 208 a 232 | 207 a 233 | 225 y 233 |
| DM-Deck16][ | segundos atascado (todo) | 2,5 a 9,8 % | 4,5 a 7 % | 3,9 y 4,7 % |
| DM-Deck16][ | caídas al ácido | 2 a 6 | 4 a 11 | 8 y 8 |

### Pendiente

- **Ácido.** Quedan 2 o 3 muertes por corrida en el ácido de DM-Deck16][, contra 0 a 2 en el
  original. Falta medir hacia dónde se aparta el original cuando `PickWallAdjust` no puede saltar.
- **DM-Turbine (resuelto, arreglo 19, parche 0037).** Los bots recorren lo mismo que en el original.
- **Muertes entre bots.** Siguen más bajas que en el original (11 a 18 contra 15 a 35 por corrida).
- **Consola en el teléfono (resuelto, parche 0033).** `CON` abre la consola de UWindow en modo rápido:
  el juego sigue y `bUWindowActive` queda en falso, aunque la consola está en el estado `UWindow`. El motor
  solo miraba `bUWindowActive`, así que no abría el teclado y descartaba las letras. Ahora mira también el
  estado. Probado en el emulador con el teclado virtual: texto, borrar y Enter en la consola y en el chat.
