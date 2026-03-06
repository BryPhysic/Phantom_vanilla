# Phantom Hadron Therapy Simulation

Simulacion Monte Carlo de protonterapia con **Geant4** para calcular distribuciones de dosis en un phantom de agua. El objetivo principal es reproducir y analizar la **Curva de Bragg** en sus formas monoenergética y clinica (SOBP), junto con los **perfiles transversales** de dosis.

---

## Tabla de Contenidos

1. [Contexto Fisico](#1-contexto-fisico)
2. [Geometria del Sistema](#2-geometria-del-sistema)
3. [Estructura del Proyecto](#3-estructura-del-proyecto)
4. [Compilacion y Ejecucion](#4-compilacion-y-ejecucion)
5. [Macros de Simulacion](#5-macros-de-simulacion)
6. [Datos de Salida (RAW)](#6-datos-de-salida-raw)
7. [Scripts de Analisis](#7-scripts-de-analisis)
8. [Distribucion Longitudinal: Curva de Bragg](#8-distribucion-longitudinal-curva-de-bragg)
9. [Distribucion Transversal: Perfiles YZ](#9-distribucion-transversal-perfiles-yz)
10. [SOBP: Spread Out Bragg Peak](#10-sobp-spread-out-bragg-peak)
11. [Acceso a Datos Crudos](#11-acceso-a-datos-crudos)
12. [Referencias](#12-referencias)

---

## 1. Contexto Fisico

### 1.1 Por que protones?

A diferencia de fotones (rayos X), los **protones depositan la mayor parte de su energia al final de su trayectoria**. Esto ocurre porque la perdida de energia por ionizacion (descrita por la formula de Bethe-Bloch) aumenta inversamente con la velocidad del proton:

```
-dE/dx ~ 1/v^2 ~ 1/E_kin
```

A medida que el proton frena, deposita mas energia por unidad de longitud, creando el caracteristico **Pico de Bragg** justo antes de detenerse.

### 1.2 La Formula de Bethe-Bloch (simplificada)

La perdida de energia de una particula cargada en materia es:

```
-dE/dx = (4pi * e^4 * z^2 * Z * N) / (m_e * v^2) * ln(2*m_e*v^2 / I)
```

Donde:
- `z` = carga del proyectil (1 para proton)
- `Z`, `N` = numero atomico y densidad numerica del medio
- `v` = velocidad del proton
- `I` = potencial de ionizacion medio del medio (~75 eV para agua)

### 1.3 Rango de Bragg-Kleeman

Para un proton de energia `E_0` en agua, el rango R se estima como:

```
R(cm) ~ 0.0022 * E_0^1.77   (E_0 en MeV)
```

Para **150 MeV**: R ~ 0.0022 * 150^1.77 ~ **15.6 cm**

Este valor es confirmado por la simulacion.

### 1.4 Ventaja clinica del Bragg Peak

```
Fotones (rayos X):        Dmax en ~2-3 cm, luego decaimiento exponencial
                          ─────────────────────────────────────────────>
Dosis                     ██████
                          █████████████......................
                          Entrada    Tumor    Tejido sano

Protones (Bragg peak):    Entrada baja dosis, pico exactamente en tumor
                          ─────────────────────────────────────────────>
Dosis                          |
                          ─────┤█
                               █
                          ─────█─── Tumor ──────────────> x
                          Entrada    Pico     Cero
```

### 1.5 Energia y profundidad del pico

| Energia (MeV) | Profundidad del pico (cm) |
|:---:|:---:|
| 128 | ~12.1 |
| 132 | ~12.9 |
| 136 | ~13.7 |
| 140 | ~14.5 |
| 144 | ~15.2 |
| 148 | ~15.9 |
| 150 | ~16.3 |

---

## 2. Geometria del Sistema

```
                            WORLD (Aire, 100x60x60 cm)
    ┌───────────────────────────────────────────────────────────────────┐
    │                                                                   │
    │    [FUENTE]          ┌──────────────────────────────┐             │
    │    Al cyl            │                              │             │
    │    Ø4x2 cm           │       PHANTOM (Agua)         │             │
    │    (-41.5,0,0)       │       40 x 20 x 20 cm        │             │
    │         ))))─────────│──> Haz protones 150 MeV      │             │
    │         ))))         │       +X direction           │             │
    │                      │       (+10, 0, 0) cm         │             │
    │                      └──────────────────────────────┘             │
    │                                                           +X -->  │
    └───────────────────────────────────────────────────────────────────┘

    Haz en X = -40 cm (fuente puntual)
    Phantom: X = -10 a +30 cm (centro en X=+10)
    Profundidad dentro del phantom: x_in_phantom = x_pre - (-10) cm
```

| Componente | Material | Dimensiones | Centro (X, Y, Z) |
|:---:|:---:|:---:|:---:|
| World | Aire (G4_AIR) | 100 x 60 x 60 cm | (0, 0, 0) |
| Source | Aluminio (solo visual) | Cilindro Ø4 x 2 cm | (-41.5, 0, 0) cm |
| Phantom | Agua (G4_WATER) | 40 x 20 x 20 cm | (+10, 0, 0) cm |
| Haz primario | Protones | Puntual | (-40, 0, 0) cm → +X |

**Nota sobre coordenadas:** El phantom va de `x = -10 cm` a `x = +30 cm`.
La cara de entrada del phantom es `x = -10 cm`. La profundidad dentro del phantom es `d = x_pre - (-10)`.

---

## 3. Estructura del Proyecto

```
Phantom_vanilla/
|
├── phantom_sim.cc              # Punto de entrada: inicializa Geant4
├── CMakeLists.txt              # Configuracion de compilacion (CMake)
├── LICENSE                     # Restricciones de uso
│
├── include/                    # Declaraciones (.hh)
│   ├── DetectorConstruction.hh
│   ├── PrimaryGeneratorAction.hh
│   ├── RunAction.hh
│   └── SteppingAction.hh
│
├── src/                        # Implementaciones (.cc)
│   ├── DetectorConstruction.cc   # Geometria: World + Fuente + Phantom
│   ├── PrimaryGeneratorAction.cc # Generador del haz de protones
│   ├── RunAction.cc              # Crea y cierra el archivo ROOT
│   └── SteppingAction.cc         # Registra cada step en el TTree
│
├── macros/                     # Scripts de ejecucion Geant4
│   ├── run_gun.mac              # ParticleGun, 10k eventos, 150 MeV
│   ├── run_gun_100k.mac         # ParticleGun, 200k eventos, 150 MeV
│   ├── run_single.mac           # GPS, 10k eventos, 150 MeV (+spread 1%)
│   ├── run_sobp.mac             # GPS, SOBP 23 capas (128-150 MeV, paso 1 MeV)
│   ├── run_sobp_mono.mac        # GPS, SOBP 12 capas (128-150 MeV, paso 2 MeV)
│   └── vis.mac                  # Modo visualizacion OpenGL
│
├── analysis/                   # Macros ROOT para analisis
│   ├── complete_analysis.C     # [PRINCIPAL] Longitudinal + transversal + raw
│   ├── dose_analysis.C         # Dosis en MeV y Gray, primarios vs secundarios
│   ├── single_bragg.C          # Curva de Bragg monoenergética
│   ├── single_transverse.C     # Perfil transversal en el pico
│   ├── sobp_auto.C             # Visualizacion SOBP con pesos predefinidos
│   ├── sobp_solver.C           # Optimizador automatico de pesos SOBP
│   └── process_analysis.C      # Analisis de procesos fisicos
│
└── build/                      # Directorio de compilacion
    ├── phantom_sim              # Ejecutable
    └── output/                 # Archivos ROOT generados
        └── raw_[E]MeV_[N]evts_run[ID].root
```

---

## 4. Compilacion y Ejecucion

### Requisitos

| Herramienta | Version minima | Notas |
|:---:|:---:|:---|
| Geant4 | >= 10.7 | Con ui_all, vis_all |
| ROOT | >= 6.0 | Core, RIO, Hist, Tree |
| CMake | >= 3.16 | |
| C++ | C++11 | |

### Compilar

```bash
cd Phantom_vanilla
mkdir -p build && cd build
cmake ..
make -j$(nproc)
```

### Modos de generador de particulas

El codigo tiene dos modos seleccionables con `#define USE_GPS` en `PrimaryGeneratorAction.hh`:

| Modo | Clase Geant4 | Uso |
|:---:|:---:|:---|
| **G4ParticleGun** (default) | Energia fija | Pruebas rapidas, Bragg monoenergético |
| **G4GeneralParticleSource** | Configurable por macro | SOBP, spread energetico |

### Ejecutar

```bash
# Modo interactivo (GUI OpenGL)
cd build
./phantom_sim
# En la consola Geant4: /run/beamOn 10000

# Modo batch (sin GUI)
cd build
./phantom_sim ../macros/run_single.mac
./phantom_sim ../macros/run_sobp_mono.mac
```

---

## 5. Macros de Simulacion

### run_gun.mac — Simulacion rapida (ParticleGun)
- 10,000 eventos, 150 MeV, sin spread energetico
- Util para verificacion rapida del setup
- Salida: `raw_150MeV_10000evts_run0.root`

### run_gun_100k.mac — Dataset grande
- 200,000 eventos, 150 MeV
- Estadistica suficiente para Bragg preciso y perfil transversal
- Salida: `raw_150MeV_200000evts_run0.root`

### run_single.mac — Monoenergético con GPS
- 10,000 eventos, 150 MeV con spread gaussiano sigma=1%
- Simula dispersion energetica real del cicloton
- Salida: `raw_150MeV_10000evts_run0.root`

### run_sobp.mac — SOBP completo (23 capas)
- 100,000 eventos por capa
- Energias: 128, 129, 130, ..., 150 MeV (paso 1 MeV)
- Total: ~2.3M eventos, genera 23 archivos ROOT
- Requiere GPS activado en `PrimaryGeneratorAction.hh`

### run_sobp_mono.mac — SOBP reducido (12 capas)
- 10,000 eventos por capa
- Energias: 128, 130, 132, ..., 150 MeV (paso 2 MeV)
- Total: ~120k eventos, genera 12 archivos ROOT
- Para pruebas rapidas del workflow SOBP

### vis.mac — Visualizacion 3D
- Modo interactivo con trayectorias de particulas visibles
- Requiere OpenGL o Qt

---

## 6. Datos de Salida (RAW)

### Nombre del archivo

```
raw_[ENERGIA]MeV_[NEVENTS]evts_run[ID].root
```

Ejemplo: `raw_150MeV_200000evts_run0.root`

### Estructura del TTree: `raw_data`

Cada fila del TTree representa **un step de una particula**. Un evento de 150 MeV genera tipicamente ~5,000-15,000 steps en total (proton primario + todas sus secundarias).

| Branch | Tipo | Unidad | Descripcion |
|:---|:---:|:---:|:---|
| `eventID` | `Int_t` | — | Numero del evento (0 a N-1) |
| `trackID` | `Int_t` | — | ID del track. `trackID=1` es el proton primario |
| `parentID` | `Int_t` | — | ID del track padre. `parentID=0` = particula primaria |
| `particleName` | `Char_t[32]` | — | Nombre: "proton", "e-", "gamma", "alpha", "neutron"... |
| `pdgCode` | `Int_t` | — | Codigo PDG de la particula |
| `x_pre` | `Double_t` | cm | Coordenada X al inicio del step |
| `y_pre` | `Double_t` | cm | Coordenada Y al inicio del step |
| `z_pre` | `Double_t` | cm | Coordenada Z al inicio del step |
| `x_post` | `Double_t` | cm | Coordenada X al final del step |
| `y_post` | `Double_t` | cm | Coordenada Y al final del step |
| `z_post` | `Double_t` | cm | Coordenada Z al final del step |
| `edep` | `Double_t` | MeV | Energia depositada en este step |
| `kinE_pre` | `Double_t` | MeV | Energia cinetica al inicio del step |
| `kinE_post` | `Double_t` | MeV | Energia cinetica al final del step |
| `beamEnergy` | `Double_t` | MeV | Energia nominal del haz (referencia) |
| `stepLength` | `Double_t` | mm | Longitud geometrica del step |
| `processName` | `Char_t[32]` | — | Proceso fisico: "ionIoni", "hIoni", "protonInelastic"... |
| `volumeName` | `Char_t[32]` | — | Volumen: "World_phys", "Phantom_phys", "Source_phys" |

### Filtros utiles

```cpp
// Solo dosis en phantom (todas las particulas)
"volumeName==\"Phantom_phys\""

// Solo proton primario en phantom
"volumeName==\"Phantom_phys\" && particleName==\"proton\" && parentID==0"

// Solo secundarios en phantom
"volumeName==\"Phantom_phys\" && parentID!=0"

// Solo ionizacion
"processName==\"hIoni\" || processName==\"ionIoni\""

// Alrededor del pico de Bragg (±1 cm del pico a 15.6 cm)
"x_pre > 14.6 && x_pre < 16.6 && volumeName==\"Phantom_phys\""
```

---

## 7. Scripts de Analisis

### Uso general

Desde el directorio `analysis/` (o con rutas absolutas):

```bash
root -l 'complete_analysis.C("../build/output/raw_150MeV_200000evts_run0.root")'
root -l 'single_bragg.C("../build/output/raw_150MeV_200000evts_run0.root")'
root -l 'single_transverse.C("../build/output/raw_150MeV_200000evts_run0.root")'
root -l 'dose_analysis.C("../build/output/raw_150MeV_200000evts_run0.root")'
root -l sobp_solver.C
root -l sobp_auto.C
root -l process_analysis.C
```

### Resumen de scripts

| Script | Entradas | Salidas | Descripcion |
|:---|:---:|:---:|:---|
| `complete_analysis.C` | 1 archivo ROOT | 1 PNG + tabla RAW | Analisis completo: longitudinal + transversal + datos crudos |
| `single_bragg.C` | 1 archivo ROOT | 1 PNG | Curva de Bragg con marcador del pico |
| `single_transverse.C` | 1 archivo ROOT | 1 PNG | Perfiles Y, Z y mapa 2D en el pico |
| `dose_analysis.C` | 1 archivo ROOT | 1 PNG | Dosis en MeV y Gray, primarios vs secundarios |
| `sobp_solver.C` | directorio output/ | vector de pesos | Optimiza pesos para SOBP plano |
| `sobp_auto.C` | directorio output/ | 1 PNG | Visualiza SOBP con pesos predefinidos |
| `process_analysis.C` | directorio output/ | 1 PNG | Desglose por proceso fisico y tipo de particula |

---

## 8. Distribucion Longitudinal: Curva de Bragg

### Que es

La distribucion longitudinal de dosis describe como varia la energia depositada a lo largo del eje del haz (eje X en esta simulacion). Es la **Curva de Bragg**.

```
Dosis                         ▲
(MeV/cm)                      │      Pico de Bragg
                              │      (~15.6 cm para 150 MeV)
                              │           ████
                              │          █    █
                              │         █
               Plateau de     │────────█
               entrada        │       █
                              │──────█
                              └────────────────────> Profundidad (cm)
                                   0       ~15.6
```

### Contribuciones

| Componente | Color en plots | Descripcion |
|:---:|:---:|:---|
| Proton primario | Azul | `trackID=1`, `parentID=0`. Domina la dosis total |
| Secundarios | Rojo | Electrones delta, recoils nucleares, fragmentos |
| Total | Negro | Suma de todas las contribuciones |

### Grandezas calculadas

| Grandeza | Simbolo | Formula | Descripcion |
|:---|:---:|:---:|:---|
| Posicion del pico | x_peak | `argmax(dE/dx)` | Profundidad del Bragg peak (cm) |
| Dosis en la entrada | D_entry | `D(x=0)` | Dosis en la cara de entrada del phantom |
| Dosis en el pico | D_peak | `max(D(x))` | Dosis maxima en el pico |
| Razon pico-entrada | BP/E | `D_peak / D_entry` | Tipico: 3-5 para protones de 150 MeV |
| CSDA Range | R | posicion del pico | Alcance practico del proton |

### Como obtener la curva

```cpp
// En ROOT, dentro de analysis/
TFile *f = TFile::Open("../build/output/raw_150MeV_200000evts_run0.root");
TTree *t = (TTree*)f->Get("raw_data");

// Crear histograma: eje X = posicion, peso = energia depositada
TH1D *hBragg = new TH1D("hBragg", "Bragg Curve 150 MeV;Depth (cm);dE/dx (MeV/cm)", 300, -15, 35);
t->Draw("x_pre>>hBragg", "edep*(volumeName==\"Phantom_phys\")", "goff");

// Solo proton primario
TH1D *hPrimary = new TH1D("hPrimary", "", 300, -15, 35);
t->Draw("x_pre>>hPrimary",
        "edep*(volumeName==\"Phantom_phys\" && particleName==\"proton\" && parentID==0)",
        "goff");
```

### Conversion a Gray

Para convertir de MeV (suma por bin) a dosis absoluta en Gray:

```
D [Gy] = E_dep [MeV] * (1.602e-13 J/MeV) / m_bin [kg]

m_bin = rho_agua * V_bin = 1.0 g/cm^3 * (bin_width_cm * 20 cm * 20 cm) * (1 kg / 1000 g)
```

Ejemplo para bin de 0.2 cm: `m_bin = 1.0 * (0.2 * 20 * 20) / 1000 = 0.08 kg`

---

## 9. Distribucion Transversal: Perfiles YZ

### Que es

El perfil transversal describe la distribucion de dosis en los ejes Y y Z (perpendiculares al haz) a una profundidad fija x = x_peak.

```
Dosis(Y) en x=x_peak

     ^
     |         |
     |         |█
     |        █|█
     |       █ | █
     |──────█──┼──█─────────> Y (cm)
     |     █   |   █
     |────█────┼────█───────
     |   █              █
     |──█────────────────█──
     +-5     0          +5
                FWHM
```

### Grandezas calculadas

| Grandeza | Descripcion |
|:---|:---|
| FWHM (Y) | Full Width Half Maximum en Y: ancho del haz |
| FWHM (Z) | Full Width Half Maximum en Z |
| Sigma (Y, Z) | Desviacion estandar de la distribucion |
| Penumbra (20-80%) | Distancia entre el 20% y 80% de dosis maxima en el borde |
| Mapa 2D Y-Z | Distribucion bidimensional de dosis en el plano del pico |

### Multiples profundidades

El script `complete_analysis.C` calcula perfiles a:
- Entrada del phantom (x ~ -10 cm)
- Mitad del recorrido (x ~ 3 cm)
- Pico de Bragg (x ~ 15.6 cm)

Esto permite ver como el haz se ensancha por **Multiple Coulomb Scattering** a lo largo del recorrido.

### Fisica del ensanchamiento lateral

La dispersion lateral sigue aproximadamente una distribucion gaussiana cuya anchura crece como:

```
sigma_y(x) ~ k * x^0.5   (aproximacion Highland)
```

Donde k depende de la energia y del material. En agua con 150 MeV, el FWHM crece de ~0 en la entrada a ~1-2 cm en el pico.

---

## 10. SOBP: Spread Out Bragg Peak

### El problema clinico

Un solo pico de Bragg (~3-5 mm FWHM en profundidad) es demasiado estrecho para cubrir un tumor real. La solucion es **superponer multiples Bragg peaks** de diferentes energias para crear una zona de dosis uniforme.

```
Dosis       Bragg peaks individuales (128-150 MeV)
  ^
  |          ||||||||||||||           <- Picos individuales escalados
  |         ████████████████
  |        ██████████████████         <- Plateau uniforme (SOBP)
  |────────███████████████████────
  |       ██                  ██
  +────────────────────────────────> Profundidad (cm)
          12 cm         16 cm
          |<--- Tumor --->|
```

### Parametros de un SOBP

| Parametro | Descripcion | Tipico |
|:---|:---|:---:|
| Energia proximal | Menor energia del stack (borde cerca del paciente) | 128 MeV |
| Energia distal | Mayor energia (borde distal del tumor) | 150 MeV |
| Numero de capas | Cantidad de energias distintas | 12-23 |
| Paso energetico | Separacion entre capas | 1-2 MeV |
| Modulation width | Longitud del plateau uniforme | ~4 cm |
| Uniformidad | Variacion max de dosis en el plateau | ±2-5% |

### Algoritmo de optimizacion de pesos (`sobp_solver.C`)

El script implementa un **algoritmo iterativo de correccion**:

```
Inicializacion:
  - Normalizar cada Bragg peak a pico = 1.0
  - Peso inicial = 1.0 para todas las capas

Iteracion (200 ciclos):
  1. Calcular SOBP = sum(w_i * Bragg_i)
  2. Para cada capa i:
     a. Evaluar SOBP en la posicion del pico de Bragg_i
     b. Calcular correccion = D_target / D_actual
     c. Actualizar: w_i = w_i * (0.8 + 0.2 * correccion)
     d. Limitar: w_i in [0.01, 2.0]

Resultado: vector de pesos {w_0, w_1, ..., w_n}
```

El factor `0.8 + 0.2 * correccion` es un **learning rate suave** que estabiliza la convergencia evitando oscilaciones.

### Workflow SOBP completo

```bash
# Paso 1: Compilar con GPS activado
# En include/PrimaryGeneratorAction.hh, verificar #define USE_GPS

# Paso 2: Simular multiples energias
cd build
./phantom_sim ../macros/run_sobp_mono.mac
# Genera: raw_128MeV_10000evts_run0.root, raw_130MeV_..., ..., raw_150MeV_...

# Paso 3: Calcular pesos optimos
cd ../analysis
root -l sobp_solver.C
# Imprime: std::vector<double> weights12 = {0.1716, 0.1412, ...};

# Paso 4: Copiar pesos en sobp_auto.C (vector 'weights')

# Paso 5: Visualizar SOBP
root -l sobp_auto.C
# Genera: sobp_clinical.png
```

### Metricas de calidad del SOBP

El script `sobp_solver.C` reporta:

| Metrica | Descripcion | Objetivo clinico |
|:---|:---|:---:|
| Uniformidad del plateau | (D_max - D_min) / D_mean * 100% | < 5% |
| Razon pico-plateau | D_plateau / D_entrada | > 1.5 |
| Modulation width | distancia 95%-95% en profundidad | segun tumor |

---

## 11. Acceso a Datos Crudos

### Desde ROOT interactivo

```cpp
// 1. Abrir archivo y obtener el TTree
TFile *f = TFile::Open("../build/output/raw_150MeV_200000evts_run0.root");
TTree *t = (TTree*)f->Get("raw_data");

// 2. Ver estructura del TTree
t->Print();

// 3. Ver primeras 10 filas
t->Scan("eventID:trackID:particleName:x_pre:edep:processName", "", "", 10);

// 4. Ver solo protones primarios en phantom
t->Scan("eventID:x_pre:y_pre:edep:kinE_pre",
        "volumeName==\"Phantom_phys\" && trackID==1", "", 20);

// 5. Exportar a CSV para analisis externo
t->GetPlayer()->SetScanRedirect(kTRUE);
t->GetPlayer()->SetScanFileName("bragg_raw.csv");
t->Scan("x_pre:edep:processName",
        "volumeName==\"Phantom_phys\" && parentID==0");
t->GetPlayer()->SetScanRedirect(kFALSE);
```

### Desde Python (uproot)

```python
import uproot
import numpy as np

# Abrir archivo
f = uproot.open("raw_150MeV_200000evts_run0.root")
tree = f["raw_data"]

# Leer ramas de interes
x_pre    = tree["x_pre"].array(library="np")
edep     = tree["edep"].array(library="np")
volume   = tree["volumeName"].array(library="np")
particle = tree["particleName"].array(library="np")
parentID = tree["parentID"].array(library="np")

# Filtrar: solo phantom, solo primarios
mask = (volume == b"Phantom_phys") & (parentID == 0)

# Curva de Bragg con numpy
bragg, bins = np.histogram(x_pre[mask], bins=200, range=(-15, 35),
                           weights=edep[mask])
bin_centers = 0.5 * (bins[:-1] + bins[1:])

import matplotlib.pyplot as plt
plt.plot(bin_centers, bragg)
plt.xlabel("Profundidad (cm)")
plt.ylabel("dE/dx (MeV/cm)")
plt.title("Curva de Bragg — 150 MeV")
plt.savefig("bragg_python.png", dpi=150)
```

### Estadisticas del archivo

Para un archivo tipico `raw_150MeV_200000evts_run0.root`:

| Estadistica | Valor aproximado |
|:---|:---|
| Total de steps | ~400M |
| Steps en phantom | ~350M |
| Steps del proton primario | ~2.8M |
| Steps de secundarios | ~347M |
| Tamano del archivo | ~400-500 MB |
| Energia total depositada | ~0.85 * 150 MeV * 200000 = 25.5 GeV |

---

## 12. Referencias

### Fisica y teoria
- **Paganetti, H.** (ed.), *Proton Therapy Physics*, CRC Press, 2011
- **Kraft, G.**, "Tumor therapy with heavy charged particles", *Prog. Part. Nucl. Phys.*, 45, S473 (2000)
- **ICRU Report 78**, *Prescribing, Recording, and Reporting Proton Therapy*, 2007
- **Bethe, H.A.**, "Zur Theorie des Durchgangs schneller Korpuskularstrahlen durch Materie", *Ann. Phys.*, 397, 325 (1930)

### Geant4
- [Geant4 Physics Reference Manual](https://geant4.web.cern.ch/collaboration/working_groups/physics/manual)
- [QGSP_BIC Physics List](https://geant4.kek.jp/Reference/PhysicsReferenceManual/physicsLists.html)
- **Agostinelli et al.**, "GEANT4: A simulation toolkit", *NIM A*, 506, 250-303 (2003)

### ROOT
- [ROOT TTree Documentation](https://root.cern/doc/master/classTTree.html)
- [ROOT TH1 Documentation](https://root.cern/doc/master/classTH1.html)

---

## Licencia

**Copyright 2026 BryPhysic — Todos los derechos reservados**

Uso personal y academico permitido con atribucion. Uso comercial prohibido. Ver [LICENSE](LICENSE) para detalles.
