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
RESPONSE = int32( rotl32(C, 16) XOR (C * 0xED mod 2^32) XOR 0x93FE92CE )
```

Esta fórmula coincide con los 18 pares, incluidos los de las sesiones reales.
`NetClientConnection::ChallengeResponse` la implementa.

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
- Índices observados en la clase del jugador (`TMale2`, 206 registros): `ServerMove` = 102,
  `SetProgressMessage` = 157.
- En `ServerMove`, el `TimeStamp` es un float que va justo después del índice y su bit de
  presencia.
- Hay que corregir la tabla de replicación (`Net/Replication.*`): todavía no da esos números. La
  distancia entre los dos campos coincide, pero con el orden invertido dentro de `PlayerPawn`.
  Falta deducir el orden exacto entre clases.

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

- El cambio de mapa del servidor llega como mensaje de control. El cliente descarga el mapa, vuelve
  a `WELCOME` y carga el siguiente.
- Los paquetes que faltan se piden por un canal de archivo. Por ahora solo se aceptan los que el
  servidor marca como descargables y se guardan en `System/../Cache`.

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
  mapa que indica el servidor. Después pone `NetMode = NM_Client` y manda `JOIN`.
- Prueba desde el emulador contra el servidor dedicado 436 del PC (`--es url 10.0.2.2:7777`):
  - conecta;
  - carga DM-Deck16][;
  - registra cada canal de actor con su clase correcta: `TMale1` (el jugador), `Mover0`,
    `RocketPack`, `ShockCore`, `UT_ShieldBelt`, etc.
- Todavía no se crean los actores replicados: el mapa corre su propia partida local. Ese es el
  siguiente paso, y para darlo falta la tabla de replicación correcta.
- Se corrigió un error de SurrealEngine: `Package::GetExportName` asignaba sobre una referencia y
  sobrescribía la tabla de exports.

## Pendientes conocidos

- Índice de replicación de propiedades y funciones en la red (ver "Llamadas replicadas").
- Cómo se codifican los valores: vectores, rotadores, referencias a objetos y bools.
- Diferencias de 451 y 469 en el handshake y en el formato.
