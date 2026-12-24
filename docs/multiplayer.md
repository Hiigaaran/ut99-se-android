# Multijugador: diseño y protocolo observado

Objetivo: que UT99 SE Android pueda entrar a **servidores UT99 reales** (versiones 436, 451 y 469)
hablando el mismo protocolo de red de Unreal Engine 1 que usa el cliente original.

Primer hito: el cliente se conecta al servidor dedicado UT 436, carga el mapa y ve moverse a los
otros jugadores y bots.

## Regla de origen del código

El repositorio es público (Apache-2.0). Todo el código de red se escribe desde cero en
`engine/SurrealEngine`.

- **No se copia ni se usa como base** el código de red de `third_party/ut99dc` del port de Andiweli
  (`UnConn`, `UnChan`, `UnNetDrv`, `TcpNetDriver`). Es código fuente de Epic sin licencia.
- Las fuentes válidas son:
  - lo que se observa en la red, con capturas propias entre un cliente y un servidor UT originales;
  - el UnrealScript público de los paquetes `.u` (bloques `replication`, `Role`/`RemoteRole`,
    `NetMode`, `ServerTravel`, etc.);
  - documentación pública.

## Banco de pruebas

Todo corre en el PC, con el UT 436 de Steam. Las herramientas están en `tools/net`.

1. **Servidor dedicado.**
   - Se lanza `ucc server DM-Deck16][?game=Botpack.DeathMatchPlus` con un `.ini` y un `User.ini`
     propios en una carpeta temporal. La configuración del UT instalado no se toca.
   - En ese `.ini` se quitan las líneas `UdpServerUplink`, para no anunciarse en los servidores
     maestros.
   - `ucc` analiza mal su línea de comandos cuando la ruta tiene espacios
     (`Program Files (x86)`). Se lanza desde un *junction* sin espacios que apunta a la carpeta
     de UT.
2. **Proxy UDP** (`tools/net/udpproxy.py 7790 7777 captura.txt`).
   - Escucha en 7790, reenvía al servidor en 7777 y guarda cada datagrama con su sentido y su hora.
   - El cliente original se conecta a `127.0.0.1:7790`.
   - No hace falta Wireshark.
3. **Decodificador** (`tools/net/netdecode.py captura.txt N`): muestra paquetes, acks y bunches
   con su canal, tipo, secuencia y el texto que contienen.
4. **Prueba de ida y vuelta** (`tools/net/NetPacketTest.cpp`).
   - Pasa cada datagrama de una captura por el lector y el escritor de paquetes del motor.
   - Se compila con el NDK para x86_64 y corre en el emulador (`adb shell`).
   - Resultado: los 3331 datagramas de la captura de 78 s se leen y se reescriben sin errores.
   - `tools/net/ut436-join-sample.txt` tiene los primeros 60 datagramas de esa captura.

## Protocolo observado (UT 436 contra UT 436)

### Datagramas

Todo va por UDP. Cada datagrama es un flujo de bits: el bit menos significativo de cada byte va
primero. Después del último dato hay un bit en 1 que marca el final; los bits que siguen dentro
de ese último byte son 0.

```
paquete := PacketId:Int(16384) { elemento } 1
elemento := 1 AckPacketId:Int(16384)          (ack de un paquete recibido)
          | 0 bunch
bunch   := bControl [bOpen bClose si bControl] bReliable ChIndex:Int(1023)
           [ChSequence:Int(1024) si bReliable]
           [ChType:Int(8) si bReliable o bOpen]
           DataBits:Int(4096) Datos
```

- **`Int(max)`** es un entero de longitud variable. Se escriben bits desde el más bajo, y la
  escritura se corta cuando un bit más ya no podría dejar el valor por debajo de `max`.
- **Acks y bunches** se mezclan en cualquier orden dentro del paquete.
- **El receptor confirma cada `PacketId` con un ack.** Los acks se mandan en el siguiente paquete
  que salga, aunque ese paquete no lleve datos.
- **Tipos de canal:**

  | Tipo | Canal   | Notas               |
  |------|---------|---------------------|
  | 1    | control | siempre el canal 0  |
  | 2    | actor   |                     |
  | 3    | archivo | descargas           |

- **Canales reliable** tienen una secuencia propia por canal (`ChSequence`), que empieza en 1.
  Los bunches no fiables (`bReliable=0`) no llevan secuencia; así viajan los movimientos.

### Textos dentro de los bunches

- Un texto se codifica así: largo como *compact index* (contando el 0 final), luego los
  caracteres y luego el 0.
- El *compact index* funciona así:
  - primer byte: bit 7 = signo, bit 6 = "sigue otro byte", bits 0-5 = valor;
  - bytes siguientes: bit 7 = "sigue", bits 0-6 = valor.

### Conexión observada

Hay un intercambio de texto por el canal 0 y después empieza la replicación:

| Hora (s) | Sentido | Contenido |
|---|---|---|
| 4.341 | C→S | `HELLO REVISION=0 MINVER=400 VER=436` (abre el canal 0) |
| 4.352 | S→C | `CHALLENGE VER=436 CHALLENGE=1639532547 STATS=1` |
| 4.687 | C→S | `NETSPEED 2600` y `LOGIN RESPONSE=-1552262736 URL=:7790/Index.unr?Name=Player?Class=Botpack.TMale2?team=255?skin=...?Checksum=NoChecksum` |
| 4.721 | S→C | Ocho paquetes con una línea `USES GUID=... PKG=... FLAGS=... SIZE=... GEN=... FNAME=...` por cada paquete que usa el servidor: el mapa, texturas, `Engine`, `Core`, `Botpack`, skins, etc. |
| 4.722 | S→C | `WELCOME LEVEL=DM-Deck16][ LONE=0` |
| 4.806 | C→S | Acks de todo lo anterior y `JOIN` |
| 4.851 | S→C | Se abre el canal 1 (actor): es el `PlayerPawn` propio del cliente. |
| desde 4.9 | C→S | Un bunch no fiable de 123 bits por el canal 1, unas 40 veces por segundo. Es la llamada replicada `ServerMove`. |
| hasta 78 | S→C | Unos 5,6 paquetes por segundo, limitados por `NETSPEED 2600`. Se abren 78 canales de actor: bots, armas, objetos y `PlayerReplicationInfo`. |

### Respuesta al CHALLENGE

El servidor rechaza un `LOGIN` con la respuesta equivocada (`FAILURE CHALLENGE`). La fórmula se
dedujo como caja negra, a partir de 18 pares. Los pares salieron de dos fuentes:

- sesiones reales entre el cliente y el servidor originales;
- `tools/net/fakesrv.py`, un servidor falso que le manda al cliente original desafíos elegidos
  (1, 2, 4, 8, ..., 2^24) y anota lo que contesta.

```
RESPONSE = int32( (C << 16) XOR (C >> 16) XOR (C * 0xED mod 2^32) XOR 0x93FE92CE )
```

`C` es un entero de 32 bits con signo y `>>` extiende el signo. Con un `C` positivo, los dos
primeros términos equivalen a rotar `C` 16 bits. Esta fórmula coincide con los 18 pares, incluidos
los de las sesiones reales. `NetClientConnection::ChallengeResponse` la implementa.

Los servidores 436 mandan desafíos positivos. Los 469 los mandan en todo el rango de 32 bits,
también negativos. Con la primera versión de la fórmula (una rotación sin signo) fallaba más o
menos una de cada tres conexiones a un servidor 469. El cliente original contestó a cuatro
desafíos negativos elegidos (-1, -65536, -2^31 y -1007864651): la mitad alta sale invertida
respecto de la rotación. Eso corresponde al desplazamiento con signo y XOR de arriba. Con esta
fórmula, 16 conexiones seguidas a un servidor 469e entraron todas, ocho de ellas con desafío
negativo.

Después del `LOGIN` el servidor también manda `DLMGR CLASS=Engine.ChannelDownload PARAMS=Enabled
COMPRESSION=0`, que indica cómo se hacen las descargas.

### Mapa de paquetes y apertura de canales de actor

- El índice de un objeto recorre los paquetes de `USES` en el orden en que llegan. Cada paquete
  aporta los exports que tenía en la generación anunciada (`GEN`). Ese número sale de la tabla de
  generaciones de la cabecera del archivo, no del total actual de exports.
- En DM-Deck16][ hay 32 paquetes y 35280 objetos.
- El primer bunch de un canal de actor empieza con un bit en 0 y después `Int(objetos)`:
  - para un actor creado en el servidor es su **clase** (`Botpack.TMale1`, `Botpack.ShockCore`, ...);
  - para un actor del mapa es **el actor mismo** (`DM-Deck16][.Mover0`).

### Llamadas replicadas (RPC)

```
RPC := Índice:Int(registros de la clase)
       { por parámetro: bool → 1 bit; otro → 1 bit "presente" [valor] }
```

- Un parámetro ausente vale cero, o el valor por defecto si es `optional`.
- `int` y `float` ocupan 32 bits. Un `string` va como texto.
- En `ServerMove`, el `TimeStamp` es un float que va justo después del índice y su bit de
  presencia.

### Orden de los registros de replicación

Se dedujo con un actor de prueba propio (`tools/net/NetProbe`, UnrealScript escrito para esto),
cambiando una propiedad cada 1,5 s y mirando qué índice llegaba:

- Se recorre la jerarquía desde `Actor` hasta la clase concreta.
- Cada clase añade sus propiedades replicadas y sus funciones replicadas nuevas (una función que
  sobrescribe a otra conserva el registro del padre), ordenadas por su índice en la tabla de
  exports del paquete.
- Un array estático es un solo registro; el elemento va en un byte después del índice.
- `Actor` da 63 registros y `TMale2` da 199. Con eso, `ServerMove` = 102 y `SetProgressMessage`
  = 157, como en la captura.
- El orden en que el servidor manda las propiedades dentro de un bunch no importa.

### Codificación de valores

| Tipo | En el cable |
|---|---|
| bool | 1 bit |
| byte | 8 bits; un byte con `enum` usa ceil(log2(valores)) bits (Role 3, Physics 4) |
| int, float | 32 bits |
| string | longitud compacta (con el 0 final) y los bytes |
| name | `Int(nombres)` sobre las tablas de nombres de los paquetes, en orden |
| objeto | 1 bit: 1 → `Int(1023)` canal de actor (0 = None); 0 → `Int(objetos)` del mapa de paquetes |
| vector | `Int(16)` bits B, después 3 × `Int(2^(B+2))` menos `2^(B+1)` |
| rotator | por componente: 1 bit y, si está, un byte (el valor es byte << 8) |
| SimAnim (plane) | 4 × int16: frame×10000, rate×5000, tween×1000, last×10000 |

- Un actor creado en el servidor trae su posición como tres floats crudos antes de las
  propiedades.
- Con estas reglas, un decodificador de referencia en Python lee 503 de 503 bunches de actor de
  una sesión de 78 s con 0 bits sobrantes.

## Diseño por capas

1. **Socket UDP** (`Net/NetSocket.*`, hecho):
   - IPv4 no bloqueante para Windows, Linux y Android, más resolución de nombres;
   - ignora los `WSAECONNRESET`/`ECONNREFUSED` que provoca un ICMP "port unreachable".
2. **Flujo de bits** (`Net/BitStream.*`, hecho): `Int(max)`, bits, bytes, *compact index* y textos.
3. **Paquetes** (`Net/NetPacket.*`, hecho):
   - lectura y escritura de paquetes, acks y cabeceras de bunch, tal como se ven en la red;
   - probado con capturas reales.
4. **Conexión** (`NetConnection`, pendiente):
   - numera los paquetes salientes y manda los acks;
   - detecta pérdidas por los acks que faltan;
   - reenvía los bunches fiables que iban en un paquete perdido;
   - limita el envío según `NETSPEED`;
   - mantiene la conexión viva y aplica el tiempo de espera.
5. **Canales** (pendiente):
   - *Control*: la secuencia HELLO → CHALLENGE → LOGIN → USES → WELCOME → JOIN, más los mensajes
     de error o de cambio de mapa.
   - *Actor*: al abrirse llega la clase y el estado inicial. Después llegan cambios de
     propiedades y llamadas replicadas; el cierre destruye el actor.
   - *Archivo*: descarga de paquetes que faltan, guardados en `Cache`.
   - Los bunches fiables se entregan en orden: si llega uno adelantado, se guarda hasta que lleguen
     los anteriores.
6. **Mapa de paquetes**:
   - la lista `USES` dice qué paquetes y en qué orden usa el servidor;
   - las referencias a objetos en los bunches (clases, mallas, texturas, actores) se resuelven con
     esa lista;
   - se verifica la `GUID` contra los archivos locales.
7. **NetDriver del motor**:
   - en modo cliente reemplaza la carga local del mapa: se conecta, espera `WELCOME` y carga el mapa
     con `NetMode = NM_Client`;
   - el servidor crea los actores. Los actores del mapa que el servidor replica no se generan en
     local.

## Soporte en la VM

- **Tabla de replicación por clase** (`Net/Replication.*`, hecho):
  - recorre la jerarquía de la clase y junta las propiedades y funciones marcadas como replicadas
    (`CPF_Net`, `FUNC_Net`), cada una con la condición de su bloque `replication`;
  - una función que sobrescribe otra replicada usa el registro de la clase que la declaró primero;
  - las condiciones se evalúan con el intérprete de expresiones del motor, con el actor como `Self`;
    `Bytecode::FindExpression` encuentra la expresión en el desplazamiento que guarda cada campo.
  - Para revisarla en el emulador:
    `adb shell am start -n org.ut99se.android/.GameActivity ... --es netDebug "1,Botpack.ShockCore"`. El log
    (`NetRep ...`) lista cada campo replicado del jugador y cómo da su condición.
  - Con `TMale1` en DM-Deck16][ da 98 elementos de propiedad, 108 funciones y ninguna condición sin
    resolver.
  - Para lanzar el juego por adb, la actividad tiene que estar exportada en el manifiesto. Eso solo
    se cambia en builds locales; el manifiesto del repo la deja sin exportar.
- **Índice de replicación en la red** (pendiente):
  - En la captura, el primer `ServerMove` del cliente empieza con los bits `0 1 1 0 0 1 1 1`. Leídos
    como `Int(max)` dan 230.
  - La tabla actual le da a `ServerMove` el índice 173 de 206. El orden o el conjunto de campos que
    usa UT todavía no coincide.
  - Siguiente paso: deducirlo comparando más RPC conocidas (`ServerMove`, `ServerUpdateWeapons`,
    `ServerSetHandedness`) y propiedades de actores simples.
- **Roles:**
  - en el cliente, cada actor replicado se crea con `Role` y `RemoteRole` intercambiados respecto
    del servidor: el propio jugador queda `ROLE_AutonomousProxy` y el resto `ROLE_SimulatedProxy` o
    `ROLE_DumbProxy`;
  - el motor ya consulta `Role` en `Tick`, en los temporizadores y en la física. Hay que revisar
    cada caso para el modo cliente.
- **Funciones `simulated`:** en el cliente solo corren las funciones y estados `simulated` de los
  actores que no son autoridad. Hoy el motor no hace esa separación, porque siempre es autoridad.
- **Llamadas replicadas:**
  - si el bloque `replication` indica que una función se ejecuta en el otro lado (por ejemplo
    `ServerMove`, `ClientMessage`), llamarla en el cliente la serializa con sus parámetros por el
    canal del actor en lugar de ejecutarla;
  - las que llegan del servidor se ejecutan en local.

## Viaje entre mapas y descargas

- Cambio de mapa (observado con el cliente y el servidor 436): al terminar la partida, el
  `GameInfo.ProcessServerTravel` del servidor llama a `ClientTravel` en cada jugador con el mapa
  siguiente (por ejemplo `DM-Codex.unr`) y `TRAVEL_Relative`. Después el servidor carga ese mapa, lo
  que tarda unos segundos. El cliente original cierra la conexión y se vuelve a conectar al mismo
  servidor: `HELLO`, `CHALLENGE`, `LOGIN` y un `WELCOME` nuevo con el mapa siguiente.
- Nuestro cliente hace lo mismo (`Engine::JoinServer`). Si la conexión falla mientras el servidor
  todavía carga el mapa, lo intenta de nuevo cada 2 s, hasta cinco veces. Un `ClientTravel` a otra
  dirección se conecta a ese servidor. Uno a un mapa local, o la vuelta al menú, cierra la conexión
  y sale de la partida en red.
- Los paquetes que faltan se piden por un canal de archivo o por el redirect HTTP del servidor
  (ver "Descarga de paquetes"). Solo se aceptan los que el servidor marca como descargables y se
  guardan en la `CachePath` del juego (`Cache/` por defecto).

### Servidores 469 (observado con el cliente 436 contra un servidor 469e)

- El handshake es el mismo: el servidor 469 contesta `CHALLENGE VER=436` a un cliente 436.
- Los paquetes de serie de 469 tienen el mismo GUID que los de 436 pero más generaciones. En `USES`
  el servidor anuncia su `GEN` y a veces también `REALGEN`, por ejemplo
  `PKG=Engine ... GEN=66 REALGEN=68`.
- Si el archivo local tiene menos generaciones que el `GEN` anunciado, el cliente manda antes de
  `JOIN` un `HAVE GUID=<guid> GEN=<generaciones locales>` por cada uno. Ambos lados usan entonces la
  última generación local para contar objetos y nombres en el mapa de paquetes. Sin `HAVE`, el
  servidor usa sus conteos y todos los índices se desplazan.
- Contra DM-Deck16][ en 469e se mandan `HAVE` de Engine (17), Core (10), Fire (10), Botpack (14),
  UnrealShare (1), UnrealI (1), MultiMesh (8) y Relics (9).

### Descarga de paquetes (observado con el cliente 436)

- Antes de `WELCOME`, el servidor manda un `DLMGR` por cada forma de descarga que ofrece, en orden
  de preferencia:
  - `DLMGR CLASS=IpDrv.HTTPDownload PARAMS=http://host:puerto/ruta/ COMPRESSION=0` si tiene
    `RedirectToURL`;
  - `DLMGR CLASS=Engine.ChannelDownload PARAMS=Enabled COMPRESSION=0`.
- `FLAGS` de `USES`: el bit 1 marca el paquete como descargable.
- Canal de archivo: el cliente abre un canal propio (tipo 3, fiable, con `bOpen`) cuyo único dato
  es el GUID del paquete en 16 bytes (cuatro enteros de 32 bits en little endian, los mismos bytes
  que en la cabecera del archivo). El servidor responde por ese canal:
  - bunches fiables con los bytes del archivo tal cual, desde el principio;
  - el último bunch trae `bClose`.
- Redirect HTTP: el cliente hace `GET <PARAMS><FNAME>` (HTTP/1.0, `User-Agent: Unreal`,
  `Connection: close`). Con `COMPRESSION=1` (`UseCompression=True` en el servidor) pide
  `<PARAMS><FNAME>.uz` y lo descomprime. Si el HTTP falla, se pasa al canal.
- Mientras se conecta y descarga, el motor dibuja una pantalla negra con el servidor, el archivo y
  lo recibido (porcentaje cuando se sabe el tamaño).
- El cliente original guarda la descarga como `Cache/<GUID>.uxx` y agrega `<GUID>=<FNAME>` a
  `Cache/cache.ini`. Nosotros hacemos lo mismo.
- El GUID de un paquete está en la cabecera desde la versión 68 (offset 36). En versiones
  anteriores, como `Detail.utx` (61), es la última entrada de la tabla de herencia.

### Formato `.uz`

Se dedujo como caja negra, comprimiendo archivos con `ucc compress` de 436 y de 469 y comparando
entrada y salida. Los dos generan los mismos bytes. El archivo es:

1. `int32` 1234 (firma) y el nombre del archivo como cadena de Unreal (índice compacto con el largo,
   contando el 0 final, y los caracteres).
2. Lo demás es una cadena de cuatro etapas. Para descomprimir se deshacen en este orden:
   - **Huffman**: `int32` con la cantidad de bytes de salida y el árbol en preorden (bit 1 = nodo
     interno, seguido de sus hijos 0 y 1; bit 0 = hoja, seguida del byte en 8 bits). Después vienen
     los códigos. Los bits se leen desde el menos significativo de cada byte.
   - **Move-to-front**: lista inicial 0..255.
   - **Burrows-Wheeler** por bloques de hasta 256 KB. Cada bloque es `int32` largo `n`, `int32`
     (sin uso al descomprimir), `int32` posición del fin y `n + 1` bytes. El fin de bloque ordena
     después de cualquier byte. La inversa es la clásica: orden estable de la columna, se arranca
     en la posición del fin y se avanza `n` veces.
   - **Run-length**: después de 5 bytes iguales viene un byte con el largo total de la racha. Se
     agregan los que faltan y la cuenta vuelve a cero.
3. `Net/UzFile.cpp` lo implementa. Reproduce byte a byte `Engine.u` (1,2 MB, cuatro bloques) y
   otros cuatro archivos comprimidos con 436, y uno comprimido con 469.
4. **Firma 5678.** El redirect de un servidor público 451 tenía mapas con la firma 5678. `ucc compress`
   de 436, 451 y 469 no la genera, pero `ucc decompress` de 451 sí la lee (cinco etapas en vez de
   cuatro). Comparando con lo que da `ucc decompress`: es el mismo formato con una etapa más de
   run-length entre Huffman y move-to-front. Probado con un mapa de 5,1 MB, byte a byte.

### Navegador de servidores en la red local

Así lo hace el juego original (script público de `IpDrv.UdpBeacon` y `UBrowser.UBrowserLocalLink`,
y verificado contra los servidores 436 y 469):

- el cliente manda `REPORTQUERY` por broadcast a los puertos 8777 a 8786 (`ServerBeaconPort` + 0..9);
- cada servidor contesta desde su puerto de beacon con `ut <puerto de consulta>` (`BeaconProduct`);
  a `REPORT` contesta `ut <puerto del juego> <descripción>`;
- el puerto de consulta (`UdpServerQuery`, normalmente el del juego + 1) contesta `\info\` con
  `\hostname\...\hostport\...\mapname\...\numplayers\...\maxplayers\...\gamever\...\final\`.

El launcher (`LanBrowser.java`, botón **Buscar en LAN** del diálogo Conectar) hace lo mismo y
muestra nombre, mapa, tipo de juego, jugadores, ping y versión. El emulador de Android no reenvía
broadcasts a la computadora que lo corre: ahí también se pregunta directamente a `10.0.2.2`.

### Lista de servidores de Internet

El protocolo sale del script público `UBrowser.UBrowserGSpyLink` (cómo pide la lista el navegador
del juego) y de lo que se observó:

1. El cliente abre TCP al puerto 28900 del servidor maestro. El maestro manda
   `\basic\\secure\XXXXXX` (seis caracteres).
2. El cliente contesta `\gamename\ut\location\0\validate\<respuesta>\final\` y después
   `\list\\gamename\ut\final\`.
3. El maestro manda `\ip\a.b.c.d:puerto\ip\...\final\`. El puerto es el de consulta del servidor,
   no el del juego.

`validate` es nativo en el juego. Para conocerlo, un maestro falso local
(`tools/net/fakemaster.py`) le mandó al cliente original 436 ocho desafíos elegidos, y se anotaron
las respuestas (`tools/net/gsvalidate-pairs.txt`). La respuesta resulta ser:

- se prepara una permutación de 0..255 mezclada con la clave del juego (`Z5Nfb0` para `ut`), como
  en RC4;
- cada byte del desafío se combina con la permutación (los índices avanzan con el propio byte + 1)
  y se le hace XOR;
- el resultado va en base64.

`tools/net/gsvalidate.py` lo implementa y reproduce los ocho pares.

Los maestros que usa hoy la comunidad son los de la lista que trae UT 469 (333networks, OldUnreal,
etc.). Las pruebas fueron solo de lectura: lista y `\info\`. 333networks y OldUnreal devolvieron
unos 940 servidores cada uno (casi los mismos). Más de 700 contestaron `\info\`; la mayoría son
469, unos 30 son 451 y unos pocos 436.

En el launcher, `InternetBrowser.java` (botón **Internet** del diálogo Conectar):

- pide la lista a todos los maestros en paralelo y junta las direcciones;
- manda `\info\` a cada servidor y recibe en otro hilo, para medir bien el ping;
- muestra nombre, mapa, tipo de juego, jugadores, ping y versión, ordenados por ping;
- filtros: solo versiones compatibles (432 a 436, 451 y 469) y solo servidores con jugadores.

### Contraseña

Si el servidor tiene `GamePassword`, al `LOGIN` sin contraseña contesta
`FAILURE You need to enter a password to join this game.` y después `FAILCODE NEEDPW`. Con una
contraseña equivocada contesta `FAILCODE WRONGPW`. Son los mismos códigos con los que el
`UTConsole` original abre su ventana de contraseña. La contraseña va en la URL como
`?Password=...`.

En Android, el motor escribe el código y la dirección en el archivo `SURREAL_PASSWORD_FILE` y
termina. El launcher pide la contraseña (y avisa si la anterior era incorrecta), la guarda para ese
servidor y vuelve a entrar.

Para esto hubo que corregir un error de SurrealEngine: `UnrealURL` perdía la última opción de una
URL con más de una (`?Name=X?Password=Y` quedaba sin `Password`).

### Espectador

Se entra como espectador con `?OverrideClass=Botpack.CHSpectator`, la opción que lee el `Login` de
`DeathMatchPlus`. El servidor acepta hasta `MaxSpectators`. En el launcher es la casilla **Entrar
como espectador**. Probado en 436 y 469: el espectador recorre el mapa libre y ve a los jugadores.
Con **FIRE** pasa a seguir a cada jugador por turno (cámara detrás, "Now viewing from …", con su
vida y arma en el HUD) y, después del último, vuelve a la cámara libre.

`CHSpectator.Fire` solo actúa en el servidor, que lo llama desde `ServerMove` cuando el cliente
manda la marca de disparo, y esa marca sale de `bFire`. Faltaban dos cosas (parche 0035): `bFire` es
un `byte` en UT y el motor lo escribía como `bool`, así que nunca se ponía en 1; y un toque corto en
el teléfono soltaba el botón en el mismo cuadro en que se apretaba, antes de que el juego lo viera.
Ahora un botón apretado y soltado en el mismo cuadro queda apretado durante un tick.

## Plan de pruebas

1. Ida y vuelta de paquetes con capturas reales (hecho). Se repetirá con capturas de 451 y 469.
2. Handshake contra el servidor dedicado 436 del PC hasta recibir `WELCOME`, comparando con la
   captura del cliente original.
3. Mapa cargado en modo cliente y canales de actor abiertos: el propio jugador y los bots se ven en
   el log y en pantalla.
4. Movimiento del jugador (`ServerMove`) y de los bots, con capturas de pantalla en el emulador.
5. Juego offline sin cambios después de cada etapa: DM-Deck16][ y la intro de Unreal Gold en el
   AVD.

## Estado del cliente en el motor

- `Net/NetConnection.*`:
  - numera y confirma paquetes;
  - reenvía los bunches fiables sin ack después de 1 s;
  - entrega en orden los bunches fiables de cada canal;
  - maneja el canal de control: HELLO, CHALLENGE, LOGIN, USES, WELCOME y JOIN.
- Si la URL de arranque es una dirección (`1.2.3.4`, `host:7777` o `unreal://...`) en lugar de un
  mapa, `Engine::ConnectToServer` se conecta, espera `WELCOME`, arma el mapa de paquetes y carga el
  mapa que indica el servidor sin `GameInfo`, con `NetMode = NM_Client`. Solo quedan los actores
  `bStatic` o `bNoDelete` del mapa. Después manda `JOIN`.
- `Net/NetClientWorld.*`:
  - crea los actores que abre el servidor (Role `SimulatedProxy` o el `RemoteRole` de la clase);
  - aplica propiedades, incluidas Location, Rotation y SimAnim;
  - ejecuta las funciones que llegan del servidor (ClientSetMusic, ClientMessage, ...);
  - envía al servidor las funciones replicadas cuyo condicional dice que corren allá
    (`ServerMove` y las demás `Server...`), con el mismo formato.
- En el cliente, un actor que solo simula ejecuta los eventos y el código de estado marcados
  `simulated`, como en UE1.
- Nuestro jugador empieza en `PlayerRestartState`, que replica el servidor. Después el servidor
  corrige estado y posición con `ClientAdjustPosition`.
- `Player.CurrentNetSpeed` toma la velocidad pedida en `NETSPEED`: el script la usa para espaciar
  los `ServerMove`.
- Prueba desde el emulador contra un servidor dedicado 436 con 7 bots (`--es url 10.0.2.2:7800`):
  - el jugador camina, gira, recoge objetos y reaparece;
  - los bots se ven, se animan y se mueven; los mensajes de muerte y el marcador llegan del
    servidor.
- Las secuencias de un canal fiable siguen contando después de cerrarlo y reabrirlo con el mismo
  índice. Si el cliente las reinicia, el canal reabierto (por ejemplo, el arma al reaparecer) queda
  esperando un bunch que nunca llega.
- Un objeto puede apuntar a un canal que aún no se abrió (el `Owner` del arma, el `Weapon` del
  pawn). Esas referencias quedan pendientes y se completan cuando el canal se abre.
- En un actor que solo simula, una función replicada no `simulated` no se ejecuta en el cliente
  (por ejemplo, `Weapon.Fire` de los bots).
- Los pawns de los demás no tienen `Physics` en el cliente: solo llega `Velocity`. Entre
  actualizaciones se mueven con esa velocidad (`NetClientWorld::PredictSimulatedPawns`) y el
  servidor corrige la posición en la siguiente.
- Antes de `WELCOME` se resuelven los paquetes: el archivo local si su GUID coincide, si no la
  copia de `Cache/` y, si tampoco está, la descarga. Si un paquete falta y no se puede bajar, o
  la conexión falla, el motor vuelve al menú y muestra el motivo en pantalla.
- Launcher: el botón **Conectar** de una instalación de UT pide `IP:puerto` y un nombre, y lanza el
  juego con `--url=host:puerto?Name=...`. Recuerda ambos valores.
- Probado contra el servidor dedicado 436 con el mutador NetProbe (que el AVD no tiene): se baja
  por el redirect HTTP y, si el HTTP no responde, por el canal. La segunda vez se usa la caché.
- Probado también contra un servidor 469e (parche oficial de OldUnreal en una carpeta temporal):
  entrada, bots, armas, disparo, daño y descarga de NetProbe por el canal.
- Cambio de mapa durante la partida (`FragLimit=1`): cuatro mapas seguidos contra 436 y tres
  contra 469, sin volver al menú.
- Descarga de NetProbe como `.uz` por el redirect HTTP de un servidor 436 con `UseCompression=True`
  (servido lento a propósito para ver la pantalla de avance).
- **Buscar en LAN** encuentra los servidores 436 y 469 y entra al elegido.
- Armas: fuego primario y secundario, munición, impactos, daño, bajas y cambio de arma con NEXT.
- `--es netDebug` pone el log de canales, de las llamadas recibidas y un resumen cada 2 s.
  Se pueden agregar palabras, separadas por comas (solo para pruebas):
  - `face`: gira la vista hacia el pawn más cercano;
  - `track`: posición, velocidad y física del pawn más cercano en cada frame;
  - `anim`: cambios de animación del arma propia;
  - `props` y `refs`: cada propiedad recibida y cada referencia pendiente.
- Probado contra un servidor 451. Se usó el parche UTPG 451b (`UTPGPatch451b.zip`) aplicado a una
  copia aparte del UT 436, con `ucc server` local y sin anunciarse en los servidores maestros:
  entrada, bots, mensajes de muerte, disparo y descarga de NetProbe por el canal.
  - El parche 451 no cambia los GUID de los paquetes base (Core, Engine, IpDrv, Botpack, UBrowser,
    IpServer, UWeb, UTServerAdmin): son los mismos que en 436. Por eso un cliente 436 entra sin
    bajar nada. Por lo mismo, un cliente 451 debería entrar a servidores 436 (sin probar).
  - El ejecutable del parche (SHA1 `f3c6253b…`) ya estaba en la base de versiones de SurrealEngine,
    que lo reconoce como 451.
- Se corrigió un error de SurrealEngine: `Package::GetExportName` asignaba sobre una referencia y
  sobrescribía la tabla de exports.

## Prueba en un servidor público 451

Con permiso, desde el emulador y el UT 451, se entró a un solo servidor de la lista que reporta
versión 451, con un nombre genérico. Se encontró y arregló:

- La lista de Internet ocultaba los servidores 451 ("solo versiones compatibles" era 432 a 436 y
  469). 451 usa los mismos paquetes base que 436, así que ahora también cuenta.
- El mapa venía como `.uz` de firma 5678 (ver "Formato `.uz`").
- El mapa bajado al caché no se usaba: `PackageManager::LoadMap` solo miraba las carpetas de mapas.
  Ahora usa primero el archivo que la descarga registró.
- Los mods del servidor leen su propio `.ini` (`Nexgen.ini`, `BTRecords.ini`...), que el cliente no
  tiene. Un `.ini` que no existe ahora se lee vacío (valores por defecto), como en UE1.
- `NPLoader_v17` está ofuscado: sus objetos `ScriptText` traen una propiedad falsa que hace leer
  fuera del objeto. Ese texto es solo el código fuente de la clase; si no se puede leer, queda vacío.
- Cuando un objeto fallaba al cargar, los demás objetos pendientes quedaban en la cola y cada carga
  posterior (los movers del mapa, el `PlayerReplicationInfo` propio) chocaba con el siguiente y
  también fallaba. Ahora cada objeto falla solo.

Con eso el cliente baja todo (el mapa y unos 20 paquetes por el redirect), carga el mapa y el
jugador se mueve. Pero ese servidor usa **NPLoader con ACE** (anti-trampas): después de entrar busca
sus módulos nativos (`NPLoaderLL_v17.so`, `ACEv10e_C.dll`) y, como no están, desconecta al jugador
("Installation of new mods required"). Son bibliotecas nativas de Windows y Linux x86, que un cliente
Android no puede cargar: **los servidores con ACE no se pueden jugar desde Android.** Desde afuera no
se ve si un servidor usa ACE (`\rules\` no lista los mutators). Falta probar un servidor 451 sin ACE
(marcador, disparo y cambio de mapa).

Cuando el servidor usa NPLoader o ACE (paquetes `NPLoader*`, `ACEv*` o `IACE*` en su mapa de
paquetes) y desconecta al jugador o cierra el juego, el motor lo explica (parche 0036) y el
launcher muestra **Servidor no compatible**: "Este servidor usa el anti-trampas ACE…".

## Pendientes conocidos

- Servidores públicos: se probó uno 451 (CTF BunnyTrack con mods: Nexgen, BTPlusPlus, NPLoader).
  Ver "Prueba en un servidor público 451".
- Unreal Gold en red.
