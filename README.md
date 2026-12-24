# UT99 SE Android

El objetivo de este proyecto es un APK para Android que pueda correr **todas las versiones posibles de
Unreal Tournament (UT99)** y **Unreal Gold**, y que siga creciendo con parches y mods. Usa una versión
modificada de [SurrealEngine](https://github.com/dpjudas/SurrealEngine), una reimplementación libre del
motor Unreal Engine 1, con render por Vulkan.

El APK **no incluye datos del juego**: cada persona importa los archivos de su propia copia de UT99 o
Unreal Gold.

> Estado: **1.0.0**. Se juega offline contra bots en Unreal Tournament (probado con 436 y 451) y Unreal Gold,
> y en red en servidores de UT 436, 451 y 469 (salvo los que usan el anti-trampas ACE). Probado en el
> emulador de Android Studio con un perfil parecido a un Samsung Galaxy S26 (2340×1080, Android 16,
> x86_64) y en un Galaxy S26 real (unos 72 FPS en DM-Deck16][ con 4 bots). Hay limitaciones conocidas
> (ver abajo).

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

## Novedades de v1.0.0

Primera versión estable. Reúne todo lo de las versiones 0.x (ver [CHANGELOG.md](CHANGELOG.md)):

- multijugador en servidores de UT 436, 451 y 469, con descargas, contraseñas, espectador y cambio
  de mapa;
- consola y chat con el teclado del teléfono;
- bots que se mueven, apuntan y recogen ítems casi como en el original (DM-Deck16][ y DM-Turbine
  medidos contra el UT de PC);
- daño de armas comparado con el original en 405 casos;
- controles táctiles y gamepad con el mismo esquema en UT y Unreal Gold.

**El APK se firma con una llave nueva.** Si tienes una versión 0.x, mira
[Actualizar desde una versión 0.x](#actualizar-desde-una-versión-0x).

## Qué funciona (v1.0.0)

- **Multijugador.** Servidores de UT 436, 451 y 469:
  - botón **Conectar** con dirección y nombre, **Buscar en LAN** o **Internet** (lista de los servidores
    maestros de la comunidad, con ping y filtro de versiones compatibles);
  - servidores con contraseña (se pide y se recuerda) y modo espectador;
  - los paquetes que falten se bajan del servidor, por su redirect HTTP (también `.uz`) o por la
    conexión, con una pantalla de avance, y quedan en `Cache/`;
  - cuando el servidor cambia de mapa, el juego se reconecta y carga el siguiente;
  - **los servidores con el anti-trampas ACE (NPLoader) no se pueden jugar desde Android**: ACE
    necesita módulos nativos de Windows o Linux y desconecta al jugador. El launcher lo avisa.
- **Juegos.**
  - Unreal Tournament: paquetes v432 o superior, probado offline con 436 y 451; con 469,
    en red.
  - Unreal Gold (225–227), solo offline.
  - UT 400 (CD original de 1999) se reconoce por sus paquetes v68; sin probar todavía con datos 400
    reales (ver [docs/v400.md](docs/v400.md)).
  - Se pueden instalar varios a la vez.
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

- **Servidores con ACE.** El anti-trampas ACE (NPLoader) necesita módulos nativos de Windows o Linux:
  esos servidores desconectan al jugador de Android. El launcher lo avisa. Desde la lista no se ve si
  un servidor usa ACE.
- **Unreal Gold en red.** Todavía no.
- **UT 400.** Se reconoce, pero falta probarlo con datos 400 reales.
- **Bots.** Se matan entre ellos algo menos que en el original y caen al ácido de DM-Deck16][ un poco
  más (ver [docs/damage-and-bots.md](docs/damage-and-bots.md)).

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

1. APK funcional validado con pruebas visuales y de ejecución: hecho (1.0.0).
2. Multijugador: hecho para UT 436, 451 y 469 (probado en red local y en un servidor público 451).
3. Soporte de UT99 v400: detección y red listas; falta probar con datos 400 reales.
4. Lo que salga del uso diario: los reportes van en
   [Issues](https://github.com/Hiigaaran/ut99-se-android/issues).

## Instalar

1. Descarga el APK desde [Releases](https://github.com/Hiigaaran/ut99-se-android/releases).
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

### Actualizar desde una versión 0.x

La 1.0.0 está firmada con otra llave que las 0.x, así que Android no la instala encima. Una sola vez:

1. Desinstala la versión 0.x. **No marques "conservar datos"**: con los datos guardados de la llave
   anterior, Android rechaza la instalación nueva.
2. Instala la 1.0.0.
3. Vuelve a importar tus juegos con **Importar carpeta** o **Importar ZIP**.

Desinstalar borra también las partidas guardadas y la configuración (`System/*.ini`) de cada juego.
Si quieres conservarlas, cópialas antes con un PC (`adb pull /sdcard/Android/data/org.ut99se.android/files/games`)
y vuelve a ponerlas después de importar.

Desde la 1.0.0, las versiones nuevas se instalan encima. Al desinstalar, Android ofrece conservar los
datos.

### Verificar el APK

Los releases desde la 1.0.0 se firman con este certificado (huella SHA-256):

```
09:D0:19:7C:4C:78:E6:ED:AF:D6:BD:D0:08:58:8B:6C:BA:08:A5:0E:D3:3F:6C:99:84:6D:CE:1D:04:11:36:4A
```

Para comprobarlo: `apksigner verify --print-certs ut99se-1.0.0.apk`.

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
git tag -a v1.0.0 -m "v1.0.0"
git push origin v1.0.0
```

El workflow crea el release y adjunta `ut99se-1.0.0.apk`. Los tags `v0.*` salen como pre-release.

> **Firma.** Los builds de tags (y los que se lanzan a mano en Actions) se firman con la llave privada
> del proyecto, que el workflow lee de los secretos del repositorio `RELEASE_KEYSTORE_BASE64`,
> `RELEASE_KEYSTORE_PASSWORD`, `RELEASE_KEY_ALIAS` y `RELEASE_KEY_PASSWORD`. Los demás builds (cada
> push, los pull requests y los builds locales) usan `keystore/ut99se-debug.keystore`: esa llave es
> pública y sirve **solo para desarrollo**. Un APK de desarrollo no se instala encima de un release ni
> al revés.

## Estructura

| Carpeta | Contenido |
|---|---|
| `app/` | App Android: launcher, importador, actividad del juego (SDLActivity) y controles táctiles |
| `engine/` | SurrealEngine modificado para Android. [`engine/UPSTREAM.md`](engine/UPSTREAM.md) lista el commit base y los cambios |
| `third_party/SDL3/` | SDL 3.4.22 sin modificar (sin su `android-project`: la app trae su propia copia de las clases Java de SDL) |
| `tools/` | Herramientas de prueba: mutators de comparación con el UT original (`dtest`) y de red (`net`) |
| `patches/engine/` | Los cambios al motor como parches `git format-patch` sobre upstream |
| `docs/images/` | Capturas |
| `keystore/` | Llave de firma de desarrollo (los releases usan una llave privada) |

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
