# BIOMEC_FiltrosEMG — Guía de funciones

Librería en C++ para filtrar señales EMG **en tiempo real** dentro de un ESP32 (probada en ESP32-C3 con PlatformIO).
Cada canal se controla mediante un objeto `FiltroEMG` al que le configuras los filtros que quieras.
Ej: Imagina que cada señal es una jarra de agua,FiltroEMG es un filtro cuyas propiedades o capacidad de filtrado se personaliza con las funciones de FiltroEMG, si quieres filtrar dos jarras de agua necesitas dos filtros, independientemente de tener o no las misma estructura.

> Esta guía explica **cómo usar** la librería desde `main.cpp`.
> El **porqué** de cada filtro (teoría, fórmulas, cómo se eligieron los valores) está en el documento dentro de *'Extra'*> *"Documento explicativo durante la creación de la librería"*.

---

## Inicio rápido (el "START")

```cpp
#include <BIOMEC_FiltrosEMG.h>

FiltroEMG filtros[2];                 // un mando por cada canal que use
LimpiadorPicos limpiador(2);          // un limpiador cada canal que use

void setup() {
  for (int ch = 0; ch < 2; ch++) {
    filtros[ch].iniciar(1000);        // 1º SIEMPRE: frecuencia de muestreo (Hz)
    filtros[ch].pasoAlto(20);         // quita offset y movimiento
    filtros[ch].peine(50);            // quita la red (50 Hz) y sus armónicos
    filtros[ch].envolvente(5);        // calcula también la envolvente
  }
}

// Por cada muestra nueva del ADS (en µV):
void procesarMuestra(float entrada[2]) {
  float limpia[2];
  if (!limpiador.procesar(entrada, limpia)) return;   // las 2 primeras no salen

  for (int ch = 0; ch < 2; ch++) {
    float senal = filtros[ch].procesar(limpia[ch]);   // señal filtrada
    float env   = filtros[ch].envolventeActual();     // su envolvente
    // ... enviar / usar senal y env
  }
}
```

Eso es todo. El resto de la guía es la lista completa de controles.

---

## Los tres objetos

| Objetos | Qué hace | Cuántos crear |
|---|---|---|
| `FiltroEMG` | Cadena de filtros de **un canal** + su envolvente | **Uno por canal** (`FiltroEMG filtros[N_CHNLS];`) |
| `LimpiadorPicos` | Quita muestras sueltas corruptas (fallos de lectura SPI) mirando **todos los canales a la vez** | **Uno** para todo el sensor |
| `Biquad` | La pieza básica con la que están hechos los filtros | Normalmente **ninguno** (modo avanzado) |

>  Cada `FiltroEMG` tiene **memoria propia**. Nunca uses el mismo objeto para dos canales: mezclaría las señales.

---

## Controles de `FiltroEMG`

### Encender el filtrado

| Control | Qué hace | Devuelve |
|---|---|---|
| `iniciar(fs)` | Indica la frecuencia de muestreo en Hz y **apaga todos los filtros**. Llámalo **antes** de activar nada. | — |

`fs` **debe coincidir** con la velocidad real del ADS (`adsSPS`). Si no, todos los filtros cortan en frecuencias equivocadas (con `fs` mal puesto, un notch de 50 Hz podría acabar en 100 Hz).

### Funciones de filtros (activar)

| Control | Qué quita / deja | Valor típico EMG | Coste por muestra |
|---|---|---|---|
| `pasoAlto(fc)` | Quita todo lo que está **por debajo** de `fc`: offset, respiración, movimiento de cables | `20` Hz | 2 biquads (Butterworth orden 4) |
| `notch(f0, Q)` | Quita **una** frecuencia concreta `f0` | `50` Hz, Q `20`–`35` | 1 biquad por notch |
| `peine(f0, R)` | Quita `f0` **y todos sus armónicos** (50, 100, 150, 200, 250…) de golpe | `50` Hz, R `0.9` | ~4 operaciones (≈ 1/9 de 4 notch) |
| `pasoBajo(fc)` | Quita todo lo que está **por encima** de `fc` | `450` Hz (o nada, ver nota) | 1 biquad (Butterworth orden 2) |
| `pasaBanda(fBaja, fAlta)` | Atajo: `pasoAlto(fBaja)` + `pasoBajo(fAlta)` | `20, 450` | 3 biquads |
| `envolvente(fc)` | Calcula además la **envolvente** (|señal| suavizada). No cambia la señal filtrada | `5` Hz | 1 biquad |

Todos devuelven `true` si se han activado y `false` si el valor no es válido (en ese caso **no cambian nada**).

**Parámetros por defecto:** si no los escribes, `notch(f0)` usa Q = 35, `peine()` usa 50 Hz y R = 0,9, y `envolvente()` usa 5 Hz.

> **Nota sobre el paso bajo:** el ADS1198 ya trae un filtro interno que corta en ~0,26·fs (~130 Hz a 500 SPS, ~260 Hz a 1000 SPS). Por eso el `main.cpp` lo deja desactivado (`FC_PASO_BAJO = 0`).

### Funciones de apagar

| Control | Qué apaga |
|---|---|
| `quitarPasoAlto()` | El paso alto |
| `quitarNotch()` | **Todos** los notch a la vez |
| `quitarPeine()` | El peine |
| `quitarPasoBajo()` | El paso bajo |
| `quitarEnvolvente()` | La envolvente (`envolventeActual()` pasa a dar 0) |

No hay `quitarPasaBanda()`: usa `quitarPasoAlto()` + `quitarPasoBajo()`.

### Funciones de control (cada muestra)

| Control | Qué hace | Devuelve |
|---|---|---|
| `procesar(x)` | Filtra **una** muestra. Llamar **una vez por muestra, en orden** | La señal filtrada (mismas unidades que `x`) |
| `envolventeActual()` | Lee la envolvente de la **última** muestra procesada | Valor ≥ 0 (o 0 si la envolvente está apagada) |
| `reiniciar()` | Vacía la memoria de los filtros **sin cambiar la configuración** (como empezar de cero tras una pausa) | — |

---

## Orden de la cadena (no se puede cambiar)

Da igual en qué orden actives los filtros en el `setup()`: **siempre** se aplican así:

```
entrada ─► (resta 1ª muestra) ─► PASO ALTO ─► NOTCH(es) ─► PEINE ─► PASO BAJO ─► salida filtrada
                                                                               │
                                                                               └─► |x| ─► paso bajo ─► envolvente
```

- La **resta de la 1ª muestra** es automática: evita un salto enorme al arrancar el paso alto.
- La **envolvente** se calcula a partir de la salida filtrada, por eso conviene tener el paso alto y la red quitada antes.

---

## Controles de `LimpiadorPicos`

| Control | Qué hace | Devuelve |
|---|---|---|
| `LimpiadorPicos(nCanales, factor, suelo)` | Crea el limpiador. `factor` (12) y `suelo` (300) van en **las mismas unidades que la señal** (µV) | — |
| `procesar(entrada, salida)` | Recibe la trama nueva (todos los canales) y entrega la **anterior** ya revisada | `false` en las 2 primeras tramas (aún no hay salida) |
| `tramasCorregidas()` | Cuántas tramas ha corregido desde el arranque | `uint32_t` |
| `reiniciar()` | Vacía su memoria y vuelve a aprender | — |

Cómo decide: una muestra es sospechosa si se aleja de la media de sus vecinas más que `factor · nivelTípico + suelo`. Si **cualquier** canal es sospechoso, sustituye **toda la trama** por la media de sus vecinas.

- Retrasa la señal **1 muestra** (1 ms a 1000 SPS).
- Máximo **8 canales** (`MAX_CANALES`).
- Pasa sin tocar nada durante el aprendizaje (`TRAMAS_APRENDIZAJE`, ver ajustes internos).
- Va **antes** de los filtros: si un pico entra en un filtro, deja "eco" durante muchas muestras.

---

## Combos recomendados

**Combo EMG estándar (el que usa el proyecto):**
```cpp
filtros[ch].iniciar(FS_HZ);
filtros[ch].pasoAlto(20);
filtros[ch].peine(50, 0.9f);
filtros[ch].envolvente(5);
```

**Combo "4 notch" (más flexible, más caro):**
```cpp
filtros[ch].iniciar(FS_HZ);
filtros[ch].pasoAlto(20);
filtros[ch].notch(50, 20);
filtros[ch].notch(100);
filtros[ch].notch(150);
filtros[ch].notch(200);
```

**Combo pasa banda explícito:**
```cpp
filtros[ch].iniciar(1000);
filtros[ch].pasaBanda(20, 450);
filtros[ch].peine(50);
```

**Combo "cada canal a su manera"** (sí se puede):
```cpp
filtros[0].iniciar(FS_HZ);  filtros[0].notch(50);       // canal 1: solo notch
filtros[1].iniciar(FS_HZ);  filtros[1].pasoAlto(20);    // canal 2: solo paso alto
```

**Combo "solo ver la envolvente":** activa `envolvente()` y envía `envolventeActual()` en lugar de lo que devuelve `procesar()` (en el `main.cpp` del proyecto: `#define ENVIAR_ENVOLVENTE 1`).

---

## Límites del filtrado (qué valores acepta)

| Control | Valores válidos | Si te pasas |
|---|---|---|
| `pasoAlto(fc)` / `pasoBajo(fc)` / `envolvente(fc)` | `0 < fc < fs/2` | devuelve `false` |
| `pasaBanda(fBaja, fAlta)` | lo anterior y además `fBaja < fAlta` | devuelve `false` |
| `notch(f0, Q)` | `0 < f0 < fs/2`, `Q > 0`, máximo **4** notch distintos (`MAX_NOTCH`) | el 5º devuelve `false` |
| `notch()` repetido | si ya hay un notch en esa `f0`, solo **reajusta su Q** (no gasta hueco) | — |
| `peine(f0, R)` | `fs/f0` **entero** (500/50 = 10 ✔, 1000/50 = 20 ✔, 1000/60 ✘), `0 < R < 1`, `fs/f0 ≤ 40` (`MAX_RETARDO`) | devuelve `false` |

**Qué significan Q y R:**
- `Q` del notch: anchura de la muesca = `f0 / Q`. Más alto = más estrecha. Q 35 en 50 Hz → muesca de ~1,4 Hz.
- `R` del peine: más cerca de 1 = muescas más estrechas, pero tarda más en asentarse. R 0,9 → muescas de ~1,7 Hz y asienta en ~0,6 s. R 0,95 ya es demasiado estrecho (se le escapan los armónicos).

**Qué significa la frecuencia de la envolvente:**

| `envolvente(fc)` | Retardo | Suavidad | Uso |
|---|---|---|---|
| 3 Hz | ~80 ms | Muy lisa | Fuerza lenta y estable |
| **5 Hz** | **~48 ms** | **Lisa** | **Recomendado: una subida limpia por contracción** |
| 10 Hz | ~24 ms | Con rizado | Respuesta rápida, puede dar activaciones dobles |

---

## Posibles fallos 

1. **Olvidar `iniciar()`** o llamarlo **después** de activar filtros → `iniciar()` lo apaga todo.
2. **`fs` distinto del ADS** → todos los filtros cortan donde no toca. Si cambias `adsSPS`, cambia también `FS_HZ`.
3. **Un solo `FiltroEMG` para varios canales** → mezcla la memoria de los canales.
4. **Saltarse muestras o llamar dos veces a `procesar()` con la misma** → el filtro cree que el tiempo va distinto.
5. **Peine y notch a la vez sin querer** → funciona, pero filtras de más y gastas el cálculo que querías ahorrar.
6. **Leer `envolventeActual()` antes de `procesar()`** → te da la envolvente de la muestra **anterior**.
7. **Pensar que la envolvente cambia la señal** → no: `procesar()` sigue devolviendo la señal filtrada; la envolvente se lee aparte.
8. **Unidades del limpiador** → `factor` y `suelo` deben ir en las mismas unidades que la entrada (µV en este proyecto).

---

## Ajustes internos (en `BIOMEC_FiltrosEMG.cpp`)

Solo si sabes lo que haces:

| Constante | Valor | Para qué |
|---|---|---|
| `TRAMAS_APRENDIZAJE` | 250 (500 a 1000 SPS) | Tramas que el limpiador observa antes de empezar a corregir (0,5 s) |
| `ALFA_NIVEL` | 0,01 | Velocidad a la que el limpiador adapta el "nivel típico" de cada canal |
| `MAX_NOTCH` (`.h`) | 4 | Número máximo de notch por canal |
| `MAX_RETARDO` (`.h`, clase `Peine`) | 40 | `fs/f0` máximo del peine (p. ej. 2000 SPS a 50 Hz) |
| `MAX_CANALES` (`.h`, `LimpiadorPicos`) | 8 | Canales máximos del limpiador |

---

## Modo experto: `Biquad` a mano

Si otra herramienta te da coeficientes ya calculados (con `a0 = 1`):

```cpp
Biquad mio;
mio.configurarCoeficientes(b0, b1, b2, a1, a2);
float y = mio.procesar(x);   // una vez por muestra
```

También tiene `configurarNotch(f0, Q, fs)`, `configurarPasoAlto(fc, Q, fs)`, `configurarPasoBajo(fc, Q, fs)` y `reiniciar()`.

---

## Chuletario de la librería

```
SETUP (una vez por canal)                 LOOP (cada muestra)
──────────────────────────                ─────────────────────────────
iniciar(fs)          ← SIEMPRE 1º         limpiador.procesar(in, out)  → bool
pasoAlto(fc)                              y   = filtros[ch].procesar(x)
notch(f0, Q)   ┐ uno u otro               env = filtros[ch].envolventeActual()
peine(f0, R)   ┘
pasoBajo(fc)                              DIAGNÓSTICO
pasaBanda(fb, fa)                         limpiador.tramasCorregidas()
envolvente(fc)
                                          RESETEAR
APAGAR                                    filtros[ch].reiniciar()  (mantiene config)
quitarPasoAlto() quitarNotch()            limpiador.reiniciar()
quitarPeine()    quitarPasoBajo()
quitarEnvolvente()
```
