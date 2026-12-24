# Cambios

Todas las versiones publicadas en [Releases](https://github.com/Hiigaaran/ut99-se-android/releases).
Los cambios al motor están detallados, parche por parche, en [engine/UPSTREAM.md](engine/UPSTREAM.md).

## 1.0.0

Primera versión estable. Reúne todo lo de las 0.x y cambia la llave de firma.

- **Firma nueva.** El APK se firma con una llave privada del proyecto (antes, con la llave pública de
  desarrollo). Quien tenga una 0.x debe desinstalarla una vez y volver a importar los datos del juego
  (ver "Actualizar desde una versión 0.x" en el README). Desde la 1.0.0, al desinstalar, Android ofrece
  conservar los datos.
- **Pruebas de bots.** `tools/dtest` incluye `DTWalk`, la prueba con la que se midió el fin de los
  movimientos (parche 0037).

## 0.4.2 (2026-12-24)

- **Consola y chat:** `CON` y `CHAT` abren el teclado del teléfono y toman el texto (parche 0033).
- **Espectador:** con FIRE sigue a cada jugador por turno y vuelve a la cámara libre (parche 0035).
- **Toques cortos:** un toque más corto que un cuadro ya no se pierde (parche 0035).
- **Servidores con ACE:** el launcher avisa que el anti-trampas ACE (NPLoader) no funciona en Android
  (parche 0036).
- **UT 451 en servidores públicos:** `.uz` con firma 5678, mapas ya bajados a `Cache/`, `.ini` que
  faltan y paquetes con mods que antes hacían fallar la carga (parche 0034). El filtro de la lista de
  servidores incluye 451.
- **Bots:** la inclinación de la vista ya no apunta hacia arriba (parche 0031), caen menos al ácido
  (parche 0032) y en DM-Turbine ya no se quedan yendo y viniendo entre dos puntos (parche 0037).

## 0.4.1 (2026-12-22)

- **Controles:** stick de movimiento analógico, el mismo esquema de gamepad en UT y Unreal Gold, y los
  controles táctiles se ven en los Samsung (parche 0025).
- **Daño de armas:** los disparos a quemarropa y desde dentro de un enemigo hacen daño, y las
  explosiones no atraviesan paredes (parche 0026). Comparado con el UT original en 405 casos.
- **Bots:** se atascan mucho menos (paredes, rampas, el aire, el agua), no caen al ácido una y otra
  vez, recogen los ítems sobre los que están parados y saltan hacia donde deben (parches 0027 a 0030).
- **UT 451:** probado contra un servidor 451 y offline. El launcher muestra la versión exacta de cada
  instalación (`UT 436`, `UT 451`).
- **UT 400:** se reconoce por sus paquetes v68 (parche 0024); sin probar con datos 400 reales.

## 0.4.0 (2026-12-21)

- **Multijugador** escrito desde cero (parches 0015 a 0023): entrar a servidores de UT 436 y 469 por
  dirección, en la red local o desde la lista de servidores de Internet; contraseñas; modo espectador;
  descarga de paquetes (también `.uz` por redirect HTTP) con pantalla de avance; cambio de mapa del
  servidor.

## 0.3.2 (2026-12-21)

- **Memoria estable** en partidas largas: los actores destruidos se liberan y los modelos ya no
  calculan los frames de mezcla de Deus Ex (de ~760 MB a ~500 MB en DM-Deck16][ con 8 bots).
- **La configuración se guarda mientras juegas**, no solo al salir.

## 0.3.1 (2026-12-21)

- Primera versión pública: SurrealEngine en Android con render Vulkan, launcher, importación de datos
  desde una carpeta o un ZIP, controles táctiles, gamepad, interfaz escalada y conversión de texturas
  BC1/BC2/BC3 en las GPU que no las soportan. Unreal Tournament y Unreal Gold.
