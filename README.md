<p align="center"><img src="logo.png" alt="Logo de Mio" width="220"></p>

# Mio

Mio es un menú de mods para **Geometry Dash 2.2091**. Sirve en Windows y en Linux, y no necesita Geode.

**Solo funciona con la copia original de Steam.** En copias piratas no se instala ni se activa.

> **Aviso:** RobTop Games no tiene nada que ver con este mod. Mio no está afiliado a RobTop Games ni cuenta con su aprobación o soporte. Geometry Dash pertenece a sus respectivos dueños.

## Índice

- [Qué trae](#qué-trae)
- [Instalar en Windows](#instalar-en-windows)
- [Instalar en Linux](#instalar-en-linux)
- [Cómo se usa](#cómo-se-usa)
- [Actualizaciones](#actualizaciones)
- [Quitar Mio](#quitar-mio)
- [Problemas comunes](#problemas-comunes)
- [Para programadores](#para-programadores)
- [Licencia](#licencia)

## Qué trae

### Para jugar y practicar

- No morir (noclip) y salto infinito.
- Cambiar la velocidad del juego.
- Avanzar cuadro por cuadro.
- Ver las zonas de choque (hitboxes) y el camino que va a seguir tu icono (trayectoria).
- Cambiar entre puntos de inicio (StartPos).
- Autoclic y clics dobles.
- Arreglos para el modo práctica.

### Desbloquear y saltarse límites

- Iconos, tiendas, bóvedas y sala del tesoro.
- Más letras al escribir y más puntos de control.
- Terminar un nivel al instante.

### Cambiar el aspecto

- Ocultar al jugador, partículas, brillos, efectos y ventanas.
- Estelas propias y colores arcoíris.
- Modo estructura, para ver solo el diseño del nivel.

### Para crear niveles

- Acercar y alejar más la cámara del editor.
- Ocultar la interfaz del editor y los disparadores.
- Copiar niveles.

### Repeticiones y video

- Grabar tus jugadas y volver a reproducirlas (el macro).
- Grabar video con audio.

### Sonido

- Sonidos al hacer clic.
- **Mis canciones:** pon tu propia música en un nivel.

### En pantalla y en el menú

- Textos en pantalla (etiquetas) con datos de tu partida, como intentos, porcentaje o FPS.
- Teclas propias y accesos directos.
- Límites de FPS y TPS.
- Temas de color, tres diseños de menú y fondo desenfocado.
- Todo en español latino.

## Instalar en Windows

1. Entra en **Releases** (a la derecha de esta página) y descarga `Mio.exe`.
2. Cierra Geometry Dash.
3. Abre `Mio.exe`. Encuentra tu juego de Steam y lo instala ahí.
4. Abre el juego y pulsa `Tab`.

Windows puede mostrar un aviso azul porque el programa no está firmado. Pulsa **Más información** y luego **Ejecutar de todas formas**.

Si ya usas Geode u otro mod parecido, el instalador te pregunta antes de reemplazarlo, porque los dos no pueden estar a la vez.

## Instalar en Linux

En Linux el juego corre con Proton, que viene con Steam.

1. En **Releases**, descarga `Mio-linux`.
2. Cierra Geometry Dash.
3. Abre una terminal en la carpeta de la descarga y escribe `bash Mio-linux`.
4. En Steam, haz clic derecho en Geometry Dash, entra en **Propiedades** y pega esto en **Parámetros de lanzamiento**:

```
WINEDLLOVERRIDES="xinput1_4=n,b" %command%
```

El paso 4 solo se hace una vez.

## Cómo se usa

- `Tab` abre y cierra el menú.
- Las opciones están agrupadas en ventanas. Puedes moverlas y minimizarlas.
- Marca una casilla para activar una opción y desmárcala para apagarla.
- Para grabar video necesitas `ffmpeg.exe` en la carpeta `Mio` del juego. En Linux también tiene que ser el de Windows.
- El icono de **Mis canciones** se activa en la ventana **Nivel** y aparece en la pantalla de cada nivel. Puedes poner tu propia imagen con **Cambiar icono**, dentro de Mis canciones.

**Consejo:** si usas trampas, activa **Safe Mode** para que no se guarde tu progreso ni se suban esos resultados.

## Actualizaciones

- **Windows:** al abrir el juego, Mio mira si hay una versión nueva. Si la hay, la descarga y la usas la próxima vez que abras el juego.
- **Linux:** vuelve a escribir `bash Mio-linux`.

Voy a seguir actualizando Mio cuando tenga fallos o cuando el juego cambie.

Si Geometry Dash se actualiza, Mio se apaga solo hasta que saque la versión nueva. Puede que tarde, pero la voy a hacer. Por favor no exijan la actualización, esperen.

## Quitar Mio

Borra `Mio.dll` y `XInput1_4.dll` de la carpeta del juego. Tus ajustes se quedan en la carpeta `Mio`; bórrala también si no los quieres.

## Problemas comunes

| Qué pasa | Qué hacer |
| --- | --- |
| El menú no aparece al pulsar `Tab` | Comprueba que `Mio.dll` y `XInput1_4.dll` estén en la carpeta del juego. En Linux, revisa el paso 4. |
| El instalador no encuentra el juego | Instálalo desde Steam, ábrelo una vez y vuelve a probar. |
| Sale un aviso de versión no compatible | El juego cambió. Espera la nueva versión de Mio. |
| No puedo grabar video | Pon `ffmpeg.exe` en la carpeta `Mio`. Si sigue fallando, elige el códec **H.264 (CPU)**. |

Si el problema sigue, [abre un Issue](https://github.com/4nime1234r/Mio/issues/new/choose), adjunta el archivo `mio.log` de la carpeta del juego y cuenta qué estabas haciendo. Ahí también puedes pedir funciones nuevas.

## Para programadores

### Compilar

Abre `Mio.sln` con Visual Studio 2022 y compila en `Release | x64`. El resultado queda en `salida\`.

La compilación copia los DLL a `D:\SteamLibrary\steamapps\common\Geometry Dash`. Cambia esa ruta en los proyectos si tu juego está en otro sitio.

### Cómo está hecho

| Parte | Qué hace |
| --- | --- |
| `src\cargador` | `XInput1_4.dll`: el juego lo abre al iniciar, carga `Mio.dll` y busca actualizaciones |
| `src\nucleo` | Arranque, ajustes, registro de errores y ganchos |
| `src\interfaz` | El menú, dibujado con OpenGL |
| `src\secciones` | Las opciones del mod |
| `src\macros` | Grabar y reproducir el macro |
| `src\instalador` | `Mio.exe` |
| `src\actualizador` | Descarga de versiones nuevas |
| `src\comun` | La comprobación de la copia de Steam |

Un gancho es la forma de meter código propio en una función del juego. Mio no está hecho con Geode ni sobre Geode: tiene su propio cargador y sus propios ganchos, y las funciones del juego las busqué con Ghidra.

### Publicar una versión

1. Sube el número en `src\instalador\version.hpp` y `src\instalador\instalador.rc`, y haz commit.
2. Crea una etiqueta con los cambios y súbela:

```
git tag -a v1.3.0 -m "Cambios de esta versión: ..."
git push origin main v1.3.0
```

La GitHub Action compila Mio y publica la release con `Mio.exe`, `Mio-linux`, `Mio.dll` y `XInput1_4.dll`. El mensaje de la etiqueta queda como nota de la versión.

## Licencia

Mio es gratis. Puedes hacer lo que quieras con él, **menos ganar dinero**. Los detalles están en [LICENSE.md](LICENSE.md).
