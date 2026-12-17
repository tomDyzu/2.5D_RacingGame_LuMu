# 🏎️ 【RacingGame】

**【RacingGame】** es un juego de carreras 2D desarrollado en C++. Hemos conservado la jugabilidad frenética y adictiva de los arcades de carreras. El jugador debe conducir su coche para lograr la vuelta más rápida, usando giros y frenadas precisos.

---

## Descripción del juego

- **Objetivo:** completar una vuelta al circuito en el menor tiempo posible, superar a los 4 mejores jugadores del ranking y batir el récord.
- **Controles:** el coche acelera solo. Usa `W` para activar el nitro, `S` para frenar, `A` y `D` para girar y `Espacio` para derrapar. Evita chocar con los muros de la pista, porque te hacen perder velocidad.

---

##  Interfaz y elementos en pantalla

| Zona | Contenido |
|------|-----------|
| Arriba, centro | Cronómetro de la vuelta (`TIME 0:00.000`) |
| Arriba, derecha | Clasificación en directo: los 4 mejores del ranking y tú, con el tiempo de cada uno y la diferencia en segundos |
| Abajo, izquierda | Barra de **NITRO**, velocidad en km/h, ángulo de giro (`Steer`) y avisos `BRAKE` / `DRIFT` |
| Centro de la pantalla | `PRESS SPACE TO START`, cuenta atrás `3, 2, 1` y `GO!` |
| Pantalla de resultados | Tiempo de la vuelta, clasificación final, récord personal y botones `RESTART` / `QUIT` |
| Ayuda (tecla `P`) | Cuadro con la lista de controles |

---

## Controles

### Controles de juego

| Tecla | Función |
|-------|---------|
| `Space` | Iniciar la carrera / Derrapar (mantener pulsada) |
| `W` o `↑` | Nitro (mantener pulsada) |
| `S` o `↓` | Frenar |
| `A` `D` o `←` `→` | Girar |
| `R` | Reiniciar la carrera |
| `P` | Mostrar / ocultar la ayuda de controles |
| `F1` | Depuración de físicas (debug) |

### Pantalla de resultados

| Tecla | Función |
|-------|---------|
| Letras / números | Escribir tu nombre (máximo 12 caracteres) |
| `Backspace` | Borrar la última letra |
| `Enter` | Guardar tu tiempo y compararlo con el récord anterior |
| `R` o botón `RESTART` | Volver a empezar (una vez guardado el nombre) |
| `Esc` o botón `QUIT` | Salir del juego |

---

## Mecánicas de juego

- **Salida:** el coche empieza detrás de la línea de meta. Pulsa `Espacio`, suena la cuenta atrás (3, 2, 1, GO) con el ruido del motor, y el coche no se puede mover hasta el GO. En ese momento arranca el cronómetro y empieza la música de la carrera.
- **Conducción:** el motor empuja siempre, con mucha aceleración a baja velocidad y ninguna al llegar a la velocidad máxima. Los neumáticos tienen agarre lateral y las ruedas delanteras giran menos cuanto más rápido vas.
- **Frenada:** con `S` el coche frena hasta detenerse. No hay marcha atrás.
- **Nitro:** el depósito dura unos 4 segundos de uso continuo. Mientras lo usas aceleras más y puedes superar la velocidad máxima; al soltarlo, el coche vuelve poco a poco a su velocidad normal. No se puede usar nitro y freno a la vez.
- **Derrape:** mantén `Espacio` en marcha. Las ruedas traseras pierden agarre y las delanteras giran más, pero pierdes algo de velocidad y dejas marcas de neumático en el asfalto.
- **Muros:** las paredes del circuito tienen colisión; el coche rebota al chocar con ellas.
- **Vuelta completada:** la vuelta termina al cruzar la línea de meta después de recorrer una distancia mínima, para que no valga ir y venir junto a la salida. Al terminar suena el efecto de meta y el coche se detiene.
- **Ranking y rivales:** compites contra los 4 mejores tiempos guardados en `highscore.txt`, con el nombre y el tiempo real de cada jugador. Mientras no haya 4 jugadores guardados, los huecos se rellenan con rivales por defecto (ACE 48 s, BLAZE 51 s, COMET 54 s y DASH 57 s). El tiempo de cada rival se compara con tu progreso en el circuito para mostrar la clasificación en directo (5 posiciones: tú y los otros 4).
- **Guardar tu tiempo:** al acabar escribes tu nombre y pulsas `Enter`. Tu tiempo entra en el ranking (se guardan los 10 mejores; si repites nombre, solo cuenta tu mejor vuelta) y en la siguiente carrera ya aparece como rival si está entre los 4 mejores. La pantalla indica si has batido el récord y por cuántos segundos.

---
## Grupo Lumu
* [Ian León]
* [Juncheng Ye]
* [Diyang Zhou]
* [Zhiyi Zhou]
* [Xueheng Wang]

## Tecnologías utilizadas

* **Lenguaje:** C++
* **Renderizado gráfico:** Raylib
* **Motor de físicas:** Box2D
* **Editor de mapas:** Tiled (circuito de Shanghái)

---
