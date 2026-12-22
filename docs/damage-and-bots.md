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
