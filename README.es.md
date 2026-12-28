<p align="center"><img src="art/logo.svg" width="400" alt="Dusksync"></p>

**Una sola partida de *Twilight Princess* en tu Wii, tu New 3DS y tu Switch.** Guarda en una consola y sigue en otra. Tu propio servidor conserva la partida y su historial.

**[Descargar](https://github.com/agarat/dusksync/releases)** · [Guía de instalación](docs/install.es.md) · [Read in English](README.md)

| Consola | Juego | Cómo sincroniza |
| --- | --- | --- |
| Wii | El disco de GameCube en [Nintendont](https://github.com/FIX94/Nintendont) | Abre Dusksync antes y después de jugar, o instala su canal para que vuelva solo. Sincroniza y abre el juego |
| New 3DS, New 2DS XL | Twilight Princess 3D | Abre Dusksync para jugar. Cada vez que guardas, sube solo y la luz de notificaciones se pone verde |
| Switch | Dusklight, Alek's Ultimate NX Edition | Solo, al abrir el juego y cada vez que guardas |

Todas las consolas deben usar la misma región, USA o EUR.

<p align="center"><img src="docs/images/wii.png" width="760" alt="La app de Wii mientras sincroniza, y con una partida nueva de la Switch"></p>
<p align="center"><img src="docs/images/3ds.png" width="560" alt="La app de 3DS, con sus dos pantallas"></p>
<p align="center"><img src="docs/images/server.png" width="640" alt="La página del servidor: la partida vigente, las consolas y el historial"></p>

## Tu avance está a salvo

- El servidor compara el contenido, no los relojes. Una partida vieja nunca reemplaza por accidente a una más nueva.
- Si juegas en dos consolas sin sincronizar, no se sobrescribe nada: eliges en la página del servidor.
- Cada consola guarda las últimas cinco partidas reemplazadas. El servidor guarda las últimas 500 versiones y un respaldo diario.
- Sin conexión puedes jugar igual, y se sincroniza después.

## Para empezar

1. [Prepara el servidor](docs/install.es.md#1-el-servidor) en una Raspberry Pi, un NAS o cualquier computador que quede encendido. Necesita Python 3.11 o Docker, y nada más.
2. [Copia una app en cada consola](docs/install.es.md#2-las-consolas).
3. Ábrela en la consola que tiene tu partida. Esa primera partida llegará a las demás.

Funciona dentro de tu red, o desde cualquier parte [con HTTPS](docs/install.es.md#fuera-de-casa).

> [!IMPORTANT]
> Esta es una versión beta. Copia tu partida a un computador antes de sincronizar por primera vez.

## Más

- [Guía de instalación](docs/install.es.md)
- [Cómo funciona, y el protocolo para otras apps](docs/protocol.md) (en inglés)
- [Cambios](CHANGELOG.md) (en inglés)

Este repositorio no contiene juegos, partidas ni archivos de Nintendo. Es un proyecto de fans, sin relación con Nintendo ni respaldo de su parte. Licencia MIT, salvo el canal de Wii (`consoles/wii-channel`, GPL 2); [trabajo de otras personas que utiliza](NOTICE.md).
