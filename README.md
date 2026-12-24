# UT99 SE Android

El objetivo de este proyecto es un APK para Android que pueda correr **todas las versiones posibles de
Unreal Tournament (UT99)** y **Unreal Gold**, y que siga creciendo con parches y mods. Usa una versión
modificada de [SurrealEngine](https://github.com/dpjudas/SurrealEngine), una reimplementación libre del
motor Unreal Engine 1, con render por Vulkan.

El APK **no incluye datos del juego**: cada persona importa los archivos de su propia copia de UT99 o
Unreal Gold.

> Estado: **pre-alpha (0.4.x)**. Funciona y se puede jugar contra bots. El multijugador está en
> desarrollo: ya se puede entrar a servidores de UT 436, 451 y 469 con el botón **Conectar**, por
> dirección, buscando en la red local o en la lista de servidores de Internet. Se bajan los paquetes que falten (también `.uz`) y se
> sigue jugando cuando el servidor cambia de mapa (ver [docs/multiplayer.md](docs/multiplayer.md)). Hay errores conocidos (ver abajo). Probado en el emulador de Android Studio con un perfil parecido a un
> Samsung Galaxy S26 (2340×1080, Android 16, x86_64) y en un Galaxy S26 real (unos 72 FPS en
> DM-Deck16][ con 4 bots).

## Capturas

| | |
|---|---|
| ![Launcher](docs/images/launcher.jpg) | ![Partida de UT con los controles táctiles](docs/images/ut-match.jpg) |
| Launcher: importar juegos, tamaño de interfaz y opacidad de los controles | UT99: partida con los controles táctiles |
| ![Menú de UT escalado](docs/images/ut-menu-preferences.jpg) | ![Chat en partida](docs/images/ut-chat.jpg) |
| Menús UWindow escalados 2x para pantallas de teléfono | Chat en partida |
| ![Teclado en pantalla para el chat](docs/images/ut-chat-keyboard.jpg) | ![Intro de UT](docs/images/ut-intro.jpg) |
| Teclado en pantalla para el chat y la consola | Intro de UT99 |
| ![Nuevo juego en Unreal Gold](docs/images/ug-new-game.jpg) | ![Partida de Unreal Gold](docs/images/ug-match.jpg) |
| Unreal Gold: menú y nuevo juego | Unreal Gold: campaña (Vortex Rikers) |
| ![DM-Deck16][ con 8 bots](docs/images/ut-deck16.jpg) | ![Practice Session recuerda la última partida](docs/images/ut-practice-saved.jpg) |
| DM-Deck16][: botmatch de 12 minutos sin crecer la memoria | Practice Session recuerda el tipo de juego y el mapa |

## Novedades de v0.4.2

- **Consola y chat:** `CON` y `CHAT` abren el teclado del teléfono y toman el texto.
- **Espectador:** con **FIRE** sigue a cada jugador por turno (cámara detrás, con su vida en el HUD)
  y después del último vuelve a la cámara libre. Probado con servidores 436 y 469.
- **Toques cortos:** un toque más corto que un cuadro ya no se pierde (disparo, salto…).
- **Servidores con ACE:** el anti-trampas ACE (NPLoader) necesita módulos nativos de Windows o Linux
  y no funciona en Android; el launcher ahora avisa con **Servidor no compatible**.
- **UT 451 en servidores públicos:** archivos `.uz` del formato de 451, mapas ya bajados a `Cache/`,
  paquetes con mods que antes hacían fallar la carga. El filtro de la lista incluye 451.
- **Bots:** apuntan como en el original (la inclinación de la vista estaba mal), caen menos al ácido
  y en DM-Turbine ya no se quedan yendo y viniendo entre dos puntos: recorren lo mismo que en el
  original (ver [docs/damage-and-bots.md](docs/damage-and-bots.md)).

## Novedades de v0.4.1

- **Controles:** stick de movimiento analógico, esquema de gamepad moderno igual en UT y Unreal Gold,
  y los controles táctiles se ven en los Samsung (ver [docs/controls.md](docs/controls.md)).
- **Daño de armas:** los disparos a quemarropa y desde dentro de un enemigo ya hacen daño (armas de
  impacto instantáneo, fragmentos del Flak, Shock, Ripper, Pulse, Bio), y las explosiones ya no
  atraviesan paredes. Comparado con el UT original en 405 casos de prueba.
- **Bots:** se atascan mucho menos (paredes, rampas, el aire, el agua), ya no caen al ácido una y otra
  vez, recogen los ítems sobre los que están parados y saltan hacia donde deben. Matan algo menos que
  en el original; lo pendiente está en [docs/damage-and-bots.md](docs/damage-and-bots.md).
- **UT 451:** probado contra un servidor 451 (parche UTPG 451b) y offline con datos 451. El launcher
  ahora muestra la versión exacta de cada instalación de UT (por ejemplo `UT 436` o `UT 451`).
- **UT 400:** se reconoce por sus paquetes v68 (ver [docs/v400.md](docs/v400.md)).

## Qué funciona (v0.4.2)

- **Multijugador (en desarrollo).** Servidores de UT 436, 451 y 469:
  - botón **Conectar** con dirección y nombre, **Buscar en LAN** o **Internet** (lista de los servidores
    maestros de la comunidad, con ping y filtro de versiones compatibles);
  - servidores con contraseña (se pide y se recuerda) y modo espectador;
  - los paquetes que falten se bajan del servidor, por su redirect HTTP (también `.uz`) o por la
    conexión, con una pantalla de avance, y quedan en `Cache/`;
  - cuando el servidor cambia de mapa, el juego se reconecta y carga el siguiente;
  - **los servidores con el anti-trampas ACE (NPLoader) no se pueden jugar desde Android**: ACE
    necesita módulos nativos de Windows o Linux y desconecta al jugador. El launcher lo avisa.
- **Juegos.** Unreal Tournament (paquetes v432 o superior, probado con 436 y 451) y Unreal Gold (225–227).
  UT 400 (CD original de 1999) se reconoce por sus paquetes v68; sin probar todavía con datos 400 reales
  (ver [docs/v400.md](docs/v400.md)).
  Se pueden instalar los dos a la vez.
- **Importar datos.** Desde una carpeta o un ZIP con el selector de archivos de Android. También se
  puede copiar la carpeta del juego a `Android/data/org.ut99se.android/files/games`.
- **Render Vulkan 1.2** a unos 60 FPS en el emulador:
  - rotación de pantalla correcta;
  - la superficie Vulkan se recrea al volver a la app (Home y volver ya no la cierra).
- **Texturas.** Si la GPU no soporta texturas comprimidas BC1/BC2/BC3 (DXT, lo normal en Mali y Adreno)
  ni RGB de 24 bits, se convierten a RGBA8 en la CPU. Para probar esa conversión en una GPU que sí las
  soporta: `SURREAL_FORCE_TEXTURE_DECOMPRESS=1`.
- **Interfaz escalada.** Los menús UWindow se escalan automáticamente (2x a 1080p). Hay ajuste manual
  en el launcher: Auto, 1x, 2x, 3x, 4x.
- **Controles táctiles:**
  - stick virtual analógico para moverse y arrastre para mirar;
  - botones FIRE, ALT, JUMP, DUCK, NEXT (siguiente arma), CHAT, CON (consola) y MENU;
  - los botones se ubican sin tapar el HUD de UT ni de Unreal y respetan el notch;
  - en los menús, el toque funciona como mouse;
  - los controles se ocultan si se conecta un gamepad o un mouse externo.
- **Teclado en pantalla** para el chat (`say`), la consola de UWindow y los campos de texto de los
  menús.
- **Memoria estable en partidas largas.** Los actores destruidos (proyectiles, efectos, decals) se
  liberan cuando ya nadie los referencia, como en UE1. En un botmatch de DM-Deck16][ con 8 bots la
  memoria nativa pasa de ~760 MB a ~500 MB y deja de crecer (ver abajo).
- **La configuración se guarda mientras juegas.** Android suele cerrar la app sin un apagado limpio,
  así que los `.ini` ahora se escriben cada vez que el juego llama a `SaveConfig` (por ejemplo, al
  empezar una partida desde Practice Session), no solo al salir.
- **Botón Atrás de Android** = Escape: abre y cierra el menú del juego.
- **Gamepad** (SDL3), el mismo esquema en UT y Unreal Gold: stick izquierdo analógico para moverse,
  stick derecho para mirar, RT disparo, LT disparo alterno, A saltar, B agacharse, RB/LB cambiar de
  arma, Start menú y Select marcador. Se configura sin pisar tus cambios en `User.ini`, y la velocidad
  de la vista y la zona muerta se ajustan en el launcher. Detalles en [docs/controls.md](docs/controls.md).

## Errores conocidos y pendientes

- **Memoria en UT tras estabilizar.** Después de ~8 minutos queda un crecimiento residual de
  ~0.6 MB/min (cachés de mallas y sonidos que se llenan la primera vez que aparece cada modelo).
- **BC6H/BC7.** Estas texturas (usadas por algunos packs de alta resolución) no tienen conversión en
  la CPU: se ven blancas en GPUs sin soporte BC.

### Zonas negras en DM-Deck16][

Algunas caras de DM-Deck16][ (y de Unreal Gold) se ven completamente negras. Lo comparé con el UT 436
original (render por software) desde el mismo punto del mapa: **el original también las dibuja negras**.
Son superficies a las que no llega ninguna luz del mapa y cuya zona no tiene luz ambiente, así que no es
un error del port.

![UT original arriba, UT99 SE Android abajo, mismo punto de DM-Deck16][](docs/images/deck16-original-vs-android.jpg)

### Memoria: antes y después (DM-Deck16][, 8 bots, emulador)

| Memoria nativa | v0.3.1 | v0.3.2 |
|---|---|---|
| Minuto 1 | 761 MB | 501 MB |
| Minuto 10 | 824 MB | 525 MB |
| Minuto 12 | — | 526 MB |
| Crecimiento al final | ~6.4 MB/min | ~0.6 MB/min |

La memoria venía de dos lados:
- **Mallas.** Cada modelo animado se expande a todos sus frames por vértice. El motor además calculaba
  frames de mezcla que solo usa Deus Ex: ~40 MB extra por cada modelo de jugador de UT. Ya no se
  calculan para los demás juegos.
- **Actores destruidos.** El recolector de basura del motor está desactivado durante la partida, así
  que cada proyectil, casquillo o decal quedaba en memoria para siempre (~3 MB/min).

## Hoja de ruta

1. APK funcional validado con pruebas visuales y de ejecución (en curso).
2. Multijugador (en curso: servidores 436, 451 y 469 probados en red local).
3. Soporte de UT99 v400 (en curso: detección y red listas; falta probar con datos 400 reales).

## Instalar

1. Descarga el APK desde [Releases](https://github.com/Hiigaaran/ut99-se-android/releases) o desde los
   artefactos de [Actions](https://github.com/Hiigaaran/ut99-se-android/actions).
2. Instálalo. Requisitos:
   - Android 10 o superior;
   - procesador arm64-v8a o x86_64;
   - GPU con Vulkan 1.2.
3. En el launcher, toca **Importar carpeta** o **Importar ZIP** y elige la carpeta de tu instalación
   de UT99 o Unreal Gold. Debe incluir `System`, `Maps`, `Textures`, `Sounds` y `Music`.
4. Toca **Jugar**. Debajo del nombre de cada instalación, el launcher muestra la versión exacta
   (por ejemplo `UT 436` o `UT 451`) cuando reconoce el ejecutable.

Para jugar con UT 451, aplica el parche UTPG 451 a tu copia en el PC y después impórtala. Si copias
el parche encima de una instalación que ya está en el teléfono, reemplaza los archivos de `System`.
Los nombres del parche vienen en minúsculas (`core.u`, `engine.u`). La memoria compartida de Android
no distingue mayúsculas, así que reemplazan a `Core.u` y `Engine.u`.

## Compilar

Se necesita lo siguiente:
- JDK 21;
- Android SDK con platform 36;
- NDK `29.0.14206865`;
- CMake `3.31.6`.

```sh
./gradlew assembleDebug
# APK: app/build/outputs/apk/debug/app-debug.apk
```

El motor (`engine/`) y SDL3 (`third_party/SDL3/`) están incluidos en el repositorio, así que no hay
submódulos que descargar.

### Releases

[GitHub Actions](.github/workflows/android.yml) compila el APK en cada push y en cada pull request.
Para publicar una versión, sube un tag con la versión del `app/build.gradle`:

```sh
git tag v0.4.2
git push origin v0.4.2
```

El workflow crea el release y adjunta `ut99se-0.4.2.apk`.

> El APK se firma con `keystore/ut99se-debug.keystore`. Esa llave es pública y sirve **solo para
> builds de desarrollo**: permite instalar una versión encima de otra, pero cualquiera puede firmar con
> ella. Antes de una distribución pública (por ejemplo, en una tienda) hay que cambiarla por una llave
> privada guardada como secreto del repositorio.

## Estructura

| Carpeta | Contenido |
|---|---|
| `app/` | App Android: launcher, importador, actividad del juego (SDLActivity) y controles táctiles |
| `engine/` | SurrealEngine modificado para Android. [`engine/UPSTREAM.md`](engine/UPSTREAM.md) lista el commit base y los cambios |
| `third_party/SDL3/` | SDL 3.4.22 sin modificar (sin su `android-project`: la app trae su propia copia de las clases Java de SDL) |
| `patches/engine/` | Los cambios al motor como parches `git format-patch` sobre upstream |
| `docs/images/` | Capturas |
| `keystore/` | Llave de firma de desarrollo |

## Créditos

- **[SurrealEngine](https://github.com/dpjudas/SurrealEngine)** de Magnus Norddahl (dpjudas), Lupert
  Everett y colaboradores. Es el motor que corre los juegos; este proyecto es un port a Android de su
  código.
  - Los cambios para Android se hicieron con ayuda de IA. Por eso, siguiendo la regla
    "No AI Code" de SurrealEngine, viven solo en este fork y no se envían como pull request al
    proyecto original.
  - Los detalles están en [`engine/UPSTREAM.md`](engine/UPSTREAM.md).
- **[UT99-Android](https://github.com/Andiweli/UT99-Android)** de Andiweli, port de UT99 a Android. Se
  usó como referencia y guía para este proyecto: launcher, importación de datos y controles táctiles.
  Los gráficos de los controles de este repositorio son propios y no vienen de ese proyecto.
- **[SDL](https://github.com/libsdl-org/SDL)** (zlib), **[OpenAL Soft](https://github.com/kcat/openal-soft)**
  (LGPL) y las demás bibliotecas incluidas en `engine/Thirdparty`, cada una con su licencia (ver
  `engine/LICENSE.md`).
- Unreal, Unreal Tournament y Unreal Gold son marcas de Epic Games. Este proyecto no está afiliado a
  Epic Games ni a Digital Extremes y no distribuye contenido de los juegos.

## Licencia

- El código propio de este repositorio (la app Android en `app/` y los scripts de build) está bajo la
  licencia [Apache 2.0](LICENSE).
- `engine/` mantiene la licencia de SurrealEngine ([`engine/LICENSE.md`](engine/LICENSE.md)), con las
  licencias de sus bibliotecas.
- `third_party/SDL3/` mantiene la licencia zlib de SDL.
