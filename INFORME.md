### Parcial No. 2 – Paralelización del 15-puzzle (C++)

Repositorio GitHub: `https://github.com/idkwhattoputkk/Parcial_2_JOEMUG_PP`

Este trabajo implementa un solucionador del 15-puzzle generalizado a tableros N×N. Incluye versiones secuenciales y paralelas de BFS y A* con dos heurísticas clásicas (h1: fichas fuera de lugar; h2: Manhattan). Se reportan tiempos, speedup, eficiencia y nodos expandidos por hilo.

### Cómo compilar

```bash
g++ -std=c++17 -O2 -pthread -o solver paralela_solver.cpp
```

### Uso (CLI)

- `print N BOARD`          imprime el tablero N×N
- `moves N BOARD`          lista movimientos disponibles
- `do N BOARD MOVE`        aplica `MOVE` (UP/DOWN/LEFT/RIGHT)
- `bfs N BOARD`            distancia mínima con BFS
- `astar-h1 N BOARD`       A* usando h1 (misplaced)
- `astar-h2 N BOARD`       A* usando h2 (Manhattan)
- `pbfs N BOARD T`         BFS paralelo con T hilos + métricas
- `pastar-h1 N BOARD T`    A* paralelo (h1) + métricas
- `pastar-h2 N BOARD T`    A* paralelo (h2) + métricas

`BOARD` es una cadena de longitud N*N, sin espacios, con `#` para el vacío. La meta se genera como `ABCDEFGHI...#` del tamaño adecuado.

### Ejemplos de entrada/salida (exactos)

- Impresión 4×4

```bash
./solver print 4 'ABCDEFGHIJKLMNO#'
```

Salida:

```
A B C D
E F G H
I J K L
M N O #
```

- Movimientos disponibles

```bash
./solver moves 4 'ABCDEFGHIJKLMNO#'
```

Salida:

```
UP LEFT
```

- Ejecutar movimiento

```bash
./solver do 4 'ABCDEFGHIJKLMNO#' LEFT
```

Salida:

```
A B C D
E F G H
I J K L
M N # O
```

- BFS (secuencial)

```bash
./solver bfs 4 'ABCDEFGHIJKLM#NO'
```

Salida:

```
2
```

- A* con h1

```bash
./solver astar-h1 4 'ABCDEFGHIJKLM#NO'
```

Salida:

```
2
```

- A* con h2

```bash
./solver astar-h2 4 'ABCDEFGHIJKLM#NO'
```

Salida:

```
2
```

### Métricas (pruebas de humo en 4 hilos)

- BFS paralelo

```bash
./solver pbfs 4 'ABCDEFGHIJKLM#NO' 4
```

Salida:

```
2
METRICS
time=0.000432s
speedup=1.885
efficiency=0.471
expanded_by_thread=2 1 1 0
```

- A* paralelo (h1)

```bash
./solver pastar-h1 4 'ABCDEFGHIJKLM#NO' 4
```

Salida:

```
2
METRICS
time=0.000131s
speedup=0.173
efficiency=0.043
expanded_by_thread=2 0 0 0
```

- A* paralelo (h2)

```bash
./solver pastar-h2 4 'ABCDEFGHIJKLM#NO' 4
```

Salida:

```
2
METRICS
time=0.000141s
speedup=0.121
efficiency=0.030
expanded_by_thread=0 2 0 0
```

Notas sobre las cifras:
- En instancias pequeñas, el overhead de sincronización pesa y el speedup real puede ser bajo en A*. En BFS por niveles, la ganancia es más visible al crecer la frontera.
- La eficiencia depende del tamaño del problema, T y la granularidad (nivel de trabajo por hilo).

### Qué se paralelizó y cómo

- BFS por niveles: se parte la frontera actual en bloques por hilo (std::thread). Se usa un `unordered_set` global para estados visitados con una sección crítica corta (mutex) al insertar. Cada hilo acumula su propio conteo de nodos expandidos; al final de cada nivel se fusiona la siguiente frontera.

- A* concurrente: los hilos comparten una `priority_queue` protegida por mutex y `condition_variable`. Cada hilo extrae el mejor nodo disponible, expande, calcula `f=g+h` y re-inserta sucesores. Se mantiene un conjunto cerrado con mutex. La ejecución finaliza cuando algún hilo alcanza la meta y se activa una bandera de término.

### Detalles adicionales

- Heurísticas: h1 (misplaced) y h2 (Manhattan) son admisibles y consistentes para este espacio. La meta se construye dinámicamente según N.
- Formato: impresión N×N con espacios simples, `#` para vacío, sin espacios extra al final de línea.
- Dependencias: solo STL (`<thread>`, `<mutex>`, `<queue>`, `<unordered_set>`, etc.).


