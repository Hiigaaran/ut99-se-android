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
