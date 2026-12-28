# Guía de instalación

[In English](install.md)

## 1. El servidor

Copia este repositorio en el computador que queda encendido:

```sh
git clone https://github.com/agarat/dusksync && cd dusksync
```

Indica la zona horaria que usan tus consolas. La Switch guarda su partida en UTC y las demás en hora local, y el servidor la convierte.

**Con Docker**

```sh
mkdir data                      # debe pertenecer al usuario 1000
docker compose run --rm dusksync init --timezone America/Santiago --language es
docker compose up -d
```

**Sin Docker**, en Linux con Python 3.11 o posterior:

```sh
export PYTHONPATH=server
python3 -m dusksync init --timezone America/Santiago --language es
python3 -m dusksync serve
```

Para que arranque con el computador, copia `server/dusksync@.service` a `/etc/systemd/system/` y ejecuta `sudo systemctl enable --now dusksync@$USER`. Supone que el repositorio está en `~/dusksync`.

Si tu disco es europeo, agrega `--region EUR` a `init`. El comando muestra una sola vez la clave de la página web: anótala. La página está en `http://SERVIDOR:8090`, usuario `admin`.

Todo lo demás está en `config.toml`, con un comentario en cada opción.

### Agregar una consola

Ejecuta esto una vez por consola, con la dirección de tu servidor:

```sh
python3 -m dusksync add "sala" --type wii --server http://192.168.1.50:8090 --out sd/wii
```

`--type` es `wii`, `3ds` o `switch`. Con Docker, empieza con `docker compose run --rm dusksync add` y usa `--out sd/wii`; los archivos aparecen en `data/sd/wii`.

Crea `config.ini`, con la clave de la consola, ya dentro de su carpeta. Copia el contenido de `sd/wii` en la raíz de la tarjeta SD. Si pierdes una consola, `python3 -m dusksync remove "sala"` anula su clave.

### Fuera de casa

Dentro de tu red bastan `http://` y la dirección IP del servidor. Las consolas rechazan `http://` hacia cualquier otra dirección, porque la clave viajaría a la vista.

Para sincronizar desde cualquier parte, dale al servidor una dirección HTTPS con un proxy como Caddy o un túnel como Cloudflare Tunnel, y úsala en `--server`. Publica solo las rutas que empiezan con `/sync/`: la página web puede quedarse en casa.

Si tu certificado viene de una autoridad privada, ponla como `ca.pem` junto a `config.ini` en la Wii o la 3DS. La Switch no tiene esta opción.

## 2. Las consolas

Descarga el zip de cada consola desde la [página de versiones](https://github.com/agarat/dusksync/releases), o [compílalas](#compilar-las-apps). Descomprímelo en la raíz de la tarjeta SD, junto con el `config.ini` del paso anterior.

### Wii

Necesitas el Homebrew Channel, Nintendont en `apps/Nintendont` y la memory card virtual del juego, que existe después de guardar una vez. Sirve una tarjeta SD o un disco USB, siempre que todo esté en el mismo.

Abre **Dusksync** desde el Homebrew Channel. Después de sincronizar, presiona A para jugar. Al terminar, ábrelo de nuevo para subir tu avance.

**Con el canal de Dusksync, eso es automático:** abre el canal y, al salir del juego (R + Z + B + cruceta abajo en Nintendont), vuelves a Dusksync, que sube la partida. Espera unos segundos entre guardar y salir. Compílalo con `COMMON_KEY=key.bin CERTS=cert.sys consoles/build.sh ...`, con la clave común y `/sys/cert.sys` del respaldo de tu propia Wii, e instala `dusksync-channel.wad` con un administrador de WAD. Deja la app en la tarjeta SD: el canal la abre desde ahí. Como con cualquier canal, ten antes un respaldo de la NAND.

- Si el último juego abierto en Nintendont fue Twilight Princess, parte directamente. Si no, aparece su menú; elige el juego ahí.
- Sirven tarjetas de hasta 8 MB (1019 bloques), incluso una compartida por varios juegos. Solo cambia la partida de este juego.
- Si tu tarjeta tiene otro nombre, agrega `save = sd:/saves/nombre.raw` a `config.ini`.

### New 3DS y New 2DS XL

Instala `cias/dusksync.cia` con FBI. La primera vez que abre el juego, la app instala en la memoria interna un programa pequeño que sube tu avance mientras juegas; no aparece en el menú HOME.

Para actualizar, instala el `dusksync.cia` nuevo sobre el anterior; la app reemplaza el otro programa por su cuenta. Si el ícono no cambia, reinicia la consola.

Abre el juego desde **Dusksync**, no desde su propio icono. Después de cada guardado, la luz de notificaciones muestra cómo va la subida:

| Luz | Qué significa |
| --- | --- |
| Pulsa en azul | Vio tu partida y la está subiendo. Puede tardar hasta 10 segundos en empezar, y dura unos 7 más |
| Verde fijo por 5 segundos | Tu avance está en el servidor: puedes seguir en otra consola |
| Tres destellos rojos largos | No pudo subirla. La partida está a salvo en esta consola, y reintenta cada minuto. Se pone verde cuando lo logra |

Para saber por qué salió rojo, abre Dusksync de nuevo o lee el último resultado en `3ds/dusksync/background.txt`, en la tarjeta SD.

Con `open_game = no` en `config.ini`, espera a que presiones A. El juego no funciona en la 3DS antigua.

### Switch

El mod va en `switch/dusklight/mods/`. Abre el juego: el resultado aparece como aviso, y el menú de mods tiene un botón **Sincronizar ahora**. Si usas el Cloud Save propio de la edición, apágalo, para que solo uno de los dos reemplace tu partida.

Los avisos siguen `language` en `config.ini`: `en` o `es`. Aquí `auto` es inglés.

## Si algo sale mal

| Mensaje | Qué hacer |
| --- | --- |
| Esta partida y la del servidor cambiaron por separado | Abre la página del servidor, compáralas y elige una. Luego sincroniza otra vez |
| El servidor no acepta la clave | Copia de nuevo el `config.ini` de esa consola |
| La partida es de otra región | Todas las consolas y `config.toml` deben tener la misma región |
| El servidor no responde | Revisa que esté encendido y que `server` en `config.ini` sea su dirección |
| config.ini tiene un error en la línea N | Corrige esa línea. Los comentarios empiezan con `;` |

Para volver a una partida anterior, elígela en el historial de la página del servidor. Las partidas que cada consola reemplazó están junto a su `config.ini`, desde `backup-1`, la más reciente, hasta `backup-5`.

## Compilar las apps

Con Docker y una copia de la [edición de Dusklight](https://github.com/Alexgg1014/The-Legend-of-Zelda-Twilight-Princess-Alek-s-Ultimate-NX-Edition), versión 1.3.0:

```sh
consoles/build.sh 1.0.0 ../dusklight-edition    # resultado en dist/
```

Pruebas: `PYTHONPATH=server:tests python3 -m unittest discover tests` y `consoles/switch/test.sh ../dusklight-edition`.
