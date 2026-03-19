# ⬢ MOVHEX ⬢ 

Course project for **Algorithms and Data Structures** at **Politecnico di Milano**, Academic Year **2024/2025**.

Final result: 30/30 cum laude. 🚀

This repository contains a single C program (`MovHex.c`) that reads commands from **stdin** and prints results to **stdout**.


## 📊 Performance

The following table shows the (autograder) resource limits per target grade.
<br>
<div align="center">

| Grade | Time Limit [s] | Memory Limit [MiB] |
|------:|---------------:|-------------------:|
| 18    | 30.000         | 194.0              |
| 21    | 25.250         | 152.0              |
| 24    | 20.500         | 110.0              |
| 27    | 12.000         | 68.0               |
| 30    | 11.000         | 26.0               |
| 30L   | 10.000         | 26.0               |
</div>
<br>
Autograder results: 9.43s ✅ and 25MiB ✅



## 🏗️ Data Structures, Constants and Macros

The implementation focuses on memory efficiency for sparse grids and high-performance pathfinding on large-scale hexagonal maps.

### **Constants and Macros**
* **`HASH_SIZE (262144)`**: The Hash Table size is set to a power of two ($2^{18}$), allowing for rapid indexing using the bitwise `& (HASH_SIZE - 1)` operator instead of the slower modulo `%` operator.
* **Cost Range**: Hex traversal costs are stored as integers and clamped within the $[0, 100]$ range.
* **Default Values**: Any hex not explicitly stored in the hash table defaults to a traversal cost of `1`.
* **Air Route Limit**: Each source hex is restricted to a maximum of **5** directed air routes.

### **Core Data Structures**

#### **1. Hash Table (Collision Handling via Chaining)**
To manage memory efficiently, only hexes with modified costs or active air routes are stored in the `hash_table`.
* **`Node` Structure**: Each bucket entry contains the `Hex` coordinates, the current traversal cost, the count of active routes, and a pointer to a dynamically allocated `AirRoute` array.
* **Efficiency**: This approach ensures that memory usage remains within the **26 MiB** limit even for large grids by avoiding dense 2D arrays for costs.

#### **2. Binary Min-Heap**
The core of the Dijkstra algorithm, used to prioritize nodes with the lowest tentative distance.
* **`HeapItem`**: Stores the `Hex` coordinates and the total `distance` (cumulative cost) from the starting point.
* **Performance**: Supports `push`, `pop`, and `bubble_up` operations in $O(\log N)$ time.

#### **3. Side Grid (Dijkstra Optimization)**
A dense auxiliary grid (`GridCell *grid`) is allocated during initialization to facilitate high-speed pathfinding.
* **`heap_index`**: Stores the current position of a hex within the heap (or `-1` if not present). This allows for **constant time $O(1)$ access** to update elements within the heap.
* **`cost`**: Stores the current best tentative distance to prevent redundant hash table lookups during the expansion phase.

#### **4. Travel Cost Cache**
* **`TravelCostCacheEntry`**: An array of 100 entries (`cached_travel_costs`) that stores the results of recent `travel_cost` queries.
* **Cache Invalidation**: The cache is fully reset (`cached_results_count = 0`) whenever a structural change occurs via `change_cost`, `toggle_air_route`, or `init`.

### **Hexagonal Coordinate Model**
The grid uses a specific row-based neighbor logic. The 6 neighbors of any given hex are determined based on whether the current row index is even or odd:
* **Even Rows**: Neighbors are calculated using specific offsets like `row + 1, column` for North-East and `row + 1, column - 1` for North-West.
* **Odd Rows**: Neighbors use offsets like `row + 1, column + 1` for North-East and `row + 1, column` for North-West.

## 🔨 Build 

The project is plain C and can be compiled with GCC (MinGW on Windows works fine).

```bash
gcc -O2 -Wall -Wextra MovHex.c -lm -o MovHex.exe
```

## 🔌 Run

The program is **command-driven**: provide commands on stdin (one per line).

```bash
./MovHex.exe < input.txt
```

Example of a possible `input.txt` (you can find in the test repo more detailed tests):

```text
init 5 4
change_cost 2 1 3 2
toggle_air_route 0 0 4 3
travel_cost 0 0 4 3
```

## 📜 Commands (stdin API)

All coordinates are integer `(x, y)` with:
- `x` = column, `0 <= x < num_columns`
- `y` = row, `0 <= y < num_rows`

### `init <columns> <rows>`

Initializes the grid. Prints:
- `OK` on success
- `KO` on invalid sizes

If the system was already initialized, it is fully reset first.

### `change_cost <x> <y> <delta> <radius>`

Applies a cost delta centered at `(x, y)` and spreads the effect with a decreasing factor up to `radius`.

Validation rules:
- `delta` must be in `[-10, 10]`
- `radius` must be `>= 1`
- the center coordinate must be inside the grid

Prints `OK`/`KO`.

### `toggle_air_route <x1> <y1> <x2> <y2>`

Adds or removes a directed air route from `(x1, y1)` to `(x2, y2)`.

Rules/limits:
- initialization must have been performed
- endpoints must be inside the grid
- `(x1, y1) != (x2, y2)`
- each source hex can store up to **5** routes

Prints `OK`/`KO`.

### `travel_cost <x1> <y1> <x2> <y2>`

Computes the minimum travel cost from `(x1, y1)` to `(x2, y2)` and prints:
- the minimum cost as an integer, or
- `-1` if no valid path exists

If `(x1, y1) == (x2, y2)` it prints `0`.
