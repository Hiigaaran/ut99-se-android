# DTest: prueba de daño reproducible

Mutador de UnrealScript escrito para este proyecto. Hace los mismos disparos en el UT original y en
SurrealEngine, y así se pueden comparar caso por caso.

- Pone un objetivo quieto (`DTTarget`, una subclase de `TMale1` que suma el daño que recibe) en un
  PlayerStart con espacio libre delante.
- Lanza 405 casos: 8 proyectiles de UT (fragmento y bala del Flak, cohete, bola del Shock, Ripper
  primario y alterno, bola del Pulse, Bio) y una traza de línea (las armas de impacto instantáneo).
  Usa 5 distancias (0 = nace 10 unidades dentro del objetivo, 25, 60, 150 y 400), 3 desvíos laterales
  (0, 12 y 22) y 3 alturas (0, +30 y −30).
- Por cada caso escribe en el log una línea `DTEST case=N kind=... D=.. L=.. H=.. dmg=.. hits=..`.
- Saca de la línea de tiro a los bots y al jugador local.

## Compilar (con el UCC del UT original, en una copia de la carpeta System)

1. Copia la carpeta `Classes` a `<copia de UT>/DTest/Classes`.
2. Agrega `EditPackages=DTest` al final de la lista de `EditPackages` del `UnrealTournament.ini` de
   esa copia.
3. Ejecuta `UCC make`. Te deja `System/DTest.u`.

## Correr

- Original (servidor dedicado local, sin red hacia afuera):
  `UCC server "DM-Deck16][?Game=Botpack.DeathMatchPlus?Mutator=DTest.DTMutator" -multihome=127.0.0.1`
  y guarda las líneas `DTEST` de la salida.
- SurrealEngine en Android: copia `DTest.u` a `System/` del juego y arranca el mapa con
  `?Mutator=DTest.DTMutator`. Las líneas salen en logcat.
- Para comparar: `python compare.py original.txt surreal.txt`.

## DTBots: bots atascados

`DTBots` agrega 4 bots y cuenta, durante 4 minutos, los segundos en que cada bot no avanzó. Separa
los segundos sin enemigo a la vista, que miden la navegación. Al final escribe
`DTBOTS summary ... roamStuckPct=... pickups=... kills=...`, y por cada segundo atascado una línea
`DTBOTS stuck` con el estado, el `MoveTarget` y la física del bot.

- Original: `UCC server "DM-Deck16][?Game=Botpack.DeathMatchPlus?Mutator=DTest.DTBots" -multihome=127.0.0.1`
- SurrealEngine: `DM-Deck16][?Game=Botpack.DeathMatchPlus?Mutator=DTest.DTBots?SpectatorOnly=1`

Además de `summary` y `stuck`, `DTBots` escribe:

- `DTBOTS dmg`: cada daño de un bot a otro (tipo, cantidad, distancia, arma). El resumen suma
  `dmgEvents`, `dmgTotal`, y cuenta los segundos con enemigo, con línea de vista y disparando.
- `DTBOTS suicide` y `DTBOTS selfdmg`: muertes sin asesino y daño de la zona (ácido, caídas).
- `DTBOTS enterslime`, `leavewater`, `swim` y `fallstart`: cómo entra y sale un bot del ácido.
- `DTBOTS hang` y `pickprobe`: cada tick de un bot que cae en un punto fijo, y cada segundo en que un
  bot está junto al ítem que busca (si lo toca, si lo quiere, cuánta munición tiene).
- `DTBOTS firing`, `acquire` y `trans`: cada muestra en que un bot dispara (arma, distancia, línea de
  vista, estado, cuánto se desvía su mirada del enemigo), cada vez que elige un enemigo nuevo, y cada
  cambio de estado con enemigo.
- `DTBOTS painnav`, `surface` y `floor`: al empezar, los nodos de ruta cerca del ácido, la altura de la
  superficie y el piso en puntos fijos de DM-Deck16][ (para comparar los dos motores).

El jugador local queda fuera del juego (salud 0 y `bIsPlayer` falso), porque SurrealEngine no hace caso
de `?SpectatorOnly=1` y los bots le disparaban.

`DTBotsFlak` es igual, pero cada bot lleva solo el Flak Cannon. `DTProbe` es el actor invisible con el
que se lee la zona de un punto.

`DTStart` no toca el inicio de la partida: deja la espera de "listo" normal, marca al jugador como
listo a los 6 segundos y registra (`DTSTART`) dónde está cada bot, su zona y cada daño que recibe en
los primeros 15 segundos. `DTTrace` hace, desde cada nodo de ruta del mapa, las mismas trazas con caja
que usa `TacticalMove` para elegir hacia dónde moverse, y escribe una línea por nodo (`DTTRACE`) para
comparar los dos motores punto por punto.

`DTBots` fija los bots antes de crearlos: dificultad 1 (Promedio), sin ajuste automático y en el orden
de la lista. Así los dos motores usan los mismos bots aunque el `User.ini` de cada uno tenga otra
dificultad. Escribe una línea `DTBOTS bot` con la habilidad de cada bot.

`DTPitch` crea un Pawn invisible sin IA (`DTPitchPawn`) y le pide varias inclinaciones verticales
(`DesiredRotation.Pitch`) con dos valores de `RotationRate.Pitch`. Escribe a cuánto llegó cada una
(`DTPITCH want= got=`). Después le pide un giro horizontal de 24000 y registra cuánto giró en cada
tick (`DTPITCH yaw`).

`DTBots` también registra cada caída (`DTBOTS fall`: dónde empezó, estado, velocidad, destino y si fue
un salto), cada aterrizaje (`DTBOTS land`), las caídas que terminan en el ácido (`DTBOTS slimefall`) y
cada tick de nado (`DTBOTS sw`).

`DTSlime` es `DTBots` más una prueba fija: cada 15 segundos pone a un bot con salud completa en uno de
7 puntos del ácido de DM-Deck16][ y registra si sale y cuánto tarda (`DTSLIME out`/`died`). En los 7
primeros también registra qué nodos de ruta ve alcanzables (`DTSLIME reach`) y el primer paso de la ruta
hacia varios nodos del mapa (`DTSLIME path`).

## DTWalk: cómo termina un movimiento

`DTWalk` (con `DTWalkPawn`, un pawn sin IA) camina en DM-Turbine de `PlayerStart6` a `PathNode81`,
primero con `MoveTo` y después con `MoveToward`, y escribe cada tick la posición, la velocidad, la
aceleración y cuándo terminó el movimiento (`DTWALK run=...`). Antes registra el piso a lo largo de la
línea (`DTWALK floor` y `boxfloor`). Así se midió que en el original un movimiento a pie termina a
unas 6 unidades del destino y deja la aceleración en 0 (parche 0037).

- Original: `UCC server "DM-Turbine?Game=Botpack.DeathMatchPlus?Mutator=DTest.DTWalk" -multihome=127.0.0.1`
- SurrealEngine: `DM-Turbine?Game=Botpack.DeathMatchPlus?Mutator=DTest.DTWalk?SpectatorOnly=1`
