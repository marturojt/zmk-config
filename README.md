# Corne inalámbrico · Totoro Edition

**v1.1.0-rc.2** · Candidato para pruebas. [Versión estable v1.0.0](https://github.com/marturojt/zmk-config/releases/tag/v1.0.0).

![Mapa de teclas del Corne para Mac y Windows](docs/Corne-ZMK.svg)

[Ampliar el mapa](docs/Corne-ZMK.svg) · [Descargas de firmware](../../actions/workflows/build.yml) · [Mapa SVG y PNG](../../actions/workflows/map.yml)

## Prueba de Bluetooth en Windows

En ambas mitades la RC2 sube la potencia de transmisión de 0 a +8 dBm y desactiva el modo PHY de 2 Mbps. Los tiempos y el mapa se conservan. Prueba con el mismo adaptador, puerto, ubicación y perfil 1, sin cable. Si se repiten letras, anota la tecla, la mitad y si ocurrió después de una pausa. Al cambiar dos parámetros juntos, una mejora por sí sola no identifica cuál influyó.

Para comparar, reinstala los dos UF2 de la [RC1](https://github.com/marturojt/zmk-config/actions/runs/52918062260/artifacts/18311110793) mientras esté disponible el artefacto. El [código de la RC1](https://github.com/marturojt/zmk-config/tree/ec175cef21f954e86f5b5e33195744b96f4f3299) permanece en el historial.

## Instalación del candidato

Descarga el artefacto **firmware** de la ejecución de esta rama. Descomprime y actualiza ambas mitades, una por una. Conecta por USB de datos, pulsa RESET dos veces y copia a NICENANO el UF2 cuyo nombre incluya la mitad correspondiente. Espera al reinicio antes de desconectar. No borres vínculos Bluetooth para instalar.

| Mitad | Identificación | Cambios |
|---|---|---|
| Izquierda | corne_left / corne_status | Perfiles, atajos, protección y panel |
| Derecha | corne_right / totoro_view | Rotación de retratos |

Para volver a la versión estable, flashea los dos UF2 de la [v1.0.0](https://github.com/marturojt/zmk-config/releases/tag/v1.0.0).

## Atajos

Mantén espacio izquierdo para NAV, espacio derecho para SYM y Esc o el pulgar derecho exterior para ADJ.

| Teclas | Mac | Windows |
|---|---|---|
| NAV + A / S | Option + ← / → | Ctrl + ← / → |
| NAV + D | Option + Retroceso | Ctrl + Retroceso |
| NAV + F / G | Ctrl + ← / → | Ctrl + Win + ← / → |
| NAV + B | Cmd + Retroceso | Shift + Supr |
| ADJ + R | Ctrl + Cmd + Shift + 4 | Win + Shift + S |
| ADJ + T | Ctrl + Cmd + Q | Win + L |
| ADJ + Z / X / C | Bajar, subir, silenciar | Bajar, subir, silenciar |
| ADJ + comilla | Caps Word | Caps Word |

**Cuidado con NAV + B**. El Explorador de Windows elimina la selección sin pasar por la papelera. Los atajos dependen de las preferencias de cada aplicación y del idioma del sistema.

## Perfiles y pantallas

ADJ + A / S / D / F / G selecciona los perfiles 0 a 4. El 1 usa WIN y los demás MAC. La distribución sigue el perfil guardado, incluso cuando la salida es USB. Esto no detecta el sistema operativo de la computadora.

**ADJ + Tab elimina el vínculo activo al completar cinco segundos.** Mantén ADJ antes de pulsar Tab. El primer segundo es silencioso. Después verás perfil, distribución y 4, 3, 2, 1. Suelta cualquiera para cancelar. Las demás pulsaciones quedan bloqueadas hasta soltar Tab. Un perfil vacío no arma el borrado.

La izquierda muestra L/R, conexión, perfil, distribución, WPM, capas y modificadores físicos. Un porcentaje menor del 20 % se resalta. Un nivel cero o sin datos se muestra como -- porque el enlace derecho también informa cero al desconectarse. SFT significa Shift. CAPS depende del informe de la computadora y WORD del estado interno de ZMK.

La derecha elige una pose al inicio y pasa a la siguiente cada 60 segundos mientras permanece despierta, incluido el reposo ligero con pantalla visible. La suspensión profunda detiene la rotación.

## Prueba física antes de integrar

- [ ] Selecciona BT 1, espera unos segundos, reinicia la izquierda y comprueba WIN. Repite con BT 0 y MAC.
- [ ] En un texto de prueba, verifica NAV + A, S y D. Prueba Shift para seleccionar y comprueba Enter, Tab y espacios.
- [ ] Haz una captura con ADJ + R y pégala. Guarda tu trabajo antes de probar ADJ + T.
- [ ] Comprueba ambas baterías, los modificadores, CAPS, WORD y el cambio de capa. Apaga y enciende la derecha para verificar la reconexión.
- [ ] Comprueba tres cambios de Totoro en tres minutos sin suspensión profunda.
- [ ] Solo con un perfil de prueba emparejado que puedas perder, suelta Tab a los dos segundos. Repite soltando ADJ primero. Comprueba que el dispositivo sigue conectado. Evita llegar a cinco segundos en un perfil que desees conservar.

## Mantenimiento

ZMK y la compilación reutilizable están fijados a [603bc3c](https://github.com/zmkfirmware/zmk/commit/603bc3c75759ae59ead26d7e772f91157833a2e8). Los tiempos de pulsación, el antirrebote y la preferencia de salida siguen sin cambios.

- El flujo de firmware ejecuta la prueba de protección y compila ambas mitades para cambios de configuración, código y pruebas.
- El flujo de mapas genera SVG y PNG para cambios del keymap, retratos o generador. En main sincroniza los diagramas si han cambiado. Los cambios documentales por sí solos no disparan ninguno.
- Para regenerar localmente usa `node tools/map.mjs` y `rsvg-convert docs/Corne-ZMK.svg -o docs/Corne-ZMK.png`. Si se agregan capas, revisa también los índices del panel y del generador.
